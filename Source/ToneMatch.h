#pragma once
#include "ToneProfiles.h"

// Optional, per-note partials mixed into the source oscillator. The stored
// state is just a set of ordinary automation parameters. No recorded audio,
// filenames or MIDI patterns are kept. A mix of zero is a true bypass.
#include <array>
#include <cmath>
#include <cstdint>
#include <atomic>
#include <algorithm>

namespace mutagen::tone
{
struct Control
{
    const char* id;
    const char* name;
    const char* caption;
    float initial;
};
inline constexpr Control controls[] {
    { "MTBLEND", "Match Blend", "Blend", 0 },
    { "MTSUB", "Match Sub", "Sub", 0 },
    { "MTH01", "Match Partial 1", "Root", 100 },
    { "MTH02", "Match Partial 2", "2nd", 32 },
    { "MTH03", "Match Partial 3", "3rd", 21 },
    { "MTH04", "Match Partial 4", "4th", 14 },
    { "MTH05", "Match Partial 5", "5th", 9 },
    { "MTH06", "Match Partial 6", "6th", 8 },
    { "MTH07", "Match Partial 7", "7th", 6 },
    { "MTH08", "Match Partial 8", "8th", 6 },
    { "MTH09", "Match Partial 9", "9th", 4 },
    { "MTH10", "Match Partial 10", "10th", 4 },
    { "MTH11", "Match Partial 11", "11th", 3 },
    { "MTH12", "Match Partial 12", "12th", 3 },
    { "MTH16", "Match Partial 16", "16th", 2 },
    { "MTH20", "Match Partial 20", "20th", 1 },
    { "MTBODY", "Match Decay", "Decay", 0 },
    { "MTDAMP", "Match Damping", "Damping", 12 },
    { "MTSTRETCH", "Match Stretch", "Stretch", 0 },
    { "MTPAIR", "Match Beating", "Beating", 0 },
    { "MTPUNCH", "Match Strike", "Strike", 4 },
    { "MTAIR", "Match Air", "Air", 0 },
    { "MTTOUCH", "Match Touch", "Touch", 35 },
    { "MTKEY", "Match Key Tilt", "Key tilt", 50 },
    { "MTF1", "Mode 1 Ratio", "Ratio A", 1.50f },
    { "MTV1", "Mode 1 Level", "Level A", 0 },
    { "MTF2", "Mode 2 Ratio", "Ratio B", 2.71f },
    { "MTV2", "Mode 2 Level", "Level B", 0 },
    { "MTF3", "Mode 3 Ratio", "Ratio C", 5.42f },
    { "MTV3", "Mode 3 Level", "Level C", 0 },
    { "MTF4", "Mode 4 Ratio", "Ratio D", 8.93f },
    { "MTV4", "Mode 4 Level", "Level D", 0 },
};
inline constexpr size_t numControls = std::size (controls);
inline constexpr size_t modeStart = 24;
inline constexpr size_t variableModes = 4;
static_assert (modeStart + 2*variableModes == numControls);
inline constexpr std::array<float, 15> ratios { .5f, 1, 2, 3, 4, 5, 6, 7, 8, 9, 10, 11, 12, 16, 20 };
inline constexpr float tau = 6.28318530718f;

inline auto makeParameter (const Control& spec)
{
    if (spec.id[2] == 'F')
        return std::make_unique<juce::AudioParameterFloat> (spec.id, spec.name, .5f, 20.5f, spec.initial);
    return std::make_unique<juce::AudioParameterFloat> (spec.id, spec.name, 0.0f, 100.0f, spec.initial);
}
inline void migrate (juce::ValueTree& patch)
{
    // APVTS retains old parameter values for absent child nodes on some
    // versions. A newly opened pre-Match song must always be dry.
    for (const auto& spec : controls)
        if (! patch.getChildWithProperty ("id", spec.id).isValid())
        {
            juce::ValueTree node ("PARAM");
            node.setProperty ("id", spec.id, nullptr);
            node.setProperty ("value", spec.initial, nullptr);
            patch.addChild (node, -1, nullptr);
        }
}

inline void setFingerprint (juce::AudioProcessorValueTreeState& state, const Profile* tone)
{
    std::array<float, numControls> values {};
    if (tone != nullptr)
    {
        values[0] = 86.f;
        for (size_t i = 0; i < tone->partials.size(); ++i)
            values[i + 1] = 100.f * tone->partials[i];
        const std::array response { tone->decay, tone->damping, tone->stretch, tone->beating,
                                    tone->strike, tone->air, tone->touch, tone->keyTilt };
        static_assert (1 + ratios.size() + response.size() == modeStart);
        for (size_t i = 0; i < response.size(); ++i)
            values[i + 1 + ratios.size()] = 100.f * response[i];
        for (size_t i = 0; i < variableModes; ++i)
        {
            values[modeStart + 2*i] = tone->modes[i].ratio;
            values[modeStart + 2*i + 1] = tone->modes[i].amplitude * 100.f;
        }
    }
   #if AIMS_INSTRUMENT_FLAVOR == 20
    const float depth = tone == nullptr ? 0.f : tone->choirDepth;
    const auto set = [&] (const char* id, float value)
    {
        if (auto* p = state.getParameter (id))
        {
            p->beginChangeGesture();
            p->setValueNotifyingHost (value);
            p->endChangeGesture();
        }
    };
    set ("ACDEPTH", depth);
    if (depth > 0.f)
    {
        set ("ACSHAPE", tone->vowel);
        values[0] = 16.f;
    }
   #endif
   #if defined(MUTAGEN_RECORDED_VOICES) && (AIMS_INSTRUMENT_FLAVOR == 20 || AIMS_INSTRUMENT_FLAVOR == 12 || AIMS_INSTRUMENT_FLAVOR == 13)
   #if AIMS_INSTRUMENT_FLAVOR == 20
    const float selection = tone == nullptr ? 0.f : tone->recordedVoice;
    constexpr auto* selector = "RECVOICE";
   #elif AIMS_INSTRUMENT_FLAVOR == 13
    const float selection = tone == nullptr ? 0.f : tone->soloVoice;
    constexpr auto* selector = "RECVOICE";
   #else
    const float selection = tone == nullptr ? 0.f : tone->bowing;
    constexpr auto* selector = "SECBOW";
   #endif
    const auto selectVoice = [&] (const char* id, float value)
    {
        if (auto* param = state.getParameter (id); param != nullptr && param->getValue() != value)
        {
            param->beginChangeGesture();
            param->setValueNotifyingHost (value);
            param->endChangeGesture();
        }
    };
    // Reset the performance selected by a recorded fingerprint when
    // returning to a synthetic one, including Reset Match controls.
   #if AIMS_INSTRUMENT_FLAVOR == 12
    const auto desk = tone ? tone->adagioVoice : 0.f;
    if (desk > 0.f || state.getParameter ("ADBLEND")->getValue() > 0.f)
        selectVoice ("RECVOICE", desk);
    selectVoice ("ADBLEND", desk > 0.f ? 1.f : 0.f);
    selectVoice ("ADSTAGE", desk > 0.f ? 1.f : 0.f);
    if (desk > 0.f)
    {
        selectVoice ("RECMIX", 1.f);
        values[0] = 0.f;
    }
   #endif
   #if AIMS_INSTRUMENT_FLAVOR == 13
    if (selection > 0.f || state.getParameter ("ADBLEND")->getValue() > 0.f)
        selectVoice (selector, selection);
    selectVoice ("ADBLEND", selection > 0.f ? 1.f : 0.f);
   #else
    selectVoice (selector, selection);
   #endif
    if (selection > 0.f)
    {
        values[0] = 0.f;
        selectVoice ("RECMIX", 1.f);
    }
   #endif
    // Send ordinary edits to the host. Its project snapshot remains
    // self-contained even if a personal tone is later renamed or moved.
    for (size_t i = 0; i < numControls; ++i)
        if (auto* param = state.getParameter (controls[i].id))
        {
            const auto v = tone == nullptr ? param->getDefaultValue() : param->convertTo0to1 (values[i]);
            if (param->getValue() == v) continue;
            param->beginChangeGesture();
            param->setValueNotifyingHost (v);
            param->endChangeGesture();
        }
}

struct Bank
{
    std::array<std::atomic<float>*, numControls> raw {};
    std::array<float, numControls> knobs {};
    std::array<float, ratios.size()+variableModes> amplitude {}, multiplier {}, falloff {};
    float samplePeriod = 1.f / 48000.f, body = 1, strike = 1, level = 0;
    float touch = 0, keyTilt = 0, drift = 0, air = 0, punch = 0;
    static constexpr int stride = 32;

