#pragma once

#include <JuceHeader.h>
#include "MusicalEnvelope.h"
#include "ToneMatch.h"
#include "HarmonicEQ.h"
#include "KickModel.h"
#include "PercussionModel.h"
#include "DrumModes.h"
#if defined(MUTAGEN_RECORDED_VOICES)
#include "Recital.h"
#endif
#include <memory>
#include <map>
#include <mutex>

#ifndef AIMS_INSTRUMENT_FLAVOR
#define AIMS_INSTRUMENT_FLAVOR 0
#endif

#define AIMS_LEAD_TEXTURE (AIMS_INSTRUMENT_FLAVOR == 4)
#if AIMS_LEAD_TEXTURE
#include "LeadTexture.h"
#endif
#if AIMS_INSTRUMENT_FLAVOR == 7
#include "SessionTones.h"
#endif
#if AIMS_INSTRUMENT_FLAVOR == 13 && defined(MUTAGEN_RECORDED_VOICES)
#define AIMS_ADAGIO 1
#include "Soloist.h"
#elif AIMS_INSTRUMENT_FLAVOR == 12 && defined(MUTAGEN_RECORDED_VOICES)
#define AIMS_ADAGIO 1
#include "Adagio.h"
#else
#define AIMS_ADAGIO 0
#endif
#define AIMS_STRIKE_FM (AIMS_INSTRUMENT_FLAVOR == 19 || AIMS_INSTRUMENT_FLAVOR == 23)
#if AIMS_STRIKE_FM
#include "StrikeFM.h"
#endif
#define AIMS_MODELLED_INSTRUMENT (AIMS_INSTRUMENT_FLAVOR >= 18 && AIMS_INSTRUMENT_FLAVOR <= 24)
#if AIMS_MODELLED_INSTRUMENT
#include "AcousticModels.h"
#endif

