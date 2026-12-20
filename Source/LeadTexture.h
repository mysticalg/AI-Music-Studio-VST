#pragma once

#include <array>
#include <algorithm>
#include <atomic>
#include <cmath>
#include <cstdint>

namespace mutagen::texture
{
// A second, pitched noise oscillator for the lead synth. Sixteen independent
// resonators can follow the keys or stay at fixed formants. All automation
// consists of synth parameters. The excitation is generated at playback.
struct Control
{
    const char* id;
    const char* name;
    const char* label;
    float initial;
};
inline constexpr Control controls[] {
    {"TXMIX",   "Texture Blend", "Blend", 0},
    {"TXWIDE",  "Texture Width", "Width", 60},
    {"TXFOCUS", "Texture Focus", "Focus", 40},
    {"TXSHIFT", "Texture Shift", "Shift", 50},
    {"TXKEY",   "Texture Follow", "Key track", 0},
    {"TXPHASE", "Match Phase", "Phase", 50},
    {"TXLEVEL", "Lead Expression", "Expression", 100},
    {"TXPAN",   "Lead Pan", "Pan", 50},
    {"TX100",   "Texture 100 Hz", "100", 22},
    {"TX141",   "Texture 141 Hz", "141", 27},
    {"TX200",   "Texture 200 Hz", "200", 34},
    {"TX283",   "Texture 283 Hz", "283", 40},
    {"TX400",   "Texture 400 Hz", "400", 50},
    {"TX566",   "Texture 566 Hz", "566", 63},
    {"TX800",   "Texture 800 Hz", "800", 75},
    {"TX1130",  "Texture 1130 Hz", "1.13k", 86},
    {"TX1600",  "Texture 1600 Hz", "1.6k", 100},
    {"TX2260",  "Texture 2260 Hz", "2.26k", 94},
    {"TX3200",  "Texture 3200 Hz", "3.2k", 79},
    {"TX4530",  "Texture 4530 Hz", "4.53k", 60},
    {"TX6400",  "Texture 6400 Hz", "6.4k", 48},
    {"TX9050",  "Texture 9050 Hz", "9.05k", 35},
    {"TX12800", "Texture 12800 Hz", "12.8k", 24},
    {"TX18100", "Texture 18100 Hz", "18.1k", 16},
};
inline constexpr size_t bands = 16, start = 8;
static_assert (start + bands == std::size (controls));

struct Bank
{
    std::array<std::atomic<float>*, std::size (controls)> raw {};
    std::array<float, bands> amplitude {};
    float period = 1.f / 48000.f, amount = 0, pan = 0, focus = 0, shift = 0, follow = 0, phase = 0;
    float left = 1, right = 1, targetL = 1, targetR = 1;
    void prepare (juce::AudioProcessorValueTreeState& state, double rate)
    {
        period = 1.f / float (std::max (8000., rate));
        for (size_t i = 0; i < raw.size(); ++i) raw[i] = state.getRawParameterValue (controls[i].id);
        read();
        left = targetL;
        right = targetR;
    }
    void balance (float& l, float& r) noexcept
    {
        const auto speed = std::min (1.f, period * 1450.f);
        const auto ramp = [speed] (float& now, float target)
        {
            now = std::abs (target-now) < .00001f ? target : now + speed * (target-now);
        };
        ramp (left, targetL);
        ramp (right, targetR);
        l *= left;
        r *= right;
    }
    void read() noexcept
    {
        const auto dial = [&] (size_t i) { return raw[i]->load (std::memory_order_relaxed) * .01f; };
        amount = dial (0);
        phase = 2.f * dial (5) - 1.f;
        const auto expression = dial (6), position = dial (7);
        if (position == .5f) targetL = targetR = expression;
        else
        {
            targetL = 1.41421356f * expression * std::cos (1.57079633f * position);
            targetR = 1.41421356f * expression * std::sin (1.57079633f * position);
        }
        if (amount == 0.f) return;
        pan = dial (1);
        const auto shape = dial (2);
        focus = 1.3f + 12.7f * shape * shape;
        shift = 2.f * dial (3) - 1.f;
        follow = dial (4);
        float power = .0001f;
        for (size_t i = 0; i < bands; ++i)
        {
            amplitude[i] = dial (start + i);
            power += amplitude[i] * amplitude[i];
        }
        const auto scale = .5374f / std::sqrt (power);
        for (auto& value : amplitude) value *= scale;
    }
};

struct Filter
{
    float a = 1, b = 0, c = 0, gain = 0;
    // Two cascaded topology-preserving band passes. Prewarp both the
    // centre and the noise bandwidth so the level follows the controls
    // at different sample rates. Taper bands approaching Nyquist.
    void tune (float ratio, float q)
    {
        const auto edge = std::clamp ((.49f - ratio) * 20.f, 0.f, 1.f);
        ratio = std::clamp (ratio, .00005f, .475f);
        const auto angle = 3.14159265f * ratio;
        const auto g = std::tan (angle);
        a = 1.f / (1.f + g * (g + 1.f / q));
        b = a * g;
        c = b * g;
        gain = edge * std::sqrt (12.f * q / std::sin (2.f * angle)) / (q*q);
    }
    struct State
    {
        float first = 0, second = 0;
        float run (const Filter& f, float input) noexcept
        {
            const auto diff = input - second;
            const auto pass = f.a * first + f.b * diff;
            second += 2.f * (f.b * first + f.c * diff);
            first = 2.f * pass - first;
            return pass;
        }
    };
};

struct Voice
{
    struct Band
    {
        Filter filter;
        Filter::State m1, m2, s1, s2;
        float volume = 0;
    };
    std::array<Band, bands> note {};
    uint32_t seed = 1;
    float side = 0, prevRatio = -1, prevFocus = -1, mix = 0, phase = 0, width = 0;
    uint32_t tick = 0;
    void start (int midi, const Bank& bank) noexcept
    {
        *this = Voice {};
        seed = 0x67486f3du * uint32_t (1 + midi);
        mix = bank.amount;
        width = bank.pan;
        phase = bank.phase;
    }
    float noise() noexcept
    {
        seed ^= seed << 13;
        seed ^= seed >> 17;
        seed ^= seed << 5;
        return float (seed >> 8) * (1.f / 8388608.f) - 1.f;
    }
    void tune (const Bank& bank, float hz) noexcept
    {
        const auto ratio = 100.f * bank.period * std::exp2 (bank.shift) *
            (bank.follow > 0 ? std::pow (std::max (.01f, hz / 261.62557f), bank.follow) : 1.f);
        if (ratio == prevRatio && bank.focus == prevFocus) return;
        auto centre = ratio;
        for (auto& band : note)
        {
            band.filter.tune (centre, bank.focus);
            centre *= 1.41421356f;
        }
        prevRatio = ratio;
        prevFocus = bank.focus;
    }
    float render (const Bank& bank, const mutagen::tone::Voice& voice, float dry, float hz) noexcept
    {
        side = 0.f;
        if (bank.amount == 0.f && mix == 0.f && bank.phase == 0.f && phase == 0.f) return dry;
        const auto step = std::min (1.f, 800.f * bank.period);
        const auto glide = [step] (float& value, float target)
        {
            value += std::clamp (target - value, -step, step);
        };
        glide (phase, bank.phase);
        if (phase != 0 && voice.blend > 0.f)
        {
            // Quadrature is already available from the Match oscillators.
            // A bounded interchannel angle keeps a mono sum on the root.
            float quad = 0;
            for (int i = 0; i < voice.count; ++i)
            {
                const auto& o = voice.osc[size_t (i)];
                quad += o.x * o.weight;
            }
            const float tangent = phase * voice.blend;
            const float scale = 1.f / std::sqrt (1.f + tangent*tangent);
            dry *= scale;
            side = scale * tangent * quad * voice.envelope;
        }
        glide (mix, bank.amount);
        if (mix <= 0.f) return dry;
        glide (width, bank.pan);
        if ((tick++ & 31) == 0) tune (bank, hz);
        float mid = 0.f, spread = 0.f;
        for (size_t i = 0; i < bands; ++i)
        {
            auto& n = note[i];
            const auto& f = n.filter;
            n.volume += step * (bank.amplitude[i] * f.gain - n.volume);
            const auto u = noise(), v = noise();
            if (n.volume < 1.e-7f) continue;
            mid += n.volume * n.m2.run (f, n.m1.run (f, u));
            spread += n.volume * n.s2.run (f, n.s1.run (f, v));
        }
        const auto wet = std::sqrt (mix / (1.f + width * width));
        const auto original = std::sqrt (1.f - mix);
        side = original * side + wet * width * spread;
        return original * dry + wet * mid;
    }
};
} // namespace mutagen::texture
