#pragma once

#include "MutagenSessionBank.h"
#include <array>
#include <cmath>
#include <cstdint>

// Only AI Sampler links these assets. The shared index is constructed when
// the processor is created. Everything on a note or sample boundary is a
// bounded read from immutable memory, including interpolation and looping.
namespace SessionTones
{
    struct Region
    {
        const char* pcm = nullptr;
        int frames = 0, loop = 0;
        double inversePeriod = 0.;
    };

    struct Bank
    {
        static constexpr int programs = 9, taps = 24, phases = 64, bands = 24;
        struct Kernel { float gain[taps] {}; };
        struct Key { const Region* takes[4][2] {}; };

        std::array<Region, 320> regions {};
        Key keys[programs][128] {};
        Kernel filters[bands][phases + 1] {};
        bool ready = false;

        Bank()
        {
            juce::MemoryInputStream stream (MutagenSessionBank::SessionTones_mtg,
                                            MutagenSessionBank::SessionTones_mtgSize, false);
            if (stream.readInt() != 0x31534553 || stream.readInt() != 32000) return;
            const auto count = stream.readInt();
            if (count < 1 || count > (int) regions.size()) return;
            for (int i = 0; i < count; ++i)
            {
                if (stream.getNumBytesRemaining() < 12) return;
                const int program = stream.readByte() - 1, root = stream.readByte();
                const int layer = stream.readByte(), take = stream.readByte();
                const auto length = stream.readInt(), loop = stream.readInt();
                if (! juce::isPositiveAndBelow (program, programs) || root > 127 || layer >= 4 || take >= 2
                    || length < taps || length > 128000 || loop < 0 || loop > length - taps
                    || stream.getNumBytesRemaining() < 2 * length)
                    return;
                auto& region = regions[(size_t) i];
                region.pcm = MutagenSessionBank::SessionTones_mtg + stream.getPosition();
                region.frames = length;
                region.loop = loop;
                region.inversePeriod = (32000.0 / 440.) * std::exp2 ((69 - root) / 12.);
                keys[program][root].takes[layer][take] = &region;
                stream.skipNextBytes (length * 2);
            }

            for (auto& row : keys)
            {
                // Only consider real roots when filling the gaps.
                std::array<bool, 128> placed {};
                for (int i = 0; i < 128; ++i)
                    placed[(size_t) i] = row[i].takes[0][0] != nullptr;
                for (int i = 0; i < 128; ++i)
                {
                    if (placed[(size_t) i]) continue;
                    int closest = -1;
                    for (int n = 0; n < 128; ++n)
                        if (placed[(size_t) n] && (closest < 0 || std::abs (n-i) < std::abs (closest-i))) closest = n;
                    if (closest < 0) return;
                    row[i] = row[closest];
                }
            }

            const auto pi = juce::MathConstants<double>::pi;
            for (int b = 0; b < bands; ++b)
                for (int p = 0; p <= phases; ++p)
                {
                    auto& h = filters[b][p];
                    const auto cutoff = b == 0 ? 1. : .94 - .037 * (b-1);
                    double total = 0;
                    for (int j = 0; j < taps; ++j)
                    {
                        const auto x = pi * (j - 11. - (double) p / phases);
                        const auto win = .42 + .5 * std::cos (x / 12.) + .08 * std::cos (x / 6.);
                        const auto v = win * (std::abs (x) < 1.e-9 ? cutoff : std::sin (cutoff * x) / x);
                        total += v;
                        h.gain[j] = (float) v;
                    }
                    for (auto& v : h.gain) v /= (float) total;
                }
            ready = true;
        }

        static const Bank& shared()
        {
            static const Bank samples;
            return samples;
        }
    };

    struct Player
    {
        const Region* source = nullptr;
        double position = 0., speed = 0.;
        int end = 0, loop = 0, begin = 0;
        bool wrapped = false;

        void start (const Bank& bank, int program, int key, float velocity, unsigned& turn,
                    float startPoint, float endPoint, double rate) noexcept
        {
            source = nullptr;
            if (program <= 0 || program > Bank::programs || ! bank.ready) return;
            const auto layer = program == 4 ? (velocity < .56f ? 0 : velocity < .7f ? 1 : velocity < .81f ? 2 : 3) : 0;
            const auto& pair = bank.keys[program-1][juce::jlimit (0, 127, key)].takes[layer];
            source = pair[1] == nullptr ? pair[0] : pair[turn++ & 1u];
            if (source == nullptr) return;
            const int total = source->frames;
            begin = juce::jlimit (0, total - 2, juce::roundToInt (total * startPoint));
            position = (double) begin;
            // The original six programs default to 92% end trim. At that
            // setting keep the complete, phase-matched sustain on long tones.
            loop = endPoint >= .91999f && begin <= source->loop ? source->loop : 0;
            end = loop > 0 ? total : juce::jlimit (begin + 1, total, juce::roundToInt (total * endPoint));
            speed = source->inversePeriod / rate;
            wrapped = false;
        }

        float render (const Bank& bank, float hz, bool& active) noexcept
        {
            const auto step = juce::jlimit (0.00001, 16., speed * hz);
            const int integer = (int) position;
            const int sub = juce::roundToInt ((position - integer) * Bank::phases);
            const int band = step <= 1. ? 0 : juce::jlimit (1, Bank::bands-1, 1 + (int) std::ceil ((.94 - .94/step) / .037));
            const auto& filter = bank.filters[band][sub];
            const int left = integer - 11;
            float s = 0.f;
            const auto* pcm = source->pcm;
            const auto sample = [pcm] (int i) noexcept
            {
                return (float) (std::int16_t) juce::ByteOrder::littleEndianShort (pcm + i * 2);
            };
            if (left >= (wrapped ? loop : begin) && left + Bank::taps <= end)
            {
                for (int i = 0; i < Bank::taps; ++i)
                    s += filter.gain[i] * sample (left + i);
            }
            else
            {
                for (int i = 0; i < Bank::taps; ++i)
                {
                    int j = left + i;
                    if (wrapped && j < loop) j += end - loop;
                    if (loop > 0 && j >= end) j -= end - loop;
                    if (j >= begin && j < end) s += filter.gain[i] * sample (j);
                }
            }
            if (begin > 0 && ! wrapped) s *= juce::jmin (1.f, (float) (position - begin) / 65.f);
            if (loop == 0) s *= juce::jmin (1.f, (float) (end - position) / 110.f);
            position += step;
            if (position >= end)
            {
                if (loop == 0) active = false;
                else
                {
                    position -= end - loop;
                    wrapped = true;
                }
            }
            return s * (1.f / 32768.f);
        }
    };
}
