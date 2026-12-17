#pragma once

// A compact, immutable set of public-domain instrument recordings. Each
// VST contains only its own set. Nothing is loaded or decoded on note-on.
// See tools/acoustic_pack.py for the MRC1 format, pitch and loop analysis.
#include <MutagenRecitals.h>
#include <juce_audio_formats/juce_audio_formats.h>
#include <juce_data_structures/juce_data_structures.h>
#include <array>
#include <algorithm>
#include <cmath>
#include <vector>

namespace mutagen::recital
{
struct Layer
{
    int key=0, velocity=0, loop=0;
    double frequency=0;
    std::vector<float> samples;
};

struct Bank
{
    struct Zone
    {
        const Layer *soft=nullptr, *loud=nullptr;
    };
    struct Patch
    {
        std::vector<Layer> layers;
        std::array<Zone,128> keys{};
    };
    std::vector<Patch> patches;
    juce::StringArray names { "Off" };
    static const Bank& shared()
    {
        static const Bank bank;
        return bank;
    }
    static constexpr double rate=32000.;
    Bank()
    {
        using namespace MutagenRecitals;
        juce::MemoryInputStream input(Recital_mtg,Recital_mtgSize,false);
        if(input.readInt()!=0x3143524d || input.readInt()!=int(rate))return;
        const int count=input.readInt(), notes=input.readInt();
        if(count<1 || count>16 || notes<count || notes>1024)return;
        juce::StringArray labels;
        for(int i=0;i<count;++i)labels.add(input.readString());
        std::vector<Patch> instruments(static_cast<size_t>(count));
        juce::FlacAudioFormat codec;
        for(int i=0;i<notes;++i)
        {
            int id=int(input.readByte())-1;
            if(!juce::isPositiveAndBelow(id,count))return;
            Layer layer;
            layer.key=input.readByte();
            layer.velocity=input.readByte();
            input.skipNextBytes(1);
            layer.loop=input.readInt();
            layer.frequency=input.readFloat();
            const auto length=input.readInt();
            if(length<48 || length>input.getNumBytesRemaining() || !(layer.frequency>8. && layer.frequency<12000.))return;
            const auto* src=Recital_mtg+input.getPosition();
            std::unique_ptr<juce::AudioFormatReader> reader(codec.createReaderFor(
                new juce::MemoryInputStream(src,size_t(length),false),true));
            if(!reader || reader->lengthInSamples<128 || reader->lengthInSamples>8*rate ||
               reader->sampleRate!=rate || reader->numChannels!=1)return;
            const auto n=int(reader->lengthInSamples);
            if(layer.loop<0 || layer.loop+64>=n)return;
            layer.samples.resize(size_t(n)+4);
            float* data=layer.samples.data()+1;
            juce::AudioBuffer<float> buffer(&data,1,n);
            if(!reader->read(&buffer,0,n,0,true,false))return;
            // Pad both sides so cubic interpolation never reads past a
            // buffer. For a sustaining voice the right edge wraps in phase.
            if(layer.loop>0)
                for(int k=0;k<3;++k)data[n+k]=data[layer.loop+k];
            instruments[size_t(id)].layers.push_back(std::move(layer));
            input.skipNextBytes(length);
        }
        for(auto& patch:instruments)
        {
            if(patch.layers.empty())return;
            for(int key=0;key<128;++key)
            {
                auto& zone=patch.keys[size_t(key)];
                int nearest=128;
                for(auto& layer:patch.layers)
                {
                    const int gap=std::abs(layer.key-key);
                    if(gap<nearest)
                    {
                        zone={&layer,&layer};
                        nearest=gap;
                    }
                    else if(layer.key==zone.soft->key)
                    {
                        if(layer.velocity<zone.soft->velocity)zone.soft=&layer;
                        if(layer.velocity>zone.loud->velocity)zone.loud=&layer;
                    }
                }
            }
        }
        patches=std::move(instruments);
        names.addArray(labels);
    }
};

struct Cursor
{
    const Layer* src=nullptr;
    double position=0, factor=0;
    float gain=0;
    void start(const Layer* source,float amount,double sampleRate) noexcept
    {
        src=source;
        position=0;
        factor=Bank::rate/(sampleRate*src->frequency);
        gain=amount;
    }
    float next(float hz) noexcept
    {
        if(src==nullptr || gain<=.0001f)return 0;
        const int i=int(position);
        const auto* y=src->samples.data()+i+1;
        const float x=float(position-i);
        const float a=.5f*(y[1]-y[-1]);
        const float b=y[-1]-2.5f*y[0]+2.f*y[1]-.5f*y[2];
        const float c=.5f*(y[2]-y[-1])+1.5f*(y[0]-y[1]);
        const float value=y[0]+x*(a+x*(b+x*c));
        position+=std::clamp(factor*hz,.04,12.);
        const auto end=double(src->samples.size()-4);
        if(position>=end)
        {
            if(src->loop>0)position-=end-src->loop;
            else src=nullptr;
        }
        return gain*value;
    }
};

struct Voice
{
    Cursor soft,loud;
    bool enabled=false;
    float amount=0;
    void start(const Bank& bank,int selection,int key,float velocity,float blend,double sampleRate) noexcept
    {
        enabled=selection>0 && selection<=int(bank.patches.size());
        if(!enabled)return;
        const auto zone=bank.patches[size_t(selection-1)].keys[size_t(std::clamp(key,0,127))];
        const auto range=float(zone.loud->velocity-zone.soft->velocity);
        const float touch=range>0?std::clamp((127*velocity-zone.soft->velocity)/range,0.f,1.f):0.f;
        soft.start(zone.soft,std::sqrt(1.f-touch),sampleRate);
        loud.start(zone.loud,std::sqrt(touch),sampleRate);
        amount=blend;
    }
    float render(float model,float hz,float blend,float level=1.f) noexcept
    {
        if(!enabled)return model;
        const float mic=(soft.next(hz)+loud.next(hz))*level;
        amount+=std::clamp(blend-amount,-.003f,.003f);
        return model+amount*(mic-model);
    }
};
inline void migrate(juce::ValueTree& tree)
{
    for(auto* id:{"RECVOICE","RECMIX"})
        if(!tree.getChildWithProperty("id",id).isValid())
        {
            juce::ValueTree node("PARAM");
            node.setProperty("id",id,nullptr);
            node.setProperty("value",juce::String(id)=="RECMIX"?100.f:0.f,nullptr);
            tree.addChild(node,-1,nullptr);
        }
}
} // namespace mutagen::recital
