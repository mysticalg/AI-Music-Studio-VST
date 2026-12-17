#pragma once

#include <algorithm>
#include <array>
#include <atomic>
#include <cmath>
#include <memory>
#include <juce_audio_processors/juce_audio_processors.h>

// A parallel bank of pitch-tracking band passes per active voice. Correct
// the actual partials in a recording or oscillator without replacing the
// attack, breath, bow or pick with a second set of oscillators.
namespace mutagen::harmonic
{
struct Control
{
    const char *id,*name,*caption;
    float low,high,initial;
};
inline constexpr Control controls[]{
    {"HEQ01","Harmonic 1 Gain","Root",-18,18,0},
    {"HEQ02","Harmonic 2 Gain","2nd",-18,18,0},
    {"HEQ03","Harmonic 3 Gain","3rd",-18,18,0},
    {"HEQ04","Harmonic 4 Gain","4th",-18,18,0},
    {"HEQ05","Harmonic 5 Gain","5th",-18,18,0},
    {"HEQ06","Harmonic 6 Gain","6th",-18,18,0},
    {"HEQ07","Harmonic 7 Gain","7th",-18,18,0},
    {"HEQ08","Harmonic 8 Gain","8th",-18,18,0},
    {"HEQ09","Harmonic 9 Gain","9th",-18,18,0},
    {"HEQ10","Harmonic 10 Gain","10th",-18,18,0},
    {"HEQ12","Harmonic 12 Gain","12th",-18,18,0},
    {"HEQ16","Harmonic 16 Gain","16th",-18,18,0},
    {"HEQMIX","Harmonic EQ Mix","Mix",0,100,100},
    {"HEQWIDTH","Harmonic Width","Width",0,100,38},
    {"HEQRISE","Harmonic Rise","Rise ms",0,120,8},
    {"HEQTILT","Harmonic Tilt","Tilt",-6,6,0}
};
inline constexpr float ratios[]{1,2,3,4,5,6,7,8,9,10,12,16};
inline constexpr size_t bands=std::size (ratios);
inline constexpr size_t count=std::size (controls);
static_assert (bands+4==count);
inline auto parameter (const Control& spec)
{
    return std::make_unique<juce::AudioParameterFloat> (juce::ParameterID {spec.id,1}, spec.name,
        juce::NormalisableRange<float> (spec.low,spec.high,.01f),spec.initial);
}
inline void migrate (juce::ValueTree& tree)
{
    for (auto& spec:controls)
        if (!tree.getChildWithProperty ("id",spec.id).isValid())
        {
            juce::ValueTree item ("PARAM");
            item.setProperty ("id",spec.id,nullptr);
            item.setProperty ("value",spec.initial,nullptr);
            tree.addChild (item,-1,nullptr);
        }
}

struct Bank
{
    std::array<std::atomic<float>*,count> raw{};
    std::array<float,count> values{};
    std::array<float,bands> gain{};
    float invRate=1.f/48000, width=0, rise=1, slew=.01f;
    bool active=false;

    void prepare (juce::AudioProcessorValueTreeState& state,double rate)
    {
        for (size_t j=0;j<count;++j)raw[j]=state.getRawParameterValue (controls[j].id);
        invRate=1.f/float(std::max (rate,8000.));
        slew=1.f-std::exp (-invRate*500.f);
        values.fill (-99.f);
        read();
    }

    void read() noexcept
    {
        bool dirty=false;
        for (size_t j=0;j<count;++j)
        {
            const float v=raw[j]->load (std::memory_order_relaxed);
            dirty|=values[j]!=v;
            values[j]=v;
        }
        if (!dirty)return;
        const auto mix=values[bands]*.01f;
        width=.075f+.0038f*values[bands+1];
        rise=std::min (1.f,1000.f*invRate/std::max (.001f,values[bands+2]));
        const auto slope=values[bands+3];
        active=false;
        for (size_t j=0;j<bands;++j)
        {
            const auto db=std::clamp (values[j]+slope*std::log2 (ratios[j]),-18.f,18.f);
            gain[j]=std::abs (db)<.005f?0.f:mix*(std::exp2 (db/6.0205999f)-1.f);
            active|=gain[j]!=0.f;
        }
    }
};
struct Voice
{
    // Trapezoidal state-variable form keeps the filters stable through
    // legato, a pitch bend or a change of sample rate.
    struct Section
    {
        float u=0,v=0,a=0,b=0,c=0,k=0,weight=0;
        void tune (float root,float ratio,float width) noexcept
        {
            const float f=root*ratio;
            if (f>=.492f)
            {
                a=b=c=k=u=v=0;
                return;
            }
            k=width/ratio;
            const float g=std::tan (3.141592654f*f);
            a=1.f/(1.f+g*(g+k));
            b=g*a;
            c=g*b;
        }
        float next (float x,float target,float slew) noexcept
        {
            const float z=x-v;
            const float band=a*u+b*z;
            const float low=v+b*u+c*z;
            u=2*band-u;
            v=2*low-v;
            weight+=slew*(target-weight);
            return band*k*weight;
        }
    };
    std::array<Section,bands> sections{};
    float root=0,width=0,ramp=0;
    int tick=0,tail=0;
    void start() noexcept {*this=Voice{};}
    float apply (const Bank& bank,float dry,float hz) noexcept
    {
        if (!bank.active && tail==0)return dry;
        if (bank.active)tail=int(.023f/bank.invRate);
        else if (--tail==0) { start(); return dry; }
        if (tick==0)
        {
            const float f=std::clamp (hz*bank.invRate,.00005f,.499f);
            if (std::abs (root-f)>.0007f*f || width!=bank.width)
            {
                root=f; width=bank.width;
                for (size_t i=0;i<bands;++i)sections[i].tune (root,ratios[i],width);
            }
        }
        tick=(tick+1)&31;
        ramp=std::min (1.f,ramp+bank.rise);
        float correction=0;
        for (size_t i=0;i<bands;++i)
            correction+=sections[i].next (dry,bank.gain[i],bank.slew);
        return dry+correction*ramp;
    }
};
} // namespace mutagen::harmonic