class AdvancedVSTiAudioProcessor final : public juce::AudioProcessor,
                                         private juce::AudioProcessorValueTreeState::Listener,
                                         private juce::AsyncUpdater
{
public:
    struct ExternalPadState
    {
        juce::String title;
        juce::String note;
        juce::String preset;
        juce::String sample;
        int midiNote = 36;
        bool canStepLeft = false;
        bool canStepRight = false;
        int personalSlot = 0;
    };

    struct PersonalPadChoice
    {
        juce::String group, title, digest;
    };

    struct VirusPresetMetadata
    {
        bool imported = false;
        juce::String bankLabel;
        juce::String slotLabel;
        juce::String categoryCode;
        juce::String descriptorA;
        juce::String descriptorB;
        juce::String descriptorC;
    };

    AdvancedVSTiAudioProcessor();
    ~AdvancedVSTiAudioProcessor() override;

    void prepareToPlay (double sampleRate, int samplesPerBlock) override;
    void releaseResources() override;
    void reset() override;
    void processBlock (juce::AudioBuffer<float>&, juce::MidiBuffer&) override;

    [[nodiscard]] juce::AudioProcessorEditor* createEditor() override;
    [[nodiscard]] bool hasEditor() const override { return true; }

    [[nodiscard]] const juce::String getName() const override { return JucePlugin_Name; }
    [[nodiscard]] bool acceptsMidi() const override { return true; }
    [[nodiscard]] bool producesMidi() const override { return false; }
    [[nodiscard]] bool isMidiEffect() const override { return false; }
    [[nodiscard]] double getTailLengthSeconds() const override { return 0.0; }

    int getNumPrograms() override;
    int getCurrentProgram() override;
    void setCurrentProgram (int) override;
    const juce::String getProgramName (int) override;
    void changeProgramName (int, const juce::String&) override {}

    void getStateInformation (juce::MemoryBlock& destData) override;
    void setStateInformation (const void* data, int sizeInBytes) override;

    static juce::AudioProcessorValueTreeState::ParameterLayout createParameterLayout();
    [[nodiscard]] juce::StringArray presetNames() const;
    void previewDrumPad (int midiNote, float velocity = 0.9f);
    [[nodiscard]] bool isVec1DrumPadFlavor() const noexcept;
    [[nodiscard]] int externalPadCount() const noexcept;
    [[nodiscard]] bool hasLinnKit() const noexcept;
    [[nodiscard]] bool hasLocalMix() const noexcept;
    [[nodiscard]] int currentKit() const noexcept;
    void selectKit (int);
    [[nodiscard]] bool hasMainKit() const noexcept;
    [[nodiscard]] static juce::StringArray drumKitNames();
    [[nodiscard]] static juce::String padTuningId (int pad) { return "VECPADTUNE_" + juce::String (pad + 1); }
    [[nodiscard]] static juce::String padAttackId (int pad) { return "VECPADATTACK_" + juce::String (pad + 1); }
    [[nodiscard]] static juce::String padPanId (int pad) { return "VECPADPAN_" + juce::String (pad + 1); }
    [[nodiscard]] ExternalPadState getExternalPadState (int padIndex) const;
    void stepExternalPadSample (int padIndex, int delta);
    [[nodiscard]] const std::vector<PersonalPadChoice>& personalPadChoices (int padIndex) const;
    void selectPersonalPadSample (int padIndex, int slot);
    [[nodiscard]] juce::String externalPadLevelParameterId (int padIndex) const;
    [[nodiscard]] juce::String externalPadSustainParameterId (int padIndex) const;
    [[nodiscard]] juce::String externalPadReleaseParameterId (int padIndex) const;
    [[nodiscard]] juce::MidiKeyboardState& getKeyboardState() noexcept { return keyboardState; }
    [[nodiscard]] bool toggleArpHold();
    [[nodiscard]] bool isArpHoldEnabled() const noexcept;
    void panicAllNotes();
    void auditionPresetNote (int midiNote = 60, float velocity = 0.9f, int durationMs = 420);
    [[nodiscard]] VirusPresetMetadata getVirusPresetMetadata (int presetIndex) const;

    // Only the editor consumes these approximate per-channel peaks.
    std::atomic<bool> editorMeterActive { false };
    std::array<std::atomic<float>, 2> editorPeaks {};
    std::array<std::atomic<float>, 2> editorEnvelope {};
    struct EditorFeed
    {
        std::atomic<bool> enabled {false};
        std::atomic<int> rate {44100};
        juce::AbstractFifo fifo {4097};
        std::array<std::array<float,2>,4097> data {};
        void push (const juce::AudioBuffer<float>& buffer,int sampleRate) noexcept
        {
            if (!enabled.load (std::memory_order_relaxed) || buffer.getNumChannels()<2) return;
            rate.store (sampleRate,std::memory_order_relaxed);
            const auto* left=buffer.getReadPointer(0);
            const auto* right=buffer.getReadPointer(1);
            int j=0;
            auto range=fifo.write (juce::jmin (4096,buffer.getNumSamples()));
            range.forEach ([&](int index) { data[(size_t)index]={left[j],right[j]}; ++j; });
        }
    } editorFeed;
    juce::AudioProcessorValueTreeState apvts;

private:
    mutagen::tone::Bank matching;
   #if AIMS_LEAD_TEXTURE
    mutagen::texture::Bank texture;
   #endif
    mutagen::harmonic::Bank harmonics;
   #if defined(MUTAGEN_RECORDED_VOICES)
    const mutagen::recital::Bank& performer = mutagen::recital::Bank::shared();
   #if AIMS_ADAGIO
    const mutagen::concert::Bank& stage = mutagen::concert::Bank::shared();
    mutagen::concert::Analysis bowAnalysis;
   #endif
   #endif
    enum class InstrumentFlavor
    {
        advanced = 0,
        drumMachine,
        bassSynth,
        stringSynth,
        leadSynth,
        padSynth,
        pluckSynth,
        sampler,
        drum808,
        acid303,
        vec1DrumPad,
        piano,
        stringEnsemble,
        violin,
        flute,
        saxophone,
        bassGuitar,
        organ,
        brass,
        mallets,
        choir,
        reeds,
        harp,
        electricPiano,
        uprightBass
    };

    static constexpr int drumVoiceLevelCount = 15;
    static constexpr int vecPadCount = 23;

    enum class OscType
    {
        sine = 0,
        saw,
        square,
        noise,
        sample,
        hypersaw,
        wavetableFormant,
        wavetableComplex,
        wavetableMetal,
        wavetableVocal
    };

    enum class MatrixSource
    {
        off = 0,
        lfo1,
        lfo2,
        lfo3,
        filterEnv,
        ampEnv,
        velocity,
        note,
        random
    };

    enum class MatrixDestination
    {
        off = 0,
        osc1Pitch,
        osc23Pitch,
        pulseWidth,
        resonance,
        filterGain,
        cutoff1,
        cutoff2,
        shape,
        fmAmount,
        panorama,
        assign,
        ampLevel,
        filterBalance,
        oscVolume,
        subOscVolume,
        noiseVolume,
        fxMix,
        fxIntensity,
        delaySend,
        delayTime,
        delayFeedback,
        reverbMix,
        reverbTime,
        lowEqGain,
        midEqGain,
        highEqGain,
        reverbDamping,
        lowEqFreq,
        lowEqQ,
        midEqFreq,
        midEqQ,
        highEqFreq,
        highEqQ,
        masterLevel,
        detune,
        syncAmount,
        gateLength,
        filterEnvAmount,
        osc2Mix,
        ringModAmount
    };

    struct ExternalSampleData;
    struct PianoSampleLibrary;
    struct AcousticSampleLibrary;

    static constexpr int maxVoices = 256;
    static constexpr int maxUnisonOscillators = 8;

    struct VoiceState
    {
        mutagen::tone::Voice matchVoice;
       #if AIMS_LEAD_TEXTURE
        mutagen::texture::Voice textureVoice;
       #endif
        mutagen::harmonic::Voice harmonicEQ;
       #if defined(MUTAGEN_RECORDED_VOICES)
        mutagen::recital::Voice recording;
       #if AIMS_ADAGIO
        mutagen::adagio::Voice desk;
       #endif
       #endif
       #if AIMS_MODELLED_INSTRUMENT
        mutagen::acoustic::Voice acoustic;
       #if AIMS_STRIKE_FM
        mutagen::strike::Voice fmStrike;
       #endif
       #endif
        bool active = false;
        bool arpControlled = false;
        int midiNote = -1;
        int stopFade = 0;
        // Cache only the curve calculation. Both ADSRs still advance every sample.
        float lastAmpInput = -1.0f, lastFilterInput = -1.0f, lastCurve = 0.0f;
        float shapedAmp = 0.0f, shapedFilter = 0.0f;
        float lastPitch = -1.0f, pitchHz = 0.0f;
        float currentMidiNote = -1.0f;
        float targetMidiNote = -1.0f;
        float glideStep = 0.0f, vibratoPhase = 0.0f;
        int glideRemaining = 0, vibratoAge = 0;
        bool keyDown = false;
        float velocity = 0.0f;
        float phase = 0.0f;
        float osc2Phase = 0.0f;
        float subPhase = 0.0f;
        float fmPhase = 0.0f;
        float syncPhase = 0.0f;
        float samplePos = 0.0f;
       #if AIMS_INSTRUMENT_FLAVOR == 7
        SessionTones::Player session;
       #endif
        float noteAge = 0.0f;
        float auxPhase = 0.0f;
        float toneState = 0.0f;
        float colourState = 0.0f;
        float articulationState = 0.0f;
        int externalPadIndex = -1;
        int externalSampleRootMidi = 60;
        double externalSamplePosition = 0.0;
        double padStep = 1.0;
        int padFilter = -1;
        mutagen::kick::Voice kick;
        mutagen::percussion::Voice percussion;
       #if AIMS_INSTRUMENT_FLAVOR == 10
        mutagen::modes::Voice resonator;
       #endif
        float padAttackRate = 0.0f, padAttackPhase = 1.0f;
        float externalSampleGain = 1.0f;
        float externalSampleTuneSemitones = 0.0f;
        int externalSampleLoopStart = 0;
        int externalSampleLoopEnd = 0;
        bool externalSampleLoopEnabled = false;
        std::shared_ptr<const ExternalSampleData> externalSample;
        std::array<float, maxUnisonOscillators> unisonPhases {};
        std::array<float, maxUnisonOscillators + 2> sawBeatPhase {};
        std::array<float, maxUnisonOscillators> unisonSamplePositions {};

        MusicalEnvelope ampEnv;
        MusicalEnvelope filterEnv;
    };

    struct ModMatrixTarget
    {
        int destination = static_cast<int> (MatrixDestination::off);
        float amount = 0.0f;
    };

    struct ModMatrixSlot
    {
        int source = static_cast<int> (MatrixSource::off);
        std::array<ModMatrixTarget, 3> targets {};
    };

    struct SampleModulationSums
    {
        float filterEnvPeak = 0.0f;
        float ampEnvPeak = 0.0f;
        float cutoff1 = 0.0f;
        float cutoff2 = 0.0f;
        float resonance = 0.0f;
        float filterBalance = 0.0f;
        float panorama = 0.0f;
        float fxMix = 0.0f;
        float fxIntensity = 0.0f;
        float delaySend = 0.0f;
        float delayTime = 0.0f;
        float delayFeedback = 0.0f;
        float reverbMix = 0.0f;
        float reverbTime = 0.0f;
        float reverbDamping = 0.0f;
        float lowEqGain = 0.0f;
        float lowEqFreq = 0.0f;
        float lowEqQ = 0.0f;
        float midEqGain = 0.0f;
        float midEqFreq = 0.0f;
        float midEqQ = 0.0f;
        float highEqGain = 0.0f;
        float highEqFreq = 0.0f;
        float highEqQ = 0.0f;
        float masterLevel = 0.0f;
        float filterEnvAmount = 0.0f;
        float notePitch = 0.0f;
        int activeVoices = 0;
    };

    struct RenderParameters
    {
        OscType oscType = OscType::sine;
        int polyphony = 16;
        int unisonVoices = 1;
        std::array<float, maxUnisonOscillators> ratios {};
        int lfo1Shape = 0;
        int lfo2Shape = 0;
        int lfo3Shape = 0;
        int arpMode = 0;
        bool arpEnabled = false;
        bool lfo1Enabled = true;
        bool lfo2Enabled = true;
        bool lfo3Enabled = true;
        bool lfo1EnvMode = false;
        bool lfo2EnvMode = false;
        bool lfo3EnvMode = true;
        bool filter1Enabled = true;
        bool filter2Enabled = true;
        int filterType = 0;
        int filterSlope = 0;
        int osc2Type = 0;
        int osc3Type = static_cast<int> (OscType::square);
        int filter2Type = 0;
        int filter2Slope = 0;
        int fxType = 0;

        float masterLevel = 1.0f;
        bool filterBypassed = false;
        float padGain = 1.0f, padMotion = 0.08f, padBody = 0.10f, padAir = 0.03f;
        float detune = 0.0f;
        float portamentoTime = 0.0f;
        bool fmEnabled = true, syncEnabled = true;
        float osc2Ratio = 1.0f, osc3Ratio = 0.5f;
        int glideMode = 0, glideSamples = 0;
        float vintageGlideCoefficient = 0.0f;
        float vibratoStep = 0.0f, vibratoDelay = 0.0f, vibratoFadeRate = 0.0f;
        float vibratoDepth = 0.0f, wheelDepth = 0.0f, bendRange = 2.0f, pitchOffset = 0.0f;
        float stackPhase = 0.0f;
        float oscTone = 0.08f;
        float fmAmount = 0.0f;
        float syncAmount = 0.0f;
        float gateLength = 8.0f;
        bool fullNote = false;
        std::array<float, 25> vx {};
        float osc1Semitone = 0.0f;
        float osc1Detune = 0.0f;
        float osc1PulseWidth = 0.5f;
        float osc2Semitone = 0.0f;
        float osc2Detune = 0.0f;
        float osc2PulseWidth = 0.5f;
        float osc3Semitone = -12.0f;
        float osc3Detune = 0.0f;
        float osc3PulseWidth = 0.5f;
        float osc2Mix = 0.0f;
        float subOscLevel = 0.0f;
        bool osc3Enabled = true;
        bool monoEnabled = false;
        float noiseLevel = 0.0f;
        float ringModAmount = 0.0f;
        float envCurve = 0.0f;
        bool logEnv = true;
        MusicalContour contour;
        float cutoff = 1200.0f;
        float cutoff2 = 2200.0f;
        float resonance = 0.4f;
        float resonance2 = 0.4f;
        float filterEnvAmount = 0.5f;
        float filterBalance = 0.0f;
        float panorama = 0.0f;
        float keyFollow = 0.0f;
        float lfo1Rate = 2.0f;
        float lfo1Amount = 0.0f;
        int lfo1Destination = 0;
        int lfo1AssignDestination = static_cast<int> (MatrixDestination::off);
        float lfo1Pitch = 0.0f;
        float lfo2Rate = 3.0f;
        float lfo2Amount = 0.0f;
        int lfo2Destination = 5;
        int lfo2AssignDestination = static_cast<int> (MatrixDestination::off);
        float lfo2Filter = 0.0f;
        int arpPattern = 0;
        int arpOctaves = 1;
        float arpRate = 4.0f;
        float arpSwing = 0.0f;
        float arpGate = 0.85f;
        float rhythmGateRate = 8.0f;
        float lfo3Amount = 0.0f;
        int lfo3Destination = 10;
        int lfo3AssignDestination = static_cast<int> (MatrixDestination::ampLevel);
        float rhythmGateDepth = 0.0f;
        float fxMix = 0.0f;
        float fxIntensity = 0.0f;
        float fxRate = 0.65f;
        float fxColour = 0.5f;
        float fxSpread = 0.4f;
        float delaySend = 0.0f;
        float delayTimeSec = 0.32f;
        float delayFeedback = 0.25f;
        float reverbMix = 0.0f;
        float reverbTime = 0.45f;
        float reverbDamping = 0.45f;
        float lowEqGainDb = 0.0f;
        float lowEqFreq = 220.0f;
        float lowEqQ = 0.8f;
        float midEqGainDb = 0.0f;
        float midEqFreq = 1400.0f;
        float midEqQ = 1.1f;
        float highEqGainDb = 0.0f;
        float highEqFreq = 5000.0f;
        float highEqQ = 0.8f;
        int saturationType = 0;
        std::array<ModMatrixSlot, 6> modulationMatrix {};
        float drumMasterLevel = 1.0f;
        float drumKickAttack = 0.5f;
        float drumSnareTone = 0.5f;
        float drumSnareSnappy = 0.5f;
        int sampleBank = 0;
       #if defined(MUTAGEN_RECORDED_VOICES)
        int recording = 0;
        float recordedMix = 1;
       #if AIMS_ADAGIO
        mutagen::adagio::Settings adagio {};
       #endif
       #endif
       #if AIMS_MODELLED_INSTRUMENT
        float excite = 0, shape = 0, motion = 0;
       #if AIMS_STRIKE_FM
        mutagen::strike::Settings fmStrike {};
       #endif
       #if AIMS_INSTRUMENT_FLAVOR == 20
        float sectionDepth = 0;
       #endif
       #endif
        float sampleStart = 0.0f;
        float sampleEnd = 1.0f;
        std::array<float, drumVoiceLevelCount> drumVoiceTunes {
            0.0f, 0.0f, 0.0f, 0.0f, 0.0f,
            0.0f, 0.0f, 0.0f, 0.0f, 0.0f,
            0.0f, 0.0f, 0.0f, 0.0f, 0.0f
        };
        std::array<float, drumVoiceLevelCount> drumVoiceDecays {
            0.5f, 0.5f, 0.5f, 0.5f, 0.5f,
            0.5f, 0.5f, 0.5f, 0.5f, 0.5f,
            0.5f, 0.5f, 0.5f, 0.5f, 0.5f
        };
        std::array<float, drumVoiceLevelCount> drumVoiceLevels {
            1.0f, 1.0f, 1.0f, 1.0f, 1.0f,
            1.0f, 1.0f, 1.0f, 1.0f, 1.0f,
            1.0f, 1.0f, 1.0f, 1.0f, 1.0f
        };
        std::array<float, vecPadCount> externalPadLevels = []
        {
            std::array<float, vecPadCount> values {};
            values.fill (1.0f);
            return values;
        }();
        std::array<float, vecPadCount> externalPadSustainTimes = []
        {
            std::array<float, vecPadCount> values {};
            values.fill (120.0f);
            return values;
        }();
        std::array<float, vecPadCount> externalPadReleaseTimes = []
        {
            std::array<float, vecPadCount> values {};
            values.fill (0.2f);
            return values;
        }();

        juce::ADSR::Parameters ampEnv;
        juce::ADSR::Parameters filterEnv;
    };

    struct ExternalSampleEntry
    {
        juce::String filePath;
        juce::String displayName;
        juce::String presetName;
    };

    struct ExternalPadDefinition
    {
        juce::String folderName;
        juce::String displayName;
        juce::String noteName;
        int midiNote = 36;
        std::vector<ExternalSampleEntry> samples;
    };

    struct ExternalSampleData
    {
        juce::AudioBuffer<float> audio;
        double sampleRate = 44100.0;
        juce::String displayName;
        juce::String presetName;
    };

    struct EqSettingsSnapshot
    {
        bool valid = false;
        double sampleRate = 0.0;
        float lowEqGainDb = 0.0f;
        float lowEqFreq = 220.0f;
        float lowEqQ = 0.8f;
        float midEqGainDb = 0.0f;
        float midEqFreq = 1400.0f;
        float midEqQ = 1.1f;
        float highEqGainDb = 0.0f;
        float highEqFreq = 5000.0f;
        float highEqQ = 0.8f;
    };

   #if AIMS_ADAGIO || AIMS_INSTRUMENT_FLAVOR == 10
    // The extra players carry their own partials. Reserve the whole pool
    // at construction, outside both the audio callback and the host stack.
    std::vector<VoiceState> voices = std::vector<VoiceState> (maxVoices);
   #else
    std::array<VoiceState, maxVoices> voices;
   #endif
   #if AIMS_INSTRUMENT_FLAVOR == 7
    const SessionTones::Bank& sessionBank = SessionTones::Bank::shared();
    std::atomic<float>* sessionVoice = nullptr;
    std::array<unsigned, 128> sessionTurns {};
   #endif
    // Four parallel constant-peak resonators, a notch and a presence bell.
    // This stage precedes stereo panning. Its state is local to each synth.
    struct VocalTract
    {
        struct Resonator
        {
            float s1=0, s2=0, a=0, b=0, c=0, k=1;
            void tune (float hz, float q, float fs)
            {
                const auto g=std::tan (juce::MathConstants<float>::pi * juce::jlimit (35.0f, fs*.445f, hz) / fs);
                k=1.0f/q; a=1.0f/(1.0f+g*(g+k)); b=g*a; c=g*b;
            }
            float band (float x)
            {
                const float v=x-s2, hp1=a*s1+b*v, lp=s2+b*s1+c*v;
                s1=2*hp1-s1; s2=2*lp-s2;
                return hp1*k;
            }
        };
        Resonator bands[6];
        unsigned seed=17367;
        float gain[4]={}, sm[25]={}, wet=0, level=1, bell=0, depth=0;
        int count=0;
        bool warm=false;
        float process (float x, const std::array<float,25>& p, float age, float fs)
        {
            if (p[0]<.5f && wet<=0)
            {
                if (warm) *this=VocalTract{};
                return x;
            }
            const float target=p[0]>.5f ? .01f*p[1] : 0.0f;
            wet+=juce::jlimit (-400.0f/fs,400.0f/fs,target-wet);
            if (--count<=0)
            {
                count=8;
                const float speed=warm ? 1-std::exp (-8.0f/(.002f*fs)) : 1.0f;
                for (int i=0;i<25;++i) sm[i]+=(p[(size_t)i]-sm[i])*speed;
                warm=true;
                const float t=juce::jlimit (0.0f,1.0f,age*1000.0f/sm[21]);
                float env=0;
                switch (juce::roundToInt (p[22]))
                {
                    case 0: env=(1-t)*(1-t)*(1-t); break;
                    case 1: env=1-t*t*(3-2*t); break;
                    case 2: env=t*t*(3-2*t); break;
                    case 3: env=4*t*(1-t); break;
                    case 4: { const float m=std::sin (2*juce::MathConstants<float>::pi*t); env=m*m; break; }
                }
                const float motion=.01f*sm[23]*env;
                constexpr float vowels[5][4]={{800,1170,2530,3530},{530,1840,2480,3470},{285,2250,3030,3760},{520,830,2410,3390},{330,720,2190,3210}};
                const float idx=juce::jlimit (0.0f,4.0f,sm[3]+4*motion);
                const int i=juce::jmin (3,static_cast<int>(idx));
                const float ratio=std::exp2 (sm[4]/12.0f + (p[2]>.5f ? motion : 0.0f));
                for (int j=0;j<4;++j)
                {
                    const auto hz=p[2]>.5f ? sm[8+2*j] : juce::jmap (idx-i,vowels[i][j],vowels[i+1][j]);
                    bands[j].tune (hz*ratio,sm[5],fs);
                    gain[j]=juce::Decibels::decibelsToGain (sm[9+2*j]);
                }
                bands[4].tune (sm[16],sm[17],fs);
                bands[5].tune (sm[19],.93f,fs);
                bell=juce::Decibels::decibelsToGain (sm[20])-1;
                depth=sm[18]*.01f;
                level=juce::Decibels::decibelsToGain (env*sm[24]);
            }
            seed=1664525u*seed+1013904223u;
            const float noise=static_cast<float> (seed>>8)*(1.0f/8388608.0f)-1;
            const float source=x*(1+noise*sm[6]*.024f);
            float y=0;
            for (int j=0;j<4;++j) y+=bands[j].band (source)*gain[j];
            y-=bands[4].band(y)*depth;
            y+=bands[5].band(y)*bell;
            const float d=.01f*sm[7];
            y*=level*1.38f;
            if (d>0) y+=d*(std::tanh (y*(1+5*d))*.78f-y);
            return x+(y-x)*wet;
        }
    } tract;


    RenderParameters renderParams;
    float padOutputGain = -1.0f, bypassBlend = -1.0f;

    double currentSampleRate = 44100.0;
    juce::Random random;
    bool offlineSeeded = false;
    // Prepared off the callback. A note may retain its library while a new bank plays.
    std::array<juce::AudioBuffer<float>, 6> generatedBanks;
    std::array<std::shared_ptr<const AcousticSampleLibrary>, 4> acousticBanks;
    juce::Array<int> arpScratch;
    RenderParameters baseParams;
    bool wasPlaying = false;
    int fadeSamples = 192;
    std::array<std::array<std::atomic<float>*, 7>, vecPadCount> padControls {};
    mutagen::kick::Values kickControls {};
    std::array<mutagen::percussion::Values,mutagen::percussion::last+1> percussionControls {};
   #if AIMS_INSTRUMENT_FLAVOR == 10
    mutagen::modes::State resonatorControls;
   #endif
    std::array<float, vecPadCount> padPosition {}, padCentre {};
    std::atomic<float>* kitSelector = nullptr;
    std::atomic<float>* mixSelector = nullptr;
    std::atomic<float>* roomSelector = nullptr;
    std::atomic<float>* concertSelector = nullptr;
    // Per-pad, per-layer alternation. Only the render thread advances these.
    std::array<std::array<unsigned, 3>, vecPadCount> roomStrikes {};
    [[nodiscard]] static juce::String linnVariantId (int pad) { return "VECKITVOICE_" + juce::String (pad + 1); }
    std::array<std::array<std::atomic<float>*, 7>, 6> matrixControls {};
    std::atomic<float>* cutoffControl = nullptr;
    std::atomic<bool> cutoffDirty { false };
    std::atomic<bool> paramsDirty { true };
    std::atomic<unsigned> parameterEpoch { 0 };
    const juce::StringArray programNames = presetChoicesForFlavor();
    juce::AudioFormatManager audioFormatManager;
    // Keep the virtual machines independent of the main sample selection.
    // Its indices belong to saved projects and must never be re-ordered.
    using PadBank = std::array<std::vector<std::shared_ptr<const ExternalSampleData>>, vecPadCount>;
    static constexpr int builtInKits = 12;
    static constexpr int lmStudioKit = 2;
    static constexpr int ldStudioKit = 8;
    // Retain the original host's eleven normalised VECKIT values, including
    // 1.0 for the user's kit. The two performance sounds are a separate layer.
    static constexpr int localKit = 10, consoleKit = 11, localMix = 12, liveRoomKit = 13, concertKit = 14;
    struct PadCatalogue
    {
        struct SampleEntry
        {
            juce::Time modified;
            juce::int64 bytes = 0;
            std::weak_ptr<const ExternalSampleData> audio;
        };
        juce::File root;
        std::vector<ExternalPadDefinition> pads;
        juce::File personalRoot;
        std::array<std::vector<PersonalPadChoice>, vecPadCount> personal;
        std::array<PadBank, builtInKits> factory;
        PadBank linn, printed;
        bool linnReady = false, printReady = false, mainReady = false;
        // 24-tap, polyphase reconstruction only for the new 32 kHz waves.
        struct Kernel { float taps[24]; };
        std::array<std::array<Kernel, 65>, 24> kernels;
        std::mutex lookup;
        std::map<juce::String, SampleEntry> sounds;
    };
    static void loadFactoryKits (PadCatalogue&);
    static void loadKitData (PadCatalogue&, const char*, int);
    [[nodiscard]] const PadBank* kitAt (int index) const noexcept;
    std::shared_ptr<PadCatalogue> padCatalogue;
    std::array<std::shared_ptr<const ExternalSampleData>, vecPadCount> externalPadSamples {};
    // Positive slots replace just one pad. The callback only acquires prepared audio.
    // Use the shared_ptr atomic functions, as for externalPadSamples. Some
    // Apple libc++ versions lack the C++20 atomic<shared_ptr<T>> specialization.
    std::array<std::shared_ptr<const ExternalSampleData>, vecPadCount> personalSamples {};
    std::array<int, vecPadCount> loadedPersonalSlots {};
    std::mutex personalLoad;
    std::shared_ptr<const PianoSampleLibrary> pianoSampleLibrary;
    std::shared_ptr<const AcousticSampleLibrary> acousticSampleLibrary;
    int loadedAcousticSampleBank = -1;
    std::array<int, vecPadCount> loadedExternalPadIndices = []
    {
        std::array<int, vecPadCount> values {};
        values.fill (-1);
        return values;
    }();

    juce::dsp::StateVariableTPTFilter<float> leftFilter;
    juce::dsp::StateVariableTPTFilter<float> rightFilter;
    juce::dsp::StateVariableTPTFilter<float> leftFilterCascade;
    juce::dsp::StateVariableTPTFilter<float> rightFilterCascade;
    juce::dsp::StateVariableTPTFilter<float> leftFilter2;
    juce::dsp::StateVariableTPTFilter<float> rightFilter2;
    juce::dsp::StateVariableTPTFilter<float> leftFilter2Cascade;
    juce::dsp::StateVariableTPTFilter<float> rightFilter2Cascade;
    juce::dsp::Chorus<float> chorusLeft;
    juce::dsp::Chorus<float> chorusRight;
    juce::dsp::Chorus<float> flangerLeft;
    juce::dsp::Chorus<float> flangerRight;
    juce::dsp::Phaser<float> phaserLeft;
    juce::dsp::Phaser<float> phaserRight;
    juce::dsp::IIR::Filter<float> lowEqLeft;
    juce::dsp::IIR::Filter<float> lowEqRight;
    juce::dsp::IIR::Filter<float> midEqLeft;
    juce::dsp::IIR::Filter<float> midEqRight;
    juce::dsp::IIR::Filter<float> highEqLeft;
    juce::dsp::IIR::Filter<float> highEqRight;
    juce::Reverb reverb;
    juce::AudioBuffer<float> delayBuffer;
    juce::AudioBuffer<float> wetScratchBuffer;
    int delayWritePosition = 0;
    double fxPhase = 0.0, fxPhaseRight = 0.0;
    double preparedBankRate = 0.0;
    float currentFilterEnvPeak = 0.0f;
    EqSettingsSnapshot cachedEqSettings;

    float lfo1Phase = 0.0f;
    float lfo2Phase = 0.0f;
    float lfo3Phase = 0.0f;
    int arpPatternStep = -1;
    int arpNoteIndex = -1;
    int arpOctaveIndex = 0;
    int arpDirection = 1;
    int arpSamplesUntilNextStep = 0;
    int arpGateSamplesRemaining = 0;
    bool arpSwingPhase = false;
    bool arpWasEnabled = false;
    juce::Array<int> heldNotes;
    std::array<float, 128> heldVelocities {};
    float previousPitch = -1.0f, wheel = 0.0f, bend = 0.0f;
    bool noteStartedAtThisSample = false;
    juce::SmoothedValue<float> expressionPitch, expressionVibrato;
    float pitchNow = 0.0f, depthNow = 0.0f;
    void resetExpression() noexcept;
    void setExpressionTargets() noexcept;
    juce::MidiKeyboardState keyboardState;
    std::atomic<int> pendingPresetIndex { -1 };
    std::atomic<bool> pendingExternalPadReload { false };
    std::atomic<bool> arpHoldEnabled { false };
    std::atomic<bool> pendingReleaseHeldNotes { false };
    std::atomic<bool> pendingPanicAllNotes { false };
    std::atomic<int> pendingAuditionNote { -1 };
    std::atomic<int> pendingAuditionVelocity { 114 };
    std::atomic<int> pendingAuditionDurationMs { 420 };
    std::atomic<int> currentProgramIndex { 0 };
    std::atomic<bool> suppressPresetCallback { false };
    int activeAuditionNote = -1;
    int auditionSamplesRemaining = 0;
    juce::SpinLock pendingPreviewMidiLock;
    juce::MidiBuffer pendingPreviewMidi;

    [[nodiscard]] static constexpr InstrumentFlavor buildFlavor() noexcept
    {
#if AIMS_INSTRUMENT_FLAVOR == 1
        return InstrumentFlavor::drumMachine;
#elif AIMS_INSTRUMENT_FLAVOR == 2
        return InstrumentFlavor::bassSynth;
#elif AIMS_INSTRUMENT_FLAVOR == 3
        return InstrumentFlavor::stringSynth;
#elif AIMS_INSTRUMENT_FLAVOR == 4
        return InstrumentFlavor::leadSynth;
#elif AIMS_INSTRUMENT_FLAVOR == 5
        return InstrumentFlavor::padSynth;
#elif AIMS_INSTRUMENT_FLAVOR == 6
        return InstrumentFlavor::pluckSynth;
#elif AIMS_INSTRUMENT_FLAVOR == 7
        return InstrumentFlavor::sampler;
#elif AIMS_INSTRUMENT_FLAVOR == 8
        return InstrumentFlavor::drum808;
#elif AIMS_INSTRUMENT_FLAVOR == 9
        return InstrumentFlavor::acid303;
#elif AIMS_INSTRUMENT_FLAVOR == 10
        return InstrumentFlavor::vec1DrumPad;
#elif AIMS_INSTRUMENT_FLAVOR == 11
        return InstrumentFlavor::piano;
#elif AIMS_INSTRUMENT_FLAVOR == 12
        return InstrumentFlavor::stringEnsemble;
#elif AIMS_INSTRUMENT_FLAVOR == 13
        return InstrumentFlavor::violin;
#elif AIMS_INSTRUMENT_FLAVOR == 14
        return InstrumentFlavor::flute;
#elif AIMS_INSTRUMENT_FLAVOR == 15
        return InstrumentFlavor::saxophone;
#elif AIMS_INSTRUMENT_FLAVOR == 16
        return InstrumentFlavor::bassGuitar;
#elif AIMS_INSTRUMENT_FLAVOR == 17
        return InstrumentFlavor::organ;
#elif AIMS_INSTRUMENT_FLAVOR == 18
        return InstrumentFlavor::brass;
#elif AIMS_INSTRUMENT_FLAVOR == 19
        return InstrumentFlavor::mallets;
#elif AIMS_INSTRUMENT_FLAVOR == 20
        return InstrumentFlavor::choir;
#elif AIMS_INSTRUMENT_FLAVOR == 21
        return InstrumentFlavor::reeds;
#elif AIMS_INSTRUMENT_FLAVOR == 22
        return InstrumentFlavor::harp;
#elif AIMS_INSTRUMENT_FLAVOR == 23
        return InstrumentFlavor::electricPiano;
#elif AIMS_INSTRUMENT_FLAVOR == 24
        return InstrumentFlavor::uprightBass;
#else
        return InstrumentFlavor::advanced;
#endif
    }

    [[nodiscard]] static constexpr bool isDrumFlavor() noexcept
    {
        return buildFlavor() == InstrumentFlavor::drumMachine
               || buildFlavor() == InstrumentFlavor::drum808
               || buildFlavor() == InstrumentFlavor::vec1DrumPad;
    }

    [[nodiscard]] static constexpr bool isSynthDrumFlavor() noexcept
    {
        return buildFlavor() == InstrumentFlavor::drumMachine || buildFlavor() == InstrumentFlavor::drum808;
    }

    [[nodiscard]] static constexpr bool isModelledFlavor() noexcept
    {
        return AIMS_MODELLED_INSTRUMENT;
    }

    [[nodiscard]] static constexpr bool isAcousticFlavor() noexcept
    {
        return isModelledFlavor() || buildFlavor() == InstrumentFlavor::piano
               || buildFlavor() == InstrumentFlavor::stringEnsemble
               || buildFlavor() == InstrumentFlavor::violin
               || buildFlavor() == InstrumentFlavor::flute
               || buildFlavor() == InstrumentFlavor::saxophone
               || buildFlavor() == InstrumentFlavor::bassGuitar
               || buildFlavor() == InstrumentFlavor::organ;
    }

    // Used both when synthesising the fallback bank and when reading it.
    // SFZ regions have independent pitch centres and bypass this oscillator.
    [[nodiscard]] static constexpr float generatedRootHz() noexcept
    {
        if constexpr (buildFlavor() == InstrumentFlavor::stringEnsemble
                      || buildFlavor() == InstrumentFlavor::violin)
            return 196.0f;
        else if constexpr (buildFlavor() == InstrumentFlavor::flute)
            return 523.2511f;
        else if constexpr (buildFlavor() == InstrumentFlavor::saxophone)
            return 220.0f;
        else if constexpr (buildFlavor() == InstrumentFlavor::bassGuitar)
            return 65.4064f;
        else
            return 261.6256f;
    }

    [[nodiscard]] static constexpr bool supportsOffFilterChoice() noexcept
    {
        return isDrumFlavor() || isAcousticFlavor();
    }

    [[nodiscard]] static constexpr bool supportsStack() noexcept
    {
        return ! isDrumFlavor() && ! isAcousticFlavor() && buildFlavor() != InstrumentFlavor::sampler;
    }

    [[nodiscard]] static constexpr bool hasOscTone() noexcept
    {
        return supportsStack() && buildFlavor() != InstrumentFlavor::padSynth
            && buildFlavor() != InstrumentFlavor::leadSynth;
    }

    [[nodiscard]] static constexpr bool isMonophonicFlavor() noexcept
    {
        return buildFlavor() == InstrumentFlavor::bassSynth
               || buildFlavor() == InstrumentFlavor::flute
               || buildFlavor() == InstrumentFlavor::saxophone
               || buildFlavor() == InstrumentFlavor::bassGuitar;
    }

    [[nodiscard]] static constexpr int voiceLimitForFlavor() noexcept
    {
        if constexpr (buildFlavor() == InstrumentFlavor::bassSynth)
            return 1;
        else if constexpr (buildFlavor() == InstrumentFlavor::drumMachine || buildFlavor() == InstrumentFlavor::drum808)
            return 8;
        else if constexpr (buildFlavor() == InstrumentFlavor::vec1DrumPad)
            return 24;
        else if constexpr (buildFlavor() == InstrumentFlavor::stringSynth)
            return maxVoices;
        else if constexpr (buildFlavor() == InstrumentFlavor::leadSynth)
            return 8;
        else if constexpr (buildFlavor() == InstrumentFlavor::padSynth)
            return 8;
        else if constexpr (buildFlavor() == InstrumentFlavor::pluckSynth)
            return 6;
        else if constexpr (buildFlavor() == InstrumentFlavor::sampler)
            return 6;
        else if constexpr (buildFlavor() == InstrumentFlavor::acid303)
            return 1;
        else if constexpr (buildFlavor() == InstrumentFlavor::piano)
            return 16;
        else if constexpr (buildFlavor() == InstrumentFlavor::stringEnsemble)
            return 8;
        else if constexpr (buildFlavor() == InstrumentFlavor::violin)
            return 8;
        else if constexpr (buildFlavor() == InstrumentFlavor::flute)
            return 1;
        else if constexpr (buildFlavor() == InstrumentFlavor::saxophone)
            return 1;
        else if constexpr (buildFlavor() == InstrumentFlavor::bassGuitar)
            return 1;
        else if constexpr (buildFlavor() == InstrumentFlavor::organ)
            return 16;
        else if constexpr (buildFlavor() == InstrumentFlavor::advanced)
            return 8;
        else
            return maxVoices;
    }

    [[nodiscard]] static constexpr int maxUnisonForFlavor() noexcept
    {
        if constexpr (buildFlavor() == InstrumentFlavor::bassSynth
                      || buildFlavor() == InstrumentFlavor::drumMachine
                      || buildFlavor() == InstrumentFlavor::drum808
                      || buildFlavor() == InstrumentFlavor::vec1DrumPad
                      || buildFlavor() == InstrumentFlavor::sampler
                      || buildFlavor() == InstrumentFlavor::pluckSynth
                      || buildFlavor() == InstrumentFlavor::piano
                      || buildFlavor() == InstrumentFlavor::flute
                      || buildFlavor() == InstrumentFlavor::saxophone
                      || buildFlavor() == InstrumentFlavor::bassGuitar
                      || buildFlavor() == InstrumentFlavor::acid303)
            return 1;
        else if constexpr (buildFlavor() == InstrumentFlavor::stringSynth)
            return maxUnisonOscillators;
        else if constexpr (buildFlavor() == InstrumentFlavor::stringEnsemble)
            return 2;
        else if constexpr (buildFlavor() == InstrumentFlavor::violin)
            return 2;
        else if constexpr (buildFlavor() == InstrumentFlavor::padSynth)
            return 2;
        else if constexpr (buildFlavor() == InstrumentFlavor::leadSynth)
            return 1;
        else
            return 2;
    }

    [[nodiscard]] int activeVoiceLimit() const noexcept;
    void handleMidiMessage (const juce::MidiMessage& message);
    float renderVoiceSample (VoiceState& voice, SampleModulationSums& sampleModSums);
    float renderDrumVoiceSample (VoiceState& voice);
    float renderExternalPadVoiceSample (VoiceState& voice);
    float oscSampleForState (float& phase, float& samplePos, float baseFreq, OscType type, float syncAmount, float fmIndex, float pulseWidth, float& beatPhase);
    float waveformAt (float phase, float frequency, OscType type, float clampedPulseWidth, float& beatPhase);
    float basicOscSample (float& phase, float frequency, OscType type, float pulseWidth, float& beatPhase);
    float wavetableOscSample (float& phase, float frequency, float shape, int variant);
    float hypersawSample (float phase, float increment, float shape, float& beatPhase) const;
    float lfoValue (int shape, float phase) const;
    void prepareSampleBanks();
    void buildGeneratedSampleBank (int bankIndex);
    [[nodiscard]] static juce::StringArray sampleBankChoices();
    [[nodiscard]] static juce::StringArray presetChoicesForFlavor();
    void initializeExternalPadLibrary();
    void initializePianoSampleLibrary();
    void initializeAcousticSampleLibrary (int bankIndex);
    void refreshExternalPadSamples();
    void assignPianoSampleToVoice (VoiceState& voice, int midiNote, float velocity);
    void assignAcousticSampleToVoice (VoiceState& voice, int midiNote, float velocity);
    void loadExternalPadSample (int padIndex);
    static juce::String personalPadId (int i) { return "VECPERSONAL_" + juce::String (i + 1); }
    static void readPersonalCatalogue (PadCatalogue&);
    void loadPersonalPadSample (int padIndex);
    std::shared_ptr<const ExternalSampleData> cachedPadSound (const ExternalSampleEntry&);
    [[nodiscard]] std::shared_ptr<const ExternalSampleData> loadExternalSampleData (const juce::File& sourceFile,
                                                                                    const juce::String& displayName,
                                                                                    const juce::String& presetName);
    [[nodiscard]] int externalPadIndexForMidi (int midiNote) const noexcept;
    [[nodiscard]] static juce::String externalPadSampleParameterIdForIndex (int padIndex);
    [[nodiscard]] static juce::String externalPadLevelParameterIdForIndex (int padIndex);
    [[nodiscard]] static juce::String externalPadSustainParameterIdForIndex (int padIndex);
    [[nodiscard]] static juce::String externalPadReleaseParameterIdForIndex (int padIndex);
    void applyAdvancedEffects (juce::AudioBuffer<float>& buffer);
    void ensureWetScratchBufferSize (int numChannels, int numSamples);
    void refreshEqFiltersIfNeeded();

    void updateRenderParameters();
    void applyEnvelopeSettings();
    void applyPendingUiActions (juce::MidiBuffer& midiMessages, int blockSamples);
    void resetArpState();
    void startVoiceForMidiNote (int midiNote, float velocity, int externalPadIndex, bool arpControlled);
    void releaseArpVoices (bool immediate);
    void triggerArpStep();
    void applyPresetByIndex (int presetIndex);
    void setParameterActual (const char* paramId, float value);
    void parameterChanged (const juce::String& parameterID, float newValue) override;
    void handleAsyncUpdate() override;
    float renderInstrumentMultisampleVoice (VoiceState& voice, float soundingMidiNote);

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (AdvancedVSTiAudioProcessor)
};
