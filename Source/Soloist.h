#pragma once

#include "BowSpectrum.h"
#include "Recital.h"

// One bow, one stereo pair. Never layer a second performance to turn up
// the soloist. The player can keep their own vibrato or follow the pitch
// curve supplied by the host. Stored tuning belongs to the library take.
namespace mutagen::adagio
{
struct Dial { const char *id, *name, *caption; float maximum, initial; };
inline constexpr Dial controls[] {
    { "ADBLEND", "Solo Bow Blend", "Blend", 100, 0 },
    { "ADRISE", "Bow Rise", "Rise ms", 750, 25 },
    { "ADLEGATO", "Connected Bows", "Legato", 100, 65 },
    { "ADSWELL", "Bow Swell", "Swell", 100, 22 },
    { "ADFOLLOWPITCH", "Pitch Follow", "Pitch follow", 100, 0 },
    { "ADWIDTH", "Solo Width", "Width", 100, 75 },
    { "ADVIB", "String Vibrato", "Vibrato", 100, 0 },
    { "ADWARM", "String Warmth", "Warmth", 100, 19 },
    { "ADFOLLOW", "Bow Spectrum", "Spectrum", 100, 0 },
    { "ADAIR", "Bow Air", "Bow air", 100, 0 },
    { "ADPRESSURE", "Bow Pressure", "Pressure", 100, 50 },
    { "ADTAIL", "Bow Release", "Bow release", 100, 85 },
    { "ADGRAIN", "Bow Friction", "Friction", 100, 0 }
};
using Settings = std::array<float,std::size(controls)>;

struct Voice
{
    concert::Cursor player;
    concert::Spectrum spectrum;
    concert::Friction friction;
    concert::Stereo low{},airLow{};
    float side=0,offAge=-1,blend=0,join=0,phase=0;
    float gain=0,attack=0,motion=1,follow=0,width=0,tail=0,pressure=0;
    float bodyRate=0,airRate=0,smooth=0;
    int step=0;

    void start(const recital::Bank&,const concert::Bank& bank,const Settings& p,
               int,int key,float touch,float connected,double rate) noexcept
    {
        *this=Voice{};
        if(!bank.ready)return;
        const auto& zone=bank.sections[0].zones[size_t(std::clamp(key,0,127))];
        const float strike=touch*127.f+60.f*(p[10]-.5f);
        const auto* layer=2.f*strike>zone.loud->velocity+zone.soft->velocity ? zone.loud:zone.soft;
        // Connected notes enter after the hair has already caught the string.
        player.start(layer,rate,.133f*connected*p[2],1.f);
        friction.start(player,p[12],rate);
        blend=p[0];
        join=connected;
        follow=p[4];
        pressure=p[10];
        width=p[5];
        tail=p[11];
        phase=std::fmod(key*.618034f,1.f)*tone::tau;
        bodyRate=1.f-std::exp(-tone::tau*1550.f/float(rate));
        airRate=1.f-std::exp(-tone::tau*3850.f/float(rate));
        smooth=1.f-std::exp(-350.f/float(rate));
    }

    float play(float normal,const Settings& p,const tone::Bank& bank,
               concert::Analysis& work,tone::Voice& main,
               float age,float hz,float touch) noexcept
    {
        side=0;
        if(offAge>=0)offAge+=bank.samplePeriod;
        const float r=std::clamp(offAge*20.f,0.f,1.f);
        const float grainRelease=offAge<0.f ? -1.f : p[11]*r*r*(3.f-2.f*r);
        const auto noise=friction.play(hz,grainRelease,p[12],p[5],std::min(1.f,age/std::max(.002f,p[1])));
        side=noise.side;
        if(!player.src || (p[0]==0 && blend<=0.f))return main.apply(bank,normal,hz,touch)+noise.mid;
        blend+=std::clamp(p[0]-blend,-smooth*.22f,smooth*.22f);
        if(step==0)
        {
            const float link=join*p[2];
            const float rise=std::max(.002f,p[1]*(1.f-.75f*link)*(1.21f-.39f*touch));
            const float u=std::clamp(age/rise,0.f,1.f);
            const float heel=.53f*std::exp(-age*2.1f)+.12f*(1.f-std::cos(phase+age*3.4f));
            gain=u*u*(3.f-2.f*u)*(1.f-p[3]*heel);
            const float vibrato=std::min(1.f,.05f+1.97f*age+.55f*link)*p[6];
            motion=1.f+.014f*vibrato*std::sin(phase+age*33.f+.51f*std::sin(age*2.6f));
        }
        step=(step+1)&31;
        attack+=smooth*(gain-attack);
        follow+=smooth*(p[4]-follow);
        tail+=smooth*(p[11]-tail);
        width+=smooth*(p[5]-width);
        pressure+=smooth*(p[10]-pressure);
        if(!spectrum.primed)
        {
            for(int i=1;i<concert::Analysis::size;++i)
                spectrum.next(player.next(hz*motion,-1.f,follow),work,hz,bank,0.f,false);
            spectrum.primed=true;
        }
        const float release=offAge<0.f ? -1.f : tail*r*r*(3.f-2.f*r);
        auto source=player.next(hz*motion,release,follow);
        // Keep the attack, then change the resonances of the actual bow.
        const float amount=p[8]*bank.level*std::min(1.f,age*(19.f+join*p[2]*21.f));
        const auto sample=spectrum.next(source,work,hz,bank,amount,offAge>=0.f);
        low=low*(1.f-bodyRate)+sample*bodyRate;
        airLow=airLow*(1.f-airRate)+sample*airRate;
        const float tilt=.88f*p[7]-.82f*(pressure-.5f);
        const float scale=blend*attack*(.9f+.2f*pressure);
        const auto tone=(sample*(1.f-tilt)+low*tilt+sample*p[9]+airLow*(-p[9]))*scale;
        side+=tone.side*width*1.4f;
        const float dry=blend<1.f ? main.apply(bank,normal,hz,touch) : 0.f;
        return tone.mid+dry*(1.f-blend)+noise.mid;
    }
};
} // namespace mutagen::adagio
