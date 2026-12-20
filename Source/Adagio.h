#pragma once

#include "BowSpectrum.h"
#include "Recital.h"
#include "ToneMatch.h"

// Crossfade between three independent desks and the original microphone
// pair. Both use built-in samples, even when following an audio import.
namespace mutagen::adagio
{
struct Dial { const char *id, *name, *caption; float maximum, initial; };
inline constexpr Dial controls[] {
    { "ADBLEND", "Adagio Blend", "Blend", 100, 0 },
    { "ADRISE", "Bow Rise", "Rise ms", 750, 168 },
    { "ADLEGATO", "Connected Bows", "Legato", 100, 78 },
    { "ADSWELL", "Bow Swell", "Swell", 100, 34 },
    { "ADSPREAD", "Desk Spread", "Spread", 100, 42 },
    { "ADWIDTH", "Section Width", "Width", 100, 52 },
    { "ADVIB", "String Vibrato", "Vibrato", 100, 32 },
    { "ADWARM", "String Warmth", "Warmth", 100, 38 },
    { "ADFOLLOW", "Bow Spectrum", "Spectrum", 100, 0 },
    { "ADAIR", "Bow Air", "Bow air", 100, 0 },
    { "ADSTAGE", "Concert Mics", "Concert mics", 100, 0 },
    { "ADTAIL", "Bow Release", "Bow release", 100, 85 },
    { "ADGRAIN", "Bow Friction", "Friction", 100, 0 }
};
using Settings = std::array<float,std::size(controls)>;

// Translate the recorded players' changing partials to the requested tone.
// A quadrature envelope follower keeps both phases of the recorded bow.
// Its reference levels are the editable Match partials in the instrument.
// All frequency-dependent coefficients are calculated at control rate.
struct BowFilter
{
    struct Band
    {
        float x=1.f,y=0.f,c=1.f,s=0.f,alpha=0.f;
        float r=0.f,i=0.f,a=0.f,b=0.f,u=0.f,v=0.f,energy=.00045f;
        float target=0.f,gain=0.f;
        void tune(float hz,float root,float period,float desired) noexcept
        {
            const float f=hz*period;
            if(f>.485f || desired<=.00001f)
            {
                target=0.f;
                return;
            }
            const float step=tone::tau*f;
            c=std::cos(step);
            s=std::sin(step);
            const float scale=1.5f-.5f*(x*x+y*y);
            x*=scale;y*=scale;
            // Each band is narrower than the separation between neighbours.
            // Broaden high overtones for a section with natural pitch scatter.
            const float width=std::min(root*.23f,8.f+hz*.038f);
            alpha=1.f-std::exp(-tone::tau*width*period);
            float instant=u*u+v*v;
            const float follow=1.f-std::exp(-period*32.f*(instant>energy?65.f:26.f));
            energy+=follow*(instant-energy);
            target=std::min(22.f,.49f*desired/std::sqrt(.000008f+energy+.31f*instant));
        }
        float next(float input,float slew) noexcept
        {
            if(target==0.f && gain<.0001f)return 0.f;
            const float z=x*c-y*s;
            y+=x*s+y*(c-1.f);
            x=z;
            r+=alpha*(x*input-r); i+=alpha*(y*input-i);
            a+=alpha*(r-a); b+=alpha*(i-b);
            u+=alpha*(a-u); v+=alpha*(b-v);
            gain+=slew*(target-gain);
            return gain*(x*u+y*v);
        }
    };
    std::array<Band,tone::ratios.size()> band;
    float process(float input,float hz,const tone::Bank& bank,float slew,bool update) noexcept
    {
        float signal=0;
        for(size_t k=1;k<band.size();++k)
        {
            if(update)band[k].tune(hz*bank.multiplier[k],hz,bank.samplePeriod,bank.amplitude[k]);
            signal+=band[k].next(input,slew);
        }
        return signal;
    }
};

struct Voice
{
    BowFilter colour,stereoColour;
    concert::Voice hall;
    concert::Spectrum spectrum;
    concert::Friction friction;
    float microphone=0,tail=0,stereoWidth=0;
    float fibre=0,airLow=0,air=0;
    std::array<recital::Voice,3> desks;
    // Six additional players follow the same editable timbre. Independent
    // initial phases and unsynchronised vibrato spread strong high partials
    // into a section without the comb filtering of a delayed stereo copy.
    struct Player
    {
        tone::Voice sound;
        float ratio=1.f;
    };
    std::array<Player,6> players;
    float side=0, blend=0, join=0, phase=0, gain=0;
    float offAge=-1, centre=0, left=0, right=0;
    float midLow=0, sideLow=0, warmth=0, taper=0, attack=0;
    int step=0;

