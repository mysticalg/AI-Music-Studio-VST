#pragma once

#include <algorithm>
#include <array>
#include <atomic>
#include <cmath>

// The body of the first bass drum is an optional, pitched component.
// Pitch falls exponentially from root + sweep. The click, body decay
// and gate are independent. No source waveforms enter the patch.
namespace mutagen::kick
{
struct Control
{
    const char* id;
    const char* name;
    const char* caption;
    float minimum,maximum,initial;
    float normalised(float value) const
    {
        return 100.f * std::clamp((value-minimum)/(maximum-minimum),0.f,1.f);
    }
};
inline constexpr Control controls[] {
    {"KICKMIX","Kick Synth Mix","Blend",0,100,0},
    {"KICKROOT","Kick Root Hz","Root Hz",20,150,48},
    {"KICKSWEEP","Kick Sweep Hz","Sweep Hz",0,690,154},
    {"KICKFALL","Kick Fall ms","Fall ms",3,360,43},
    {"KICKLOSS","Kick Decay dB per s","Decay",0,250,60},
    {"KICKCLICK","Kick Click","Click",0,100,8},
    {"KICKEDGE","Kick Click Hz","Click Hz",350,10500,3700}
};
using Values=std::array<std::atomic<float>*,std::size(controls)>;
struct Voice
{
    float mix=0,level=0,decay=1,click=0,clickLoss=1;
    double phase=0,edge=0,base=0,sweep=0,fall=1,edgeStep=0;
    int remaining=0,fade=1;
    void start(const Values& p,double rate,double tune) noexcept
    {
        const auto read=[&](size_t i){return p[i]->load(std::memory_order_relaxed);};
        mix=.01f*read(0);
        if(mix<=0.f)return;
        constexpr double tau=6.283185307179586;
        const auto step=tau*std::exp2(tune/12.)/rate;
        base=read(1)*step;
        sweep=read(2)*step;
        fall=std::exp(-1000./(read(3)*rate));
        phase=edge=0;
        level=.89f;
        decay=float(std::exp(-.1151292546497023*read(4)/rate));
        click=.0045f*read(5);
        clickLoss=float(std::exp(-149./rate));
        edgeStep=std::min(tau*.46,read(6)*step);
        remaining=int(2.5*rate);
        fade=std::max(1,int(.011*rate));
    }
    float process(float sample) noexcept
    {
        if(!remaining)return sample*(1.f-mix);
        auto body=level*float(std::sin(phase));
        if(click>.000001f)
        {
            body+=click*float(std::sin(edge));
            edge+=edgeStep;
            click*=clickLoss;
        }
        phase+=base+sweep;
        sweep*=fall;
        if(sweep<1.e-15)sweep=0.;
        level*=decay;
        if(--remaining<fade)body*=float(remaining)/fade;
        if(level<.000001f)remaining=0;
        return sample+mix*(body-sample);
    }
};
} // namespace mutagen::kick