    void prepare (juce::AudioProcessorValueTreeState& state, double rate)
    {
        for (size_t i = 0; i < numControls; ++i)
            raw[i] = state.getRawParameterValue (controls[i].id);
        samplePeriod = 1.f / float (std::max (8000., rate));
        knobs.fill (-1.f);
        read();
    }
    // One pass per host block, with no strings, heap work or locks.
    void read() noexcept
    {
        const float amount = raw.front()->load (std::memory_order_relaxed);
        if (amount <= 0.f)
        {
            level = 0;
            return;
        }
        bool changed = level == 0.f;
        for (size_t i = 0; i < numControls; ++i)
        {
            auto value = raw[i]->load (std::memory_order_relaxed);
            if (i < modeStart || i%2 != 0) value *= .01f;
            changed |= value != knobs[i];
            knobs[i] = value;
        }
        if (! changed)
            return;
        level = knobs[0];
        body = std::exp (-samplePeriod * 18.f * knobs[16] * knobs[16]);
        strike = std::exp (-samplePeriod * 69.f);
        const auto stretch = .0018f * knobs[18] * knobs[18];
        drift = knobs[19] * .0032f;
        punch = .62f * knobs[20];
        air = .17f * knobs[21];
        touch = knobs[22];
        keyTilt = knobs[23] * 2.f - 1.f;
        float total = .00001f;
        for (size_t i = 0; i < ratios.size(); ++i)
        {
            const auto r = ratios[i];
            multiplier[i] = r * std::sqrt (1.f + stretch * std::max (0.f, r*r - 1.f));
            falloff[i] = std::exp (-samplePeriod * stride * 3.4f * knobs[17] * knobs[17]
                                   * std::max (0.f, r - 1.f));
            total += knobs[i+1] * knobs[i+1];
        }
        for (size_t i=0; i<variableModes; ++i)
        {
            const auto k=ratios.size()+i;
            const auto ratio=knobs[modeStart+2*i];
            multiplier[k]=ratio;
            falloff[k]=std::exp (-samplePeriod * stride * 3.4f * knobs[17] * knobs[17]
                                  * std::max (0.f,ratio-1.f));
            amplitude[k]=knobs[modeStart+2*i+1];
            total+=amplitude[k]*amplitude[k];
        }
        const auto scale = .76f / std::sqrt (total);
        for (size_t i = 0; i < ratios.size(); ++i)
            amplitude[i] = knobs[i+1] * scale;
        for (size_t i=ratios.size(); i<amplitude.size(); ++i)
            amplitude[i]*=scale;
    }
};

// Fixed-size rotating phasors. Trigonometry is evaluated at note start or
// during pitch modulation, not once per partial per sample. Oscillators roll
// off smoothly before Nyquist and follow note slides, tuning and vibrato.
struct Voice
{
    struct Partial
    {
        float x = 1, y = 0, cs = 1, sn = 0, weight = 0, tail = 1;
    };
    std::array<Partial, ratios.size()+variableModes+1> osc {};
    uint32_t random = 1;
    float impact = 1, envelope = 1, low = 0, blend = 0;
    int tick = 0, count = 0;
    void start (int note) noexcept
    {
        *this = Voice {};
        random = 0x45d9f3bu * uint32_t (1 + note);
    }
    void refresh (const Bank& bank, float hz, float velocity) noexcept
    {
        const float nyquist = hz * bank.samplePeriod;
        const float brightness = std::clamp (1.f + bank.keyTilt * std::log2 (std::max (.01f, hz / 262.f)) * .32f
            + (velocity - .72f) * bank.touch * 1.43f, .13f, 2.f);
        count = 0;
        for (size_t i = 0; i < osc.size(); ++i)
        {
            auto& o = osc[i];
            const bool pair = i == bank.amplitude.size();
            const size_t k = pair ? size_t (1) : i;
            const float frequency = nyquist * (pair ? 1.f + bank.drift : bank.multiplier[k]);
            const auto edge = std::clamp ((.493f - frequency) * 16.f, 0.f, 1.f);
            const float beating = std::min (.36f, bank.drift * 300.f);
            const float scale = pair ? beating : k == 1 ? 1.f - beating : brightness;
            o.weight = bank.amplitude[k] * edge * scale * o.tail;
            o.tail *= bank.falloff[k];
            if (o.weight < 1.e-5f)
                continue;
            count = int (i) + 1;
            const float phase = tau * frequency;
            o.cs = std::cos (phase);
            o.sn = std::sin (phase);
            const auto norm = 1.5f - .5f * (o.x * o.x + o.y * o.y);
            o.x *= norm;
            o.y *= norm;
        }
    }
    float apply (const Bank& bank, float dry, float hz, float velocity) noexcept
    {
        if (bank.level <= 0.f && blend <= 0.f)
            return dry;
        if (tick == 0)
            refresh (bank, hz, velocity);
        tick = (tick + 1) % Bank::stride;
        float sound = 0;
        for (int i = 0; i < count; ++i)
        {
            auto& o = osc[size_t (i)];
            const auto next = o.x * o.cs - o.y * o.sn;
            o.y = o.x * o.sn + o.y * o.cs;
            o.x = next;
            sound += o.y * o.weight;
        }
        random = random * 1664525u + 1013904223u;
        const float noise = float (random >> 8) * (1.f / 8388608.f) - 1.f;
        low += .22f * (noise - low);
        sound += bank.punch * impact * velocity * (noise - low) + bank.air * low;
        const float step = bank.samplePeriod * 700.f;
        blend += std::clamp (bank.level - blend, -step, step);
        const float result = dry + blend * (sound * envelope - dry);
        impact *= bank.strike;
        envelope *= bank.body;
        return result;
    }
};
} // namespace mutagen::tone