    void start(const recital::Bank& bank,const concert::Bank& stage,const Settings& p,
               int patch,int key,float touch,
               float connected,double sampleRate) noexcept
    {
        *this=Voice{};
        if(bank.patches.size()<3)return;
        blend=p[0];
        join=connected;
        phase=std::fmod(key*.618034f,1.f)*tone::tau;
        const int section=patch>=1 && patch<=3 ? patch : key<53 ? 3 : key<63 ? 2 : 1;
        hall.start(stage,section,key,touch,connected*p[2],sampleRate);
        const auto& first=hall.centre;
        friction.start(first.soft.weight>=first.loud.weight?first.soft:first.loud,p[12],sampleRate);
        hall.spread=p[4];
        microphone=stage.ready?p[10]:0.f;
        tail=p[11];
        stereoWidth=p[5];
        const auto& map=bank.patches[size_t(section-1)].keys;
        // Keep the original pitch even when the two outside desks read
        // different layers. Do not pull the outermost zone an octave away.
        for(int i=0;i<3;++i)
        {
            const int direction=i==0?0:i==1?-1:1;
            int zone=key;
            for(int n=1;direction && n<=5;++n)
            {
                const int test=key+n*direction;
                if(test<0 || test>127)break;
                if(map[size_t(test)].soft!=map[size_t(key)].soft){zone=test;break;}
            }
            const float v=std::clamp(touch+direction*.085f,0.f,1.f);
            auto& desk=desks[size_t(i)];
            desk.start(bank,section,zone,v,1.f,sampleRate);
            if(connected>0.f)
            {
                // A change of finger within one bow does not sound the
                // attack of the next open string. Enter the new sample
                // farther in, while the previous release is still audible.
                const float legato=connected*p[2]*(section==3?.13f:.20f);
                for(auto* cursor:{&desk.soft,&desk.loud})
                    cursor->position=std::min(legato*recital::Bank::rate,
                        .35*double(cursor->src->samples.size()-4));
            }
        }
        // Decorrelate the gallery without delaying a copy of either output
        // channel. It follows editable Match partials, pitch and expression.
        uint32_t seed=uint32_t(key+1)*0x45d9f3bu;
        for(auto& player:players)
        {
            player.sound.start(key);
            for(auto& wave:player.sound.osc)
            {
                seed=1664525u*seed+1013904223u;
                const float a=float(seed>>8)*(tone::tau/16777216.f);
                wave.x=std::cos(a);
                wave.y=std::sin(a);
            }
            player.sound.random=seed;
        }
        warmth=1.f-std::exp(-tone::tau*1750.f/float(sampleRate));
        taper=1.f-std::exp(-320.f/float(sampleRate));
    }

