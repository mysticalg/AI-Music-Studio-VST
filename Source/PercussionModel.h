#pragma once
#include <algorithm>
#include <array>
#include <atomic>
#include <cmath>
#include <cstdint>
#include <string>

// Optional resonating skin/metal and filtered noise on MIDI 38..47.
// Times are the separate 40 dB decay times before the normal pad gate.
// Everything is latched on note-on. The audio loop never touches APVTS.
namespace mutagen::percussion
{
constexpr int first=2,last=11;
constexpr bool supported(int pad) noexcept {return pad>=first && pad<=last;}
struct Control
{
    const char *suffix,*caption;
    float minimum,maximum,initial;
    float normalised(float value) const
    {
        return 100.f*std::clamp((value-minimum)/(maximum-minimum),0.f,1.f);
    }
};
inline constexpr Control controls[] {
    {"Synth Mix","Blend",0,100,0},
    {"Body Hz","Body Hz",65,2300,194},
    {"Body Mix","Body",0,100,38},
    {"Ring ms","Ring ms",10,1200,191},
    {"Noise Hz","Noise Hz",240,16500,4900},
    {"Bandwidth","Width",0,100,68},
    {"Noise ms","Noise ms",9,1800,340}
};
using Values=std::array<std::atomic<float>*,std::size(controls)>;
inline std::string id(int pad,size_t parameter)
{
    return "PRC_"+std::to_string(pad)+"_"+std::to_string(parameter);
}

struct Voice
{
    float mix=0,ring=0,ringLoss=1,noise=0,noiseLoss=1;
    std::uint32_t state=0;
    double phase=0,step=0,bend=0,fall=1;
    // Unity-peak band pass, normalised for the changing noise bandwidth.
    float b=0,a1=0,a2=0,z1=0,z2=0;
    int remaining=0;
    void start(const Values& p,double rate,double tune,int pad) noexcept
    {
        const auto read=[&](size_t i){return p[i]->load(std::memory_order_relaxed);};
        mix=.01f*read(0);
        remaining=0;
        if(mix<=0.f)return;
        constexpr double tau=6.283185307179586;
        const double ratio=std::exp2(tune/12.);
        phase=0;
        step=tau*std::min(.205,ratio*read(1)/rate);
        bend=.135*step;
        fall=std::exp(-92./rate);
        const float body=.01f*read(2);
        ring=.58f*std::sqrt(body);
        ringLoss=float(std::exp(-4605.170186/(rate*read(3))));
        const auto centre=tau*std::min(.435,ratio*read(4)/rate);
        const auto q=5.*std::exp2(-.038*read(5));
        const auto alpha=std::sin(centre)/(2.*q);
        b=float(alpha/(1.+alpha));
        a1=float(-2.*std::cos(centre)/(1.+alpha));
        a2=float((1.-alpha)/(1.+alpha));
        noise=.42f*std::sqrt((1.f-body)/std::max(b,1.e-6f));
        noiseLoss=float(std::exp(-4605.170186/(rate*read(6))));
        z1=z2=0;
        state=0x91e10da5u+0x9e3779b9u*std::uint32_t(pad);
        remaining=int(rate*std::min(4.,.0025*std::max(read(3),read(6))));
    }
    float process(float sample) noexcept
    {
        if(!remaining)return (1.f-mix)*sample;
        state^=state<<13;
        state^=state>>17;
        state^=state<<5;
        const float excitation=float(state>>8)*(1.f/8388608.f)-1.f;
        const float band=b*excitation+z1;
        z1=z2-a1*band;
        z2=-b*excitation-a2*band;
        float y=noise*band;
        if(ring>1.e-7f)
        {
            y+=ring*float(std::sin(phase)+.18*std::sin(1.594*phase));
            phase+=step+bend;
            bend*=fall;
        }
        ring*=ringLoss;
        noise*=noiseLoss;
        --remaining;
        if(remaining<96)y*=float(remaining)/96.f;
        if(ring<1.e-6f && noise<1.e-6f)remaining=0;
        return sample+mix*(y-sample);
    }
};
} // namespace mutagen::percussion
