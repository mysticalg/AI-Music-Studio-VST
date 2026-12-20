#pragma once

// Original stereo section takes. Decode and map once per plug-in module,
// never in the audio callback. See tools/concert_strings.py for MST1.
#include <MutagenRecitals.h>
#include <juce_audio_formats/juce_audio_formats.h>
#include <algorithm>
#include <array>
#include <cmath>
#include <numbers>
#include <vector>

namespace mutagen::concert
{
struct Stereo
{
    float mid=0, side=0;
    Stereo operator+(Stereo r) const noexcept { return {mid+r.mid,side+r.side}; }
    Stereo operator-(Stereo r) const noexcept { return {mid-r.mid,side-r.side}; }
    Stereo operator*(float f) const noexcept { return {mid*f,side*f}; }
};
// Band-limit before transposing. Interpolate in both fractional time and
// cutoff so a glide never jumps from one low-pass response to the next.
struct Interpolator
{
    static constexpr int taps=32, phases=128, widths=32;
    using Kernel=std::array<float,taps>;
    std::array<std::array<Kernel,phases+1>,widths+1> table;
    Interpolator()
    {
        for(int w=0;w<=widths;++w)
        {
            const double cutoff=.875*std::max(1,w)/widths;
            for(int p=0;p<=phases;++p)
            {
                auto& kernel=table[size_t(w)][size_t(p)];
                double sum=0;
                for(int i=0;i<taps;++i)
                {
                    const double x=std::numbers::pi*(i-(taps/2-1)-double(p)/phases);
                    const double window=.42+.5*std::cos(x*2/taps)+.08*std::cos(x*4/taps);
                    const double h=window*(x==0 ? cutoff : std::sin(x*cutoff)/x);
                    sum+=h;
                    kernel[size_t(i)]=float(h);
                }
                for(auto& h:kernel)h/=float(sum);
            }
        }
    }
    Stereo read(const Stereo* frames,double position,double delta) const noexcept
    {
        const int i=int(position);
        const float width=widths/float(std::max(1.,delta));
        const int wi=std::min(int(width),widths-1);
        const float blend=width-wi;
        const float phase=float(phases*(position-i));
        const int pi=std::min(int(phase),phases-1);
        const float f=phase-pi;
        const auto& lo=table[size_t(wi)];
        const auto& hi=table[size_t(wi+1)];
        const float a=(1.f-f)*(1.f-blend), b=f*(1.f-blend);
        const float c=(1.f-f)*blend, d=f*blend;
        Stereo out;
        for(int k=0;k<taps;++k)
        {
            const float coeff=lo[pi][k]*a+lo[pi+1][k]*b+hi[pi][k]*c+hi[pi+1][k]*d;
            out=out+frames[i+k]*coeff;
        }
        return out;
    }
};

struct Layer
{
    int key=0, velocity=0, start=0, end=0, release=0;
    double frequency=0;
    std::vector<Stereo> frames;
    // Performed pitch measured on the library take, never the source mix.
    std::vector<float> speed;
    float correction(double position) const noexcept
    {
        if(speed.empty())return 1.f;
        const double t=position/160.; // 5 ms at 32 kHz
        const size_t index=size_t(t);
        if(index+1>=speed.size())return speed.back();
        return speed[index]+float(t-index)*(speed[index+1]-speed[index]);
    }
    const Interpolator* filter=nullptr;
    size_t length() const noexcept { return frames.size()-Interpolator::taps; }
    Stereo read(double position,double delta) const noexcept
    {
        return filter->read(frames.data(),position,delta);
    }
};
struct Bank
{
    static constexpr int rate=32000, overlap=11200;
    struct Zone { const Layer *soft=nullptr,*loud=nullptr; };
    struct Section
    {
        std::vector<Layer> samples;
        std::array<Zone,128> zones{};
        bool load(const char* data,int size,const Interpolator& filter)
        {
            juce::MemoryInputStream in(data,size_t(size),false);
            const auto header=in.readInt();
            const bool tracked=header==0x3254534d;
            if((!tracked && header!=0x3154534d) || in.readInt()!=rate)return false;
            const int count=in.readInt();
            if(count<1 || count>128)return false;
            samples.reserve(size_t(count));
            juce::FlacAudioFormat codec;
            for(int i=0;i<count;++i)
            {
                if(in.getNumBytesRemaining()<22)return false;
                Layer layer;
                layer.key=int(in.readByte());
                layer.velocity=int(in.readByte());
                layer.frequency=in.readFloat();
                layer.start=in.readInt();
                layer.end=in.readInt();
                layer.release=in.readInt();
                const int length=in.readInt();
                if(!juce::isPositiveAndBelow(layer.key,128) || !juce::isPositiveAndBelow(layer.velocity,128) ||
                   !(layer.frequency>8 && layer.frequency<12000) || length<48 || length>in.getNumBytesRemaining())
                    return false;
                if(tracked)
                {
                    const int points=in.readInt();
                    if(points<200 || points>20*200 || 4LL*points+length>in.getNumBytesRemaining())return false;
                    layer.speed.resize(size_t(points));
                    for(auto& v:layer.speed)
                    {
                        v=in.readFloat();
                        if(!(v>.96f && v<1.04f))return false;
                    }
                }
                std::unique_ptr<juce::AudioFormatReader> reader(codec.createReaderFor(
                    new juce::MemoryInputStream(data+in.getPosition(),size_t(length),false),true));
                if(!reader || reader->sampleRate!=rate || reader->numChannels!=2 ||
                   reader->lengthInSamples<rate || reader->lengthInSamples>20*rate)return false;
                const int n=int(reader->lengthInSamples);
                if(tracked && n/160!=int(layer.speed.size()))return false;
                if(layer.start<rate/2 || layer.end<=layer.start+2LL*overlap ||
                   layer.release<layer.end || layer.release>n-256)return false;
                juce::AudioBuffer<float> block(2,n);
                if(!reader->read(&block,0,n,0,true,true))return false;
                layer.filter=&filter;
                layer.frames.resize(size_t(n)+Interpolator::taps);
                const auto* l=block.getReadPointer(0);
                const auto* r=block.getReadPointer(1);
                for(int k=0;k<n;++k)
                    layer.frames[size_t(k)+Interpolator::taps/2-1]={.5f*(l[k]+r[k]),.5f*(r[k]-l[k])};
                samples.push_back(std::move(layer));
                in.skipNextBytes(length);
            }
            if(in.getNumBytesRemaining()!=0)return false;
            for(int key=0;key<128;++key)
            {
                auto& zone=zones[size_t(key)];
                for(const auto& layer:samples)
                {
                    if(!zone.soft || std::abs(layer.key-key)<std::abs(zone.soft->key-key))
                        zone={&layer,&layer};
                    else if(layer.key==zone.soft->key)
                    {
                        if(layer.velocity<zone.soft->velocity)zone.soft=&layer;
                        if(layer.velocity>zone.loud->velocity)zone.loud=&layer;
                    }
                }
            }
            return true;
        }
    };
    Interpolator filter;
    std::array<Section,AIMS_INSTRUMENT_FLAVOR==13 ? 1 : 3> sections;
    bool ready=false;
    static const Bank& shared()
    {
        static const Bank bank;
        return bank;
    }
    Bank()
    {
        using namespace MutagenRecitals;
       #if AIMS_INSTRUMENT_FLAVOR == 13
        ready=sections[0].load(Soloist_mtg,Soloist_mtgSize,filter);
       #else
        ready=sections[0].load(Violins_mtg,Violins_mtgSize,filter)
            && sections[1].load(Violas_mtg,Violas_mtgSize,filter)
            && sections[2].load(Cellos_mtg,Cellos_mtgSize,filter);
       #endif
    }
    Bank(const Bank&)=delete;
    Bank& operator=(const Bank&)=delete;
};

struct Cursor
{
    const Layer* src=nullptr;
    double position=0, tail=0, factor=0;
    float weight=0;
    void start(const Layer* layer,double sr,float entry,float gain) noexcept
    {
        src=layer;
        position=Bank::rate*entry;
        tail=src->release;
        factor=Bank::rate/(sr*src->frequency);
        weight=gain;
    }
    // Sample the motion between the partials at the original tape rate.
    // Five taps spaced one performed period apart have response sin^4(pi*f/f0).
    // Unlike a fixed-width bin mask this still separates a low cello at 192 kHz.
    // Each tap passes through the same antialias filter as the principal sound.
    template<bool friction>
    Stereo read(double at,double delta) const noexcept
    {
        const auto value=src->read(at,delta);
        if constexpr(!friction)return value;
        const auto period=Bank::rate*src->correction(at)/src->frequency;
        const auto margin=std::min(at,double(src->length())-at)/period-2.;
        if(margin<=0.)return {};
        const auto nearPair=src->read(at-period,delta)+src->read(at+period,delta);
        const auto farPair=src->read(at-2.*period,delta)+src->read(at+2.*period,delta);
        return (value*.375f-nearPair*.25f+farPair*.0625f)*float(std::min(1.,margin));
    }
    template<bool friction=false>
    Stereo next(float hz,float release,float follow=0.f) noexcept
    {
        if(!src || weight==0.f)return {};
        // Pitch automation owns as much of the vibrato as Follow requests.
        // Interpolate across the measured trajectory without phase resets.
        const float ratio=follow>0.f ? 1.f+follow*(src->correction(position)-1.f) : 1.f;
        const double delta=std::clamp(factor*hz*ratio,.04,12.);
        auto out=read<friction>(position,delta);
        const double cross=position-(src->end-Bank::overlap);
        if(cross>0.)
        {
            const float f=float(cross/Bank::overlap);
            out=out*std::sqrt(1.f-f)+read<friction>(src->start+cross,delta)*std::sqrt(f);
        }
        position+=delta;
        if(position>=src->end)position-=src->end-src->start-Bank::overlap;
        // Fade over from the current bow to the player's release. Advance
        // even when turned down so automating the dial never restarts it.
        if(release>=0.f)
        {
            const auto decay=tail<double(src->length())?read<friction>(tail,delta):Stereo{};
            tail+=delta;
            out=out*std::sqrt(1.f-release)+decay*std::sqrt(release);
        }
        return out*weight;
    }
};

// Use just one player. The width control preserves both microphone phases.
// This parallel path is silent by default and never moves the original cursor.
struct Friction
{
    Cursor player;
    Stereo below{}, low{};
    float gain=0, power=0, level=0, attack=0, cutoff=0;
    float speed=0, envelope=0, step=0;
    void start(const Cursor& source, float amount, double rate) noexcept
    {
        player=source;
        player.weight=1.f;
        level=amount;
        speed=1.f-std::exp(-47.f/float(rate));
        envelope=1.f-std::exp(-94.f/float(rate));
        step=72.f/float(rate);
    }
    Stereo play(float hz,float release,float amount,float width,float ramp) noexcept
    {
        if(!player.src || (amount==0.f && level<=0.f))return {};
        level+=std::clamp(amount-level,-step,step);
        const auto v=player.next<true>(hz,release,1.f);
        // Remove microphone rumble independently of the key. Ease the filter
        // across pitch changes, never the pitch of the main instrument.
        const auto target=std::min(.86f,std::max(170.f,hz)*step*.094f);
        cutoff+=envelope*(target-cutoff);
        below=below+(v-below)*cutoff;
        const auto high=v-below;
        low=low+(high-low)*cutoff;
        const auto noise=high-low;
        if(release<0.f)
        {
            power+=envelope*(noise.mid*noise.mid+noise.side*noise.side-power);
            const float desired=std::min(28.f,.076f/std::sqrt(1.e-8f+power));
            gain+=speed*(desired-gain);
        }
        attack+=step*4.f*(ramp-attack);
        const float scale=level*gain*attack;
        return {noise.mid*scale,noise.side*scale*width*1.4f};
    }
};

struct Stand
{
    Cursor soft,loud;
    void start(Bank::Zone zone,float touch,float entry,double sr) noexcept
    {
        const int range=zone.loud->velocity-zone.soft->velocity;
        const float mix=range>0?std::clamp((127.f*touch-zone.soft->velocity)/range,0.f,1.f):0.f;
        soft.start(zone.soft,sr,entry,std::sqrt(1.f-mix));
        loud.start(zone.loud,sr,entry,std::sqrt(mix));
    }
    Stereo play(float hz,float spread,float release) noexcept
    {
        // The tapes already carry the players' own vibrato and stereo
        // locations. Only spread the two velocity layers where they meet.
        return soft.next(hz*(1.f-.00085f*spread*loud.weight),release)
              +loud.next(hz*(1.f+.00085f*spread*soft.weight),release);
    }
};

struct Voice
{
    Stand centre,left,right;
    float spread=0.f;
    void start(const Bank& bank,int section,int key,float touch,float legato,double sr) noexcept
    {
        if(!bank.ready)return;
        const auto& sectionMap=bank.sections[size_t(section-1)].zones;
        const auto zone=sectionMap[size_t(std::clamp(key,0,127))];
        auto neighbour=[&](int direction){
            for(int i=1;i<=6;++i)
            {
                const auto k=key+i*direction;
                if(k<0 || k>127)break;
                const auto& candidate=sectionMap[size_t(k)];
                if(candidate.soft!=zone.soft && std::abs(candidate.soft->key-key)<=6)
                    return candidate;
            }
            return zone;
        };
        // Never double a take against a shifted copy of itself. If a desk
        // is missing near the end of the range, use the original stereo pair.
        const auto a=neighbour(-1), b=neighbour(1);
        const float entry=legato*(section==3?.16f:.22f);
        centre.start(zone,touch,entry,sr);
        if(a.soft!=zone.soft)left.start(a,touch-.11f,entry*.87f+.027f,sr);
        if(b.soft!=zone.soft)right.start(b,touch+.05f,entry*1.2f+.052f,sr);
    }
    Stereo play(float hz,float pitch,float lower,float upper,float offAge,float amount) noexcept
    {
        const float u=std::clamp(offAge*16.f,0.f,1.f);
        const float release=offAge<0.f?-1.f:std::clamp(amount*u*u*(3.f-2.f*u),0.f,1.f);
        const auto a=centre.play(hz*pitch,spread,release);
        // Whole sections already contain a distribution of pitches.
        // Preserve the section's natural spread instead of imposing the
        // detuning used by the old, much thinner synthetic unison.
        const auto b=left.play(hz*(1.f+.41f*(lower-1.f)),spread,release);
        const auto c=right.play(hz*(1.f+.41f*(upper-1.f)),spread,release);
        const float mix=std::min(1.f,spread*1.63f);
        const float count=float((left.soft.src!=nullptr)+(right.soft.src!=nullptr));
        const float weight=1.f/std::sqrt(1.f+count*mix*mix);
        const float mid=a.mid+mix*(b.mid+c.mid);
        const float side=a.side+mix*(count<2.f ? b.side+c.side :
                                        .82f*(b.side+c.side)+.57f*(c.mid-b.mid));
        return {mid*weight,side*weight};
    }
};
} // namespace mutagen::concert