    float play(float normal,const Settings& p,const tone::Bank& bank,
               concert::Analysis& work,tone::Voice& main,
               float age,float hz,float touch) noexcept
    {
        side=0;
        if(offAge>=0)offAge+=bank.samplePeriod;
        const float r=std::clamp(offAge*16.f,0.f,1.f);
        const float release=offAge<0.f ? -1.f : p[11]*r*r*(3.f-2.f*r);
        const auto noise=friction.play(hz,release,p[12],p[5],std::min(1.f,age/std::max(.003f,p[1])));
        side=noise.side;
        if(p[0]==0 && blend<=0)return main.apply(bank,normal,hz,touch)+noise.mid;
        blend+=std::clamp(p[0]-blend,-taper*.2f,taper*.2f);
        if(step==0)
        {
            const float link=join*p[2];
            const float rise=std::max(.003f,p[1]*(1.f-.84f*link)*(1.16f-.38f*touch));
            const float u=std::clamp(age/rise,0.f,1.f);
            const float shape=u*u*(3.f-2.f*u);
            const float breath=.64f*std::exp(-age*1.85f)+.13f*(1.f-std::cos(phase+age*2.67f));
            gain=shape*(1.f-p[3]*breath);
            const float depth=p[6]*std::min(1.f,.18f+age*2.1f+link*.66f);
            const float wander=std::sin(phase+age*2.06f);
            const float spread=.0088f*p[4];
            centre=1.f+.0066f*depth*std::sin(phase+age*32.1f+wander);
            left=1.f-spread*(.8f+.23f*wander)+.010f*depth*std::sin(29.7f*age-phase);
            right=1.f+spread*(1.f-.18f*wander)+.011f*depth*std::sin(36.5f*age+phase);
            constexpr float position[]{-1.73f,1.29f,-.32f,.35f,-.97f,1.80f};
            for(size_t i=0;i<players.size();++i)
            {
                const float skew=float(i)*2.40f+phase;
                const float drift=std::sin(age*(1.01f+.41f*i)+skew);
                const float tremble=std::sin(age*(27.2f+2.44f*i)+skew+.63f*drift);
                players[i].ratio=1.f+p[4]*.0115f*(position[i]+.4f*drift)+.013f*depth*tremble;
            }
        }
        step=(step+1)&31;
        attack+=taper*(gain-attack);
        const float target=hall.centre.soft.src?p[10]:0.f;
        microphone+=std::clamp(target-microphone,-taper*.2f,taper*.2f);
        tail+=taper*(p[11]-tail);
        const float mic=blend*microphone;
        hall.spread+=taper*(p[4]-hall.spread);
        concert::Stereo recorded;
        if(mic>0.f || spectrum.primed)
        {
            // Read ahead from the embedded takes so the analysis window
            // does not delay MIDI. There is no input recording to buffer.
            if(!spectrum.primed)
            {
                for(int j=1;j<concert::Analysis::size;++j)
                    spectrum.next(hall.play(hz,centre,left,right,-1.f,tail),
                                  work,hz,bank,0.f,false);
                spectrum.primed=true;
            }
            const auto v=hall.play(hz,centre,left,right,offAge,tail);
            const float amount=p[8]*bank.level*std::min(1.f,age*(13.f+join*p[2]*17.f));
            recorded=spectrum.next(v,work,hz,bank,amount,offAge>=0.f);
        }
        const float delayed=.006f+p[4]*.038f;
        const float a=desks[0].render(0,hz*centre,1.f);
        const float b=age>=delayed ? desks[1].render(0,hz*left,1.f) : 0.f;
        const float c=age>=1.83f*delayed ? desks[2].render(0,hz*right,1.f) : 0.f;
        float raw=normal+blend*(.63f*a+.49f*(b+c)-normal);
        float surround=.66f*(c-b);
        // At full concert level Match is a filter on the actual players.
        // No generated partials or synthetic attack enter either channel.
        const float lead=mic<1.f?main.apply(bank,0.f,hz*(1.f+blend*(centre-1.f)),touch):0.f;
        float mid=raw*(1.f-main.blend)+lead;
        float outer=(1.f-main.blend)*surround;
        if(main.blend>0.f && mic<1.f)
        {
            const float divisi=blend*std::min(1.f,p[4]*2.3f);
            float sum=0,sideSum=0;
            for(size_t i=0;i<players.size();++i)
            {
                const float v=players[i].sound.apply(bank,0.f,hz*players[i].ratio,touch);
                sum+=v;
                sideSum+=(i&1)?v:-v;
            }
            const float solo=1.f-.64f*divisi;
            mid+=(solo-1.f)*lead+std::sqrt((1.f-solo*solo)/6.f)*sum;
            outer+=.4082483f*sideSum;
        }
        const float matched=main.blend;
        fibre+=taper*(p[8]-fibre);
        air+=taper*(p[9]-air);
        if(fibre>.00005f && matched>0.f && mic<1.f)
        {
            const float body=colour.process(raw,hz,bank,taper,step==1);
            const float gallery=stereoColour.process(surround,hz,bank,taper,step==1);
            const float amount=blend*fibre*std::min(1.f,age*(9.f+join*p[2]*12.f));
            // Crossing between decorrelated players otherwise dips in
            // level. Leave a floor for the natural bow and its rosin.
            const float gainMatch=1.f+2.6f*amount*(1.f-amount);
            mid=gainMatch*(mid+amount*(body*matched+raw*(1.f-matched)-mid));
            outer=gainMatch*(outer+amount*(gallery*matched+surround*(1.f-matched)-outer));
        }
        if(mic>0.f)
        {
            raw=raw*(1.f-mic)+recorded.mid*mic;
            mid=mid*(1.f-mic)+recorded.mid*mic;
            outer=outer*(1.f-mic)+recorded.side*mic;
        }
        airLow+=warmth*(raw-airLow);
        mid+=blend*air*(raw-airLow);
        midLow+=warmth*(mid-midLow);
        sideLow+=warmth*(outer-sideLow);
        const float tilt=p[7]*.9f;
        stereoWidth+=taper*.20f*(p[5]-stereoWidth);
        const float width=p[5]+mic*(stereoWidth-p[5]);
        side+=blend*attack*1.24f*width*(outer+tilt*(sideLow-outer));
        return (1.f+blend*(attack-1.f))*(mid+blend*tilt*(midLow-mid))+noise.mid;
    }
};
} // namespace mutagen::adagio
