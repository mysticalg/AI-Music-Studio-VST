#pragma once
#include <algorithm>
#include <array>
#include <atomic>
#include <cmath>
#include <cstdint>
#include <string>

// Three independently tunable collections of decaying resonances.
// A pad can use any one, or none. Each hit latches all its own modes,
// so a new hit, a tuning change or an automation point cannot retune
// a cymbal already ringing. No FFT or allocation on the audio thread.
namespace mutagen::modes
{
constexpr int banks=3, count=12, knobs=4, size=knobs+3*count;
constexpr int pads=23;
struct Control
{
    std::string name;
    const char* caption;
    float minimum,maximum,initial;
    float normalised(float v) const
    {
        return 100.f*std::clamp((v-minimum)/(maximum-minimum),0.f,1.f);
    }
};
inline std::string assignment(int pad) { return "MODE_SLOT_"+std::to_string(pad); }
inline std::string id(int bank,int k)
{
    return "MODE_"+std::to_string(bank)+"_"+std::to_string(k);
}
inline Control control(int bank,int k)
{
    const std::string prefix=std::string("Ring ")+char('A'+bank)+" ";
    if(k==0)return {prefix+"Mix","Blend",0,100,0};
    if(k==1)return {prefix+"Gain","Gain",0,200,85};
    if(k==2)return {prefix+"Rise ms","Rise ms",.1f,50,2};
    if(k==3)return {prefix+"Damping","Damp",0,100,50};
    const int j=(k-knobs)/3;
    const auto name=prefix+std::to_string(j+1)+" ";
    constexpr float base[banks]={60,230,880};
    constexpr float ratios[count]={1,1.52f,2.15f,2.66f,3.83f,4.12f,4.82f,5.37f,6.53f,7.84f,8.6f,9.89f};
    switch((k-knobs)%3)
    {
    case 0:return {name+"Hz","Hz",20,16000,base[bank]*ratios[j]};
    case 1:return {name+"Level","Level",0,100,j<6?100.f/(1.f+1.8f*j):0.f};
    default:return {name+"Decay ms","Decay ms",15,5000,(bank==2?2050.f:680.f)/(1.f+.21f*j)};
    }
}
using Values=std::array<std::atomic<float>*,size>;
struct State
{
    std::array<std::atomic<float>*,pads> slots{};
    std::array<Values,banks> values{};
};
struct Voice
{
    struct Mode
    {
        double x,y,re,im;
    };
    std::array<Mode,count> modes{};
    float mix=0,fade=0,attack=0;
    int active=0,remaining=0;
    void clear() noexcept { mix=0;active=remaining=0; }
    void start(const State& s,int pad,double rate,double tune) noexcept
    {
        clear();
        if(pad<0 || pad>=pads || rate<8000 || !s.slots[pad])return;
        const int bank=int(s.slots[pad]->load(std::memory_order_relaxed)+.5f)-1;
        if(bank<0 || bank>=banks)return;
        const auto& p=s.values[size_t(bank)];
        const auto read=[&](int k) { return p[k]->load(std::memory_order_relaxed); };
        const auto amount=read(0);
        if(amount<=0)return;
        mix=.01f*amount;
        const double ratio=std::exp2(tune/12.);
        const double damping=std::exp2((read(3)-50.)/25.);
        double total=0;
        for(int j=0;j<count;++j)
        {
            const int i=knobs+3*j;
            const double f=ratio*read(i);
            if(f<=0 || f>=.48*rate)continue;
            const double amp=read(i+1)*std::clamp((.48-f/rate)*25.,0.,1.);
            if(amp<=0)continue;
            const double time=rate*.001*std::clamp(read(i+2)/damping,8.,6200.);
            const double loss=std::exp(-4.605170186/time);
            const double angle=6.283185307179586*f/rate;
            // Distribute phase across modes to avoid a single large peak.
            const double phase=2.3999632297*j;
            modes[active++]={amp*std::cos(phase),amp*std::sin(phase),loss*std::cos(angle),loss*std::sin(angle)};
            total+=amp*amp;
            remaining=std::max(remaining,int(2.5*time));
        }
        if(!active)return;
        const auto scale=.0042*read(1)/std::sqrt(total);
        for(int j=0;j<active;++j){modes[j].x*=scale;modes[j].y*=scale;}
        fade=1;
        attack=float(std::exp(-1000./(rate*read(2))));
    }
    float process(float dry) noexcept
    {
        if(!remaining)return (1.f-mix)*dry;
        double sum=0;
        for(int i=0;i<active;++i)
        {
            auto& m=modes[i];
            sum+=m.y;
            const double old=m.x;
            m.x=m.x*m.re-m.y*m.im;
            m.y=m.y*m.re+old*m.im;
        }
        float y=float(sum)*(1.f-fade);
        fade=fade>1.e-8f?fade*attack:0.f;
        if(--remaining<96)y*=remaining/96.f;
        return dry+mix*(y-dry);
    }
};
} // namespace mutagen::modes
