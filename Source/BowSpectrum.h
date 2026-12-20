#pragma once
#include "ConcertStrings.h"
#include "ToneMatch.h"
#include <juce_dsp/juce_dsp.h>

// Keep the phase of the centre and the stereo ambience intact when the
// editable partial balance changes. A partly shared level detector keeps
// a weak harmonic in one channel from blowing up the stereo image.
namespace mutagen::concert
{
struct Analysis
{
    static constexpr int order=10, size=1<<order, hop=size/4;
    using Complex=std::complex<float>;
    juce::dsp::FFT fft{order};
    std::array<Complex,size> signal, spectrum;
    std::array<float,size> hann;
    Analysis()
    {
        for(int i=0;i<size;++i)hann[i]=.5f-.5f*std::cos(tone::tau*i/size);
    }
};

struct Spectrum
{
    static constexpr int size=Analysis::size, hop=Analysis::hop, half=size/2;
    std::array<Stereo,size> input{}, output{};
    std::array<Stereo,tone::ratios.size()> gain{};
    int position=0;
    bool primed=false;
    void shape(Analysis& work,float hz,const tone::Bank& bank,float amount,bool released) noexcept
    {
        // One complex FFT packs two real channels (centre and side).
        for(int j=0;j<size;++j)
        {
            const auto sample=input[(j+position)&(size-1)]*work.hann[j];
            work.signal[j]={sample.mid,sample.side};
        }
        work.fft.perform(work.signal.data(),work.spectrum.data(),false);
        const float unit=hz*bank.samplePeriod*size;
        const float smooth=1.f-std::exp(-hop*bank.samplePeriod*68.f);
        constexpr float normalise=16.f/(3.f*size*size);
        auto& bins=work.spectrum;
        for(size_t k=1;k<gain.size();++k)
        {
            const float centre=unit*bank.multiplier[k];
            if(centre>=half || centre<.25f)continue;
            const float radius=.50f*unit;
            const int begin=std::max(1,int(std::ceil(centre-radius)));
            const int end=std::min(half,int(std::ceil(centre+radius)));
            Stereo power;
            for(int b=begin;b<end;++b)
            {
                // Continuous weights prevent a gain step when a pitch
                // bend carries the band edge across a strong FFT bin.
                const auto mirror=std::conj(bins[size-b]);
                const float weight=std::clamp(radius-std::abs(b-centre),0.f,1.f);
                power.mid+=weight*std::norm(bins[b]+mirror);
                power.side+=weight*std::norm(bins[b]-mirror);
            }
            // Never manufacture a missing partial. Link the detectors at
            // low levels, then hold the last balance on the natural release.
            const float mid=.25f*normalise*power.mid, side=.25f*normalise*power.side;
            const float target=.27f*bank.amplitude[k];
            const float floor=.000011f+.043f*(mid+side);
            const float body=std::min(16.f,target/std::sqrt(mid+floor));
            const float room=std::min(16.f,target/std::sqrt(side+floor));
            auto& g=gain[k];
            if(!released)
            {
                g.mid+=smooth*(body-g.mid);
                g.side+=smooth*(room-g.side);
            }
            const float plateau=std::min(radius*.86f,std::max(1.55f,.054f*centre));
            const float scale=1.f/std::max(.1f,radius-plateau);
            for(int b=begin;b<end;++b)
            {
                const float x=std::clamp((std::abs(b-centre)-plateau)*scale,0.f,1.f);
                const float w=amount*(1.f-x*x*(3.f-2.f*x));
                const auto mirror=std::conj(bins[size-b]);
                const auto bodyBin=(bins[b]+mirror)*(.5f+.5f*w*(g.mid-1.f));
                const auto roomBin=(bins[b]-mirror)*(.5f+.5f*w*(g.side-1.f));
                bins[b]=bodyBin+roomBin;
                bins[size-b]=std::conj(bodyBin-roomBin);
            }
        }
        work.fft.perform(bins.data(),work.signal.data(),true);
        // Four overlapping Hann windows have constant squared sum 3/2.
        for(int j=0;j<size;++j)
        {
            const auto v=work.signal[j]*(work.hann[j]*(2.f/3.f));
            auto& frame=output[(j+position)&(size-1)];
            frame.mid+=v.real();
            frame.side+=v.imag();
        }
    }
    Stereo next(Stereo source,Analysis& work,float hz,const tone::Bank& bank,float amount,bool released) noexcept
    {
        input[position]=source;
        position=(position+1)&(size-1);
        if((position&(hop-1))==0)shape(work,hz,bank,amount,released);
        const int at=position;
        const auto sample=output[at];
        output[at]={};
        return sample;
    }
};
} // namespace mutagen::concert
