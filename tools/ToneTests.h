#pragma once

namespace checks
{
inline int playableDials (juce::Component& parent)
{
    int count = 0;
    for (auto* child : parent.getChildren())
    {
        if (! child->isVisible()) continue;
        if (dynamic_cast<juce::Slider*> (child) && child->getHeight() >= 54 && child->getWidth() >= 60)
            ++count;
        count += playableDials (*child);
    }
    return count;
}

inline bool percussion (AdvancedVSTiAudioProcessor& p, juce::AudioProcessorEditor& editor,
                        const juce::File& output)
{
    using namespace mutagen::percussion;
    auto name = [&p](int index)
    {
        const auto pad = p.getExternalPadState (index);
        return pad.title + " " + pad.note;
    };
    if (p.externalPadCount() <= last || ! choosePage (editor, name (first))
        || ! choosePage (editor, "Pad synth")) return false;
    auto& state = p.apvts;
    auto patch = state.copyState();
    for (int pad = first; pad <= last; ++pad)
    {
        Values values {};
        for (size_t i = 0; i < std::size (controls); ++i)
        {
            const juce::String key (id (pad, i));
            auto* param = state.getParameter (key);
            if (! param || (i == 0 && param->getValue() != 0.f)) return false;
            values[i] = state.getRawParameterValue (key);
            patch.removeChild (patch.getChildWithProperty ("id", key), nullptr);
            param->setValueNotifyingHost (i == 0 ? .85f : .17f);
        }
        for (double rate : {22050., 44100., 48000., 96000., 192000.})
        {
            Voice voice;
            voice.start (values, rate, 0., pad);
            double attack = 0., tail = 0.;
            for (int i = 0; i < int (rate * .45); ++i)
            {
                const auto sample = voice.process (0.f);
                if (! std::isfinite (sample) || std::abs (sample) > 3.f) return false;
                if (i < rate * .05) attack += sample * sample;
                if (i > rate * .4) tail += sample * sample;
            }
            if (attack < .001 || tail > .002 * attack) return false;
        }
        if (! choosePage (editor, name (pad)) || playableDials (editor) < 7)
            return false;
    }
    namespace ring=mutagen::modes;
    ring::State params;
    for(int pad=0;pad<ring::pads;++pad)
    {
        const juce::String key(ring::assignment(pad));
        auto* parameter=state.getParameter(key);
        if(!parameter || parameter->getValue()!=0.f)return false;
        params.slots[pad]=state.getRawParameterValue(key);
        patch.removeChild(patch.getChildWithProperty("id",key),nullptr);
        parameter->setValueNotifyingHost(float(1+pad%3)/3.f);
    }
    for(int b=0;b<ring::banks;++b)
        for(int i=0;i<ring::size;++i)
        {
            const juce::String key(ring::id(b,i));
            auto* parameter=state.getParameter(key);
            if(!parameter || (i==0 && parameter->getValue()!=0.f))return false;
            params.values[b][i]=state.getRawParameterValue(key);
            patch.removeChild(patch.getChildWithProperty("id",key),nullptr);
            if(i==0)parameter->setValueNotifyingHost(.75f);
        }
    for(int pad : {0,2,8,13,22})
    {
        for(double rate : {22050.,44100.,48000.,96000.,192000.})
        {
            ring::Voice v;
            v.start(params,pad,rate,3.);
            if(v.mix!=.75f || v.active<1)return false;
            ring::Voice other=v;
            double early=0,late=0;
            auto* mix=state.getParameter(ring::id(pad%3,0).c_str());
            mix->setValueNotifyingHost(0.f);
            ring::Voice off;
            off.start(params,pad,rate,0);
            if(off.process(.39f)!=.39f)return false;
            for(int i=0;i<int(2*rate);++i)
            {
                const float a=v.process(0.f);
                if(!std::isfinite(a) || std::abs(a)>1.5f || a!=other.process(0.f))return false;
                if(i<.1*rate)early+=a*a;
                if(i>1.9*rate)late+=a*a;
            }
            if(early<.01 || late>.004*early)return false;
            mix->setValueNotifyingHost(.75f);
        }
    }
    if(!choosePage(editor,name(8)) || !choosePage(editor,"Resonance") || playableDials(editor)<7)return false;
    if(!writePng(editor.createComponentSnapshot(editor.getLocalBounds(),true,1.f),
        output.getSiblingFile(output.getFileNameWithoutExtension()+"-ring.png")))return false;
    if(!choosePage(editor,"Resonance"))return false;
    juce::MemoryBlock current, legacy;
    p.getStateInformation (current);
    juce::AudioProcessor::copyXmlToBinary (*patch.createXml(), legacy);
    p.setStateInformation (legacy.getData(), int (legacy.getSize()));
    for (int pad = first; pad <= last; ++pad)
        if (state.getParameter (id (pad, 0).c_str())->getValue() != 0.f) return false;
    for(int i=0;i<ring::pads;++i)if(params.slots[i]->load()!=0.f)return false;
    for(auto& bank:params.values)if(bank[0]->load()!=0.f)return false;
    p.setStateInformation (current.getData(), int (current.getSize()));
    for (int pad = first; pad <= last; ++pad)
        if (std::abs (state.getParameter (id (pad, 0).c_str())->getValue() - .85f) > .001f)
            return false;
    for(int i=0;i<ring::pads;++i)if(params.slots[i]->load()!=float(1+i%3))return false;
    for(auto& bank:params.values)if(bank[0]->load()!=75.f)return false;
    std::cout << "23 pad sends and three banks of twelve resonances passed. ";
    if (! choosePage (editor, name (first))) return false;
    std::cout << "10 pads, five rates, legacy reset and host recall passed.\n";
    return writePng (editor.createComponentSnapshot (editor.getLocalBounds(), true, 1.0f), output);
}

inline bool tones (AdvancedVSTiAudioProcessor& p, juce::AudioProcessorEditor& editor, const juce::File& output)
{
    using namespace mutagen::tone;
   #if AIMS_LEAD_TEXTURE
    if (! choosePage (editor, "Texture") || playableDials (editor) != 16 ||
        ! writePng (editor.createComponentSnapshot (editor.getLocalBounds(), true, 1.f),
                    output.getSiblingFile (output.getFileNameWithoutExtension() + "-texture.png")) ||
        ! choosePage (editor, "Show high bands") || playableDials (editor) != 16 ||
        ! writePng (editor.createComponentSnapshot (editor.getLocalBounds(), true, 1.f),
                    output.getSiblingFile (output.getFileNameWithoutExtension() + "-texture-high.png")) ||
        ! choosePage (editor, "Show low bands") || playableDials (editor) != 16) return false;
   #endif
    if (!choosePage (editor, "Harmonics") || playableDials (editor) != 16 ||
        !writePng (editor.createComponentSnapshot (editor.getLocalBounds(), true, 1.0f),
                   output.getSiblingFile (output.getFileNameWithoutExtension() + "-harmonics.png"))) return false;
    if (! choosePage (editor, "Response") || playableDials (editor) != 16) return false;
    if (! writePng (editor.createComponentSnapshot (editor.getLocalBounds(), true, 1.0f),
                    output.getSiblingFile (output.getFileNameWithoutExtension() + "-response.png"))) return false;
    if (! choosePage (editor, "Match") || playableDials (editor) != 16) return false;
    auto& state = p.apvts;
    auto* blend = state.getParameter ("MTBLEND");
    if (blend == nullptr || blend->getValue() != 0.f) return false;
    juce::MemoryBlock original;
    p.getStateInformation (original);
    {
        using namespace mutagen::harmonic;
        auto* high = state.getParameter ("HEQ03");
        if (high == nullptr || std::abs (high->getValue()-.5f)>.001f) return false;
        for (const double sr : { 22050., 44100., 48000., 96000., 192000. })
        {
            high->setValueNotifyingHost (.5f);
            mutagen::harmonic::Bank eq;
            eq.prepare (state,sr);
            mutagen::harmonic::Voice voice;
            if (eq.active || voice.apply (eq,.1295f,440.f) != .1295f) return false;
            high->setValueNotifyingHost (high->convertTo0to1 (6.f));
            eq.read();
            double energy=0, power=0;
            for (int i=0; i<sr*.36; ++i)
            {
                const float in=.17f*std::sin (float (tau*i*660./sr));
                const auto out=voice.apply (eq,in,220.f);
                if (i>sr*.18) {energy+=in*in;power+=out*out;}
            }
            if (std::abs (10.*std::log10 (power/energy)-6.)>.02) return false;
            for (int i=0; i<32768; ++i)
            {
                const auto note=20.f*std::exp2 (float (i%8000)/820.f);
                const auto out=voice.apply (eq,.1f*std::sin (.23f*i),note);
                if (!std::isfinite (out) || std::abs (out)>6.f) return false;
            }
        }
        juce::MemoryBlock wet;
        p.getStateInformation (wet);
        high->setValueNotifyingHost (.5f);
        p.setStateInformation (wet.getData(), int (wet.getSize()));
        if (std::abs (high->convertFrom0to1 (high->getValue())-6.f)>.001f) return false;
        p.setStateInformation (original.getData(), int (original.getSize()));
        std::cout << "Pitch-tracking EQ and flat bypass verified at five rates. ";
    }
   #if defined(MUTAGEN_RECORDED_VOICES)
    auto* microphone = state.getParameter ("RECVOICE");
    const auto& bank = mutagen::recital::Bank::shared();
    if (microphone == nullptr || bank.patches.empty() || microphone->getValue() != 0.f) return false;
    for (int i = 1; i < bank.names.size(); ++i)
    {
        const char* id = "RECVOICE";
        int selected = i;
       #if AIMS_ADAGIO && AIMS_INSTRUMENT_FLAVOR == 12
        if (i > 4)
        {
            id = "SECBOW";
            selected = i - 4;
        }
       #endif
        auto* selector = state.getParameter (id);
        if (!selector) return false;
        selector->setValueNotifyingHost (selector->convertTo0to1 (float (selected)));
        juce::MemoryBlock memory;
        p.getStateInformation (memory);
        selector->setValueNotifyingHost (0.f);
        p.setStateInformation (memory.getData(), int (memory.getSize()));
        if (int (state.getRawParameterValue (id)->load()) != selected) return false;
        for (int key : { 28, 52, 72, 97 })
        {
            mutagen::recital::Voice sample;
            sample.start (bank, i, key, .65f, 1.f, 44100.);
            const float hz = float (juce::MidiMessage::getMidiNoteInHertz (key));
            float peak = 0;
            for (int j = 0; j < 182000; ++j)
            {
                const float v = sample.render (0.f, hz, 1.f);
                if (! std::isfinite (v) || std::abs (v) > 2.f) return false;
                peak = std::max (peak, std::abs (v));
            }
            if (peak < .01f) return false;
        }
    }
    if (!choosePage (editor, "Instrument") ||
        !writePng (editor.createComponentSnapshot (editor.getLocalBounds(), true, 1.0f),
                   output.getSiblingFile (output.getFileNameWithoutExtension() + "-player.png"))) return false;
    std::cout << bank.patches.size() << " recorded instruments checked. ";
    p.setStateInformation (original.getData(), int (original.getSize()));
    if (! choosePage (editor, "Match")) return false;
   #endif
    for (const auto& source : references())
    {
        setFingerprint (state, &source);
        juce::MemoryBlock saved;
        p.getStateInformation (saved);
        setFingerprint (state, nullptr);
        if (blend->getValue() > 0.f) return false;
        p.setStateInformation (saved.getData(), int (saved.getSize()));
        float expectedBlend = .86f;
       #if AIMS_ADAGIO && AIMS_INSTRUMENT_FLAVOR == 13
        if (source.soloVoice > 0.f) expectedBlend = 0.f;
        if (source.soloVoice > 0.f && std::abs (microphone->getValue() - source.soloVoice) > .001f) return false;
        if (state.getParameter ("ADBLEND")->getValue() != (source.soloVoice > 0.f ? 1.f : 0.f)) return false;
       #endif
       #if AIMS_ADAGIO && AIMS_INSTRUMENT_FLAVOR == 12
        if (source.bowing > 0.f || source.adagioVoice > 0.f) expectedBlend = 0.f;
        if (std::abs (state.getParameter ("SECBOW")->getValue() - source.bowing) > .001f) return false;
        if (source.adagioVoice > 0.f && std::abs (microphone->getValue() - source.adagioVoice) > .001f) return false;
        if (state.getParameter ("ADBLEND")->getValue() != (source.adagioVoice > 0.f ? 1.f : 0.f)) return false;
        if (state.getParameter ("ADSTAGE")->getValue() != (source.adagioVoice > 0.f ? 1.f : 0.f)) return false;
       #endif
       #if AIMS_INSTRUMENT_FLAVOR == 20
       #if defined(MUTAGEN_RECORDED_VOICES)
        if (source.recordedVoice > 0.f) expectedBlend = 0.f;
        if (std::abs (microphone->getValue() - source.recordedVoice) > .001f) return false;
       #endif
        const auto* depth = state.getParameter ("ACDEPTH");
        if (depth == nullptr || std::abs (depth->getValue() - source.choirDepth) > .001f) return false;
        if (source.choirDepth > 0.f)
        {
            expectedBlend = .16f;
            if (std::abs (state.getParameter ("ACSHAPE")->getValue() - source.vowel) > .001f) return false;
        }
       #endif
        if (std::abs (blend->getValue() - expectedBlend) > .001f) return false;
        for (size_t i = 0; i < ratios.size(); ++i)
            if (std::abs (state.getParameter (controls[i+1].id)->getValue() - source.partials[i]) > .0001f)
                return false;
        for (size_t i = 0; i < source.modes.size(); ++i)
        {
            auto* ratio = state.getRawParameterValue (controls[modeStart+2*i].id);
            auto* amount = state.getRawParameterValue (controls[modeStart+2*i+1].id);
            if (std::abs (ratio->load() - source.modes[i].ratio) > .0001f ||
                std::abs (amount->load() - 100.f * source.modes[i].amplitude) > .001f)
                return false;
        }
        juce::AudioBuffer<float> buffer (2, 512);
        juce::MidiBuffer midi;
        float peak = 0.f;
        for (int block = 0; block < 64; ++block)
        {
            midi.clear();
            buffer.clear();
            if (block == 0) midi.addEvent (juce::MidiMessage::noteOn (1, 62, .8f), 0);
            if (block == 42) midi.addEvent (juce::MidiMessage::noteOff (1, 62), 0);
            p.processBlock (buffer, midi);
            const auto level = buffer.getMagnitude (0, 512);
            if (! std::isfinite (level) || level > 6.f) return false;
            peak = std::max (peak, level);
        }
        if (peak < .0001f) return false;
        p.panicAllNotes();
    }
    auto patch = state.copyState();
   #if AIMS_ADAGIO
    {
        if (! choosePage (editor, AIMS_INSTRUMENT_FLAVOR == 13 ? "Solo bow" : "Adagio") ||
            playableDials (editor) != int (std::size (mutagen::adagio::controls))) return false;
        if (! writePng (editor.createComponentSnapshot (editor.getLocalBounds(), true, 1.0f),
                        output.getSiblingFile (output.getFileNameWithoutExtension() + "-adagio.png"))) return false;
        if (! choosePage (editor, "Match")) return false;
        for (const auto& dial : mutagen::adagio::controls)
        {
            auto* parameter = state.getParameter (dial.id);
            if (!parameter) return false;
            patch.removeChild (patch.getChildWithProperty ("id", dial.id), nullptr);
            parameter->setValueNotifyingHost (.87f);
        }
        blend->setValueNotifyingHost (.67f);
        mutagen::concert::Analysis analysis;
        const auto& stage = mutagen::concert::Bank::shared();
        if (!stage.ready) return false;
        // At 1.5x, this tone lies above destination Nyquist. A folded
        // component at 0.4 cycles per sample would otherwise be loud.
        std::array<mutagen::concert::Stereo,4096> probe{};
        for(size_t i=0;i<probe.size();++i)
            probe[i]={std::sin(.8f*mutagen::tone::tau*.5f*float(i)),
                      std::sin(.1f*mutagen::tone::tau*float(i))};
        double fold=0, pass=0;
        for(double at=0;at<4000;at+=1.5)
        {
            const auto y=stage.filter.read(probe.data(),at,1.5);
            fold+=y.mid*y.mid;
            pass+=y.side*y.side;
        }
        std::cout << "Transposed stopband " << 10*std::log10(fold/pass) << " dB. ";
        if (!(pass>1250 && pass<1430 && fold/pass<.00001)) return false;
        for (const auto& section : stage.sections)
            for (const auto& layer : section.samples)
            {
                auto sample = mutagen::concert::Cursor{};
                sample.start (&layer, 32000., 0.f, 1.f);
                sample.position = layer.end - 64.;
                for (int i=0; i<256; ++i)
                {
                    const auto frame = sample.next (float(layer.frequency), -1.f);
                    if (!std::isfinite(frame.mid+frame.side)) return false;
                }
                if (std::abs(sample.position-layer.start-mutagen::concert::Bank::overlap-192.) > .01)
                    return false;
                sample.tail = layer.length()-1.;
                for (int i=0; i<8; ++i) sample.next (float(layer.frequency), 1.f);
                const auto rest = sample.next (float(layer.frequency), 1.f);
                if (rest.mid != 0 || rest.side != 0) return false;
            }
        mutagen::adagio::Settings bow {1.f,.018f,.75f,.32f,.75f,.8f,.87f,.44f,.72f,.25f,0.f,.85f};
        for (const double sr : {22050., 44100., 48000., 96000., 192000.})
        {
            mutagen::tone::Bank spectral;
            spectral.prepare (state, sr);
            {
                mutagen::concert::Spectrum response;
                for(int i=0;i<4096;++i)
                {
                    const auto y=response.next(probe[i],analysis,440.f,spectral,0.f,false);
                    if(i>=mutagen::concert::Analysis::size-1)
                    {
                        const auto expected=probe[i-mutagen::concert::Analysis::size+1];
                        if(std::abs(y.mid-expected.mid)>.000003f || std::abs(y.side-expected.side)>.000003f)
                            return false;
                    }
                }
            }
            // Friction must work on its own at every sample rate. Sine
            // cancellation is independent of the FFT bin spacing.
            for(int key : {36, 62, 74})
            {
                const auto& zone=stage.sections.back().zones[size_t(key)];
                const float hz=440.f*std::exp2((key-69.f)/12.f);
                mutagen::concert::Cursor player;
                player.start(zone.soft,sr,.17f,1.f);
                mutagen::concert::Friction noise;
                noise.start(player,0.f,sr);
                double rms=0.,sidePower=0.;
                for(int i=0;i<int(.24*sr);++i)
                {
                    const float t=float(i/sr);
                    const auto frame=noise.play(hz,t>.19f?1.f:-1.f,
                                                t>.03f && t<.21f?.65f:0.f,.7f,1.f);
                    if(!std::isfinite(frame.mid+frame.side) || std::abs(frame.mid)>3.f ||
                       std::abs(frame.side)>3.f)return false;
                    if((t<=.03f || t>.221f) && (frame.mid!=0 || frame.side!=0))return false;
                    rms+=frame.mid*frame.mid;
                    sidePower+=frame.side*frame.side;
                }
                if(rms<1.e-7*sr || sidePower<1.e-9*sr)return false;
                if(player.position!=.17f*mutagen::concert::Bank::rate)return false;
            }
            for (int key : {34, 57, 76, 99})
            for (const auto mics : {0.f, .5f, 1.f})
            {
                bow[10] = mics;
                mutagen::adagio::Voice desk;
                mutagen::tone::Voice lead;
                desk.start (bank, stage, bow, 0, key, .7f, .4f, sr);
                lead.start (key);
                double power = 0., sides = 0.;
                for (int i=0; i<int(.32 * sr); ++i)
                {
                    const float age=float(i/sr);
                    const float hz=440.f * std::exp2 ((key-69.f)/12.f + .007f * std::sin(age * 40.f));
                    if (i==int(.23*sr)) desk.offAge=0.f;
                    const float mid=desk.play (0.f, bow, spectral, analysis, lead, age, hz, .7f);
                    if (!std::isfinite(mid) || !std::isfinite(desk.side) ||
                        std::abs(mid) > 9.f || std::abs(desk.side) > 9.f) return false;
                    power += mid*mid;
                    sides += desk.side*desk.side;
                }
                if (power < 1.e-5 || sides < 1.e-5) return false;
            }
        }
        std::cout << "Concert samples, loop, release and Adagio controls passed at five rates. ";
    }
   #endif
   #if AIMS_STRIKE_FM
    {
        if (! choosePage (editor, "FM layer") || playableDials (editor) != 8) return false;
        if (! writePng (editor.createComponentSnapshot (editor.getLocalBounds(), true, 1.0f),
                        output.getSiblingFile (output.getFileNameWithoutExtension() + "-fm.png"))) return false;
        if (! choosePage (editor, "Match")) return false;
        mutagen::strike::Settings fm {};
        for (size_t i = 0; i < fm.size(); ++i)
        {
            const auto& dial = mutagen::strike::controls[i];
            patch.removeChild (patch.getChildWithProperty ("id", dial.id), nullptr);
            auto* param = state.getParameter (dial.id);
            if (!param || std::abs (param->getValue() - param->getDefaultValue()) > .0001f) return false;
            param->setValueNotifyingHost (.76f);
            fm[i] = param->convertFrom0to1 (.76f);
        }
        juce::MemoryBlock changed;
        p.getStateInformation (changed);
        p.setStateInformation (original.getData(), int (original.getSize()));
        if (state.getParameter ("STRIKEMIX")->getValue() != 0.f) return false;
        p.setStateInformation (changed.getData(), int (changed.getSize()));
        for (const auto& dial : mutagen::strike::controls)
            if (std::abs (state.getParameter (dial.id)->getValue() - .76f) > .0001f) return false;
        for (float sr : { 22050.f, 44100.f, 48000.f, 96000.f, 192000.f })
        {
            mutagen::strike::Voice voice;
            float energy = 0;
            for (int j = 0; j < 8192; ++j)
            {
                const auto hz = 55.f * std::exp2 (float (j) / 1024.f);
                const auto v = voice.apply (0.f, fm, hz, 1.f/sr, float(j)/sr, .7f);
                if (!std::isfinite (v) || std::abs (v)>1.1f) return false;
                energy += v*v;
            }
            if (energy < 12.f) return false;
            auto off = fm;
            off[0] = 0.f;
            for (int j = 0; j < 64; ++j) voice.apply (.35f, off, 110.f, 1.f/sr, .5f, .5f);
            if (voice.apply (.35f, off, 110.f, 1.f/sr, .5f, .5f) != .35f) return false;
        }
    }
   #endif
   #if AIMS_LEAD_TEXTURE
    {
        auto knob = [&] (const char* id, float v) { state.getParameter (id)->setValueNotifyingHost (v); };
        for (const auto& spec : mutagen::texture::controls)
        {
            patch.removeChild (patch.getChildWithProperty ("id", spec.id), nullptr);
            knob (spec.id, .6f);
        }
        juce::MemoryBlock saved;
        p.getStateInformation (saved);
        knob ("TXMIX", 0.f);
        p.setStateInformation (saved.getData(), int (saved.getSize()));
        for (const auto& spec : mutagen::texture::controls)
            if (std::abs (state.getParameter (spec.id)->getValue() - .6f) > .0001f) return false;
        for (float sr : { 22050.f, 44100.f, 48000.f, 96000.f, 192000.f })
        {
            mutagen::texture::Bank bank;
            mutagen::texture::Voice a, b;
            mutagen::tone::Voice source;
            bank.prepare (state, sr);
            knob ("TXMIX", 1.f);
            knob ("TXWIDE", .7f);
            knob ("TXSHIFT", .5f);
            knob ("TXKEY", 1.f);
            knob ("TXFOCUS", .28f);
            bank.read();
            a.start (60, bank);
            b.start (60, bank);
            double mm = 0, ss = 0, ms = 0;
            for (int i = 0; i < 48000; ++i)
            {
                const auto v = a.render (bank, source, 0.f, 261.63f);
                if (! std::isfinite (v) || ! std::isfinite (a.side) ||
                    v != b.render (bank, source, 0.f, 261.63f) || a.side != b.side) return false;
                mm += v * v;
                ss += a.side * a.side;
                ms += v * a.side;
            }
            if (mm < 2100 || mm > 12800 || std::abs (ms) > mm * .07 ||
                ss < .38 * mm || ss > .61 * mm) return false;
            for (int i = 0; i < 8192; ++i)
            {
                const auto hz = 37.f * std::exp2 (float (i) / 1024.f);
                const auto v = a.render (bank, source, 0.f, hz);
                if (! std::isfinite (v) || std::abs (v) > 4.f) return false;
            }
            knob ("TXMIX", 0.f);
            knob ("TXPHASE", .5f);
            bank.read();
            for (int i = 0; i < 400; ++i) a.render (bank, source, .25f, 440.f);
            if (a.render (bank, source, .25f, 440.f) != .25f || a.side != 0.f) return false;
        }
        knob ("TXMIX", 1.f);
        std::cout << "Texture controls, pitch sweeps, stereo power, dry bypass and repeatability passed. ";
    }
   #endif
   #if AIMS_INSTRUMENT_FLAVOR == 20
    patch.removeChild (patch.getChildWithProperty ("id", "ACDEPTH"), nullptr);
    state.getParameter ("ACDEPTH")->setValueNotifyingHost (1.f);
   #endif
   #if defined(MUTAGEN_RECORDED_VOICES)
    patch.removeChild (patch.getChildWithProperty ("id", "RECVOICE"), nullptr);
    patch.removeChild (patch.getChildWithProperty ("id", "RECMIX"), nullptr);
    microphone->setValueNotifyingHost (1.f);
   #endif
    for (const auto& item : controls)
        patch.removeChild (patch.getChildWithProperty ("id", item.id), nullptr);
    for (const auto& item : mutagen::harmonic::controls)
        patch.removeChild (patch.getChildWithProperty ("id", item.id), nullptr);
    state.getParameter ("HEQ01")->setValueNotifyingHost (1.f);
    juce::MemoryBlock legacy;
    juce::AudioProcessor::copyXmlToBinary (*patch.createXml(), legacy);
    p.setStateInformation (legacy.getData(), int (legacy.getSize()));
   #if AIMS_INSTRUMENT_FLAVOR == 20
    if (state.getParameter ("ACDEPTH")->getValue() != 0.f) return false;
   #endif
   #if defined(MUTAGEN_RECORDED_VOICES)
    if (microphone->getValue() != 0.f) return false;
   #endif
   #if AIMS_STRIKE_FM
    for (const auto& dial : mutagen::strike::controls)
    {
        auto* param = state.getParameter (dial.id);
        if (std::abs (param->getValue() - param->getDefaultValue()) > .0001f) return false;
    }
   #endif
   #if AIMS_ADAGIO
    for (const auto& dial : mutagen::adagio::controls)
    {
        const auto* parameter=state.getParameter (dial.id);
        if (std::abs (parameter->getValue() - parameter->getDefaultValue()) > .0001f) return false;
    }
   #endif
   #if AIMS_LEAD_TEXTURE
    for (const auto& spec : mutagen::texture::controls)
    {
        auto* param = state.getParameter (spec.id);
        if (std::abs (param->getValue() - param->getDefaultValue()) > .0001f) return false;
    }
   #endif
    if (blend->getValue() != 0.f) return false;
    if (std::abs (state.getParameter ("HEQ01")->getValue()-.5f)>.001f) return false;
    p.setStateInformation (original.getData(), int (original.getSize()));
    setFingerprint (state, &references().front());
    std::cout << references().size() << " profiles, legacy reset and host recall passed.\n";
    return writePng (editor.createComponentSnapshot (editor.getLocalBounds(), true, 1.0f), output);
}
} // namespace checks
