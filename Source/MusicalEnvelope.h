#pragma once

#include <JuceHeader.h>
#include <array>
#include <cmath>

// The graph and the DSP share the same, finite, endpoint-normalised curves.
// Tables are built once per module during construction, never on note-on.
struct MusicalContour
{
    static constexpr int resolution = 4096;
    struct Tables
    {
        std::array<float, resolution + 1> rise {}, fall {};
        Tables() noexcept
        {
            for (int i = 0; i <= resolution; ++i)
            {
                const auto x = static_cast<double> (i) / resolution;
                rise[static_cast<size_t> (i)] = static_cast<float> (std::log1p (32.0 * x));
                fall[static_cast<size_t> (i)] = static_cast<float> (std::exp (-8.0 * x));
            }
        }
    };
    static const Tables& tables() noexcept
    {
        static const Tables values;
        return values;
    }
    const Tables* lut = &tables();
    float riseEnd = 0, riseScale = 1, fallEnd = 0, floor = 0, fallScale = 1;

    MusicalContour() noexcept { set (0); }
    static float read (const std::array<float, resolution + 1>& values, float x) noexcept
    {
        const auto i = static_cast<size_t> (juce::jlimit (0, resolution - 1, static_cast<int> (x)));
        return values[i] + (values[i + 1] - values[i]) * (x - static_cast<float> (i));
    }
    void set (float curve) noexcept
    {
        const float c = juce::jlimit (-1.0f, 1.0f, curve);
        const float k = 9.0f + c * (c < 0.0f ? 8.0f : 23.0f);
        riseEnd = k * (resolution / 32.0f);
        riseScale = 1.0f / read (lut->rise, riseEnd);
        fallEnd = (4.0f + 3.0f * c) * (resolution / 8.0f);
        floor = read (lut->fall, fallEnd);
        fallScale = 1.0f / (1.0f - floor);
    }
    float attack (float x) const noexcept
    {
        return x >= 1.0f ? 1.0f : read (lut->rise, x * riseEnd) * riseScale;
    }
    float tail (float x) const noexcept
    {
        return x >= 1.0f ? 0.0f : (read (lut->fall, x * fallEnd) - floor) * fallScale;
    }
    static float classic (float value, float curve) noexcept
    {
        if (curve == 0.0f)
            return juce::jlimit (0.0001f, 1.0f, value);
        if (curve > 0.0f)
            return std::pow (juce::jlimit (0.0001f, 1.0f, value), 1.0f + 5.0f * curve);
        return 1.0f - std::pow (juce::jlimit (0.0f, 1.0f, 1.0f - value), 1.0f - 5.0f * curve);
    }
};

class MusicalEnvelope
{
public:
    using Parameters = juce::ADSR::Parameters;
    void setSampleRate (double hz) noexcept
    {
        rate = hz;
        classic.setSampleRate (hz);
    }
    void setParameters (Parameters next, bool logMode, const MusicalContour& contour) noexcept
    {
        nextLog = logMode;
        nextCurve = contour;
        auto previous = params;
        params = next;
        classic.setParameters (next);
        if (! useLog || stage == Stage::idle) return;
        // Unrelated automation must never retrigger a slope. For live edits
        // continue from the actual instantaneous level, including release.
        if (stage == Stage::attack && previous.attack != next.attack)
            ramp (stage, 1.0f, remaining (next.attack));
        else if (stage == Stage::decay && (previous.decay != next.decay || previous.sustain != next.sustain))
            ramp (stage, next.sustain, remaining (next.decay));
        else if (stage == Stage::sustain && previous.sustain != next.sustain)
            ramp (Stage::decay, next.sustain, 0.006f);
        else if (stage == Stage::release && previous.release != next.release)
            ramp (stage, 0.0f, remaining (next.release));
    }
    void reset() noexcept
    {
        classic.reset();
        value = 0.0f;
        stage = Stage::idle;
    }
    void noteOn() noexcept
    {
        if (useLog != nextLog) reset();
        useLog = nextLog;
        if (! useLog) { classic.noteOn(); return; }
        ramp (Stage::attack, 1.0f, params.attack);
    }
    void noteOff() noexcept
    {
        if (! useLog) { classic.noteOff(); return; }
        if (stage != Stage::idle && stage != Stage::release)
            ramp (Stage::release, 0.0f, params.release);
    }
    bool isLog() const noexcept { return useLog; }
    bool isActive() const noexcept { return useLog ? stage != Stage::idle : classic.isActive(); }
    float getNextSample() noexcept
    {
        if (! useLog) return classic.getNextSample();
        if (stage == Stage::idle || stage == Stage::sustain) return value;
        if (++elapsed >= duration)
        {
            finish();
            return value;
        }
        const auto t = static_cast<float> (elapsed) * step;
        value = stage == Stage::attack ? start + (target - start) * activeCurve.attack (t)
                                      : target + (start - target) * activeCurve.tail (t);
        return value;
    }

private:
    enum class Stage { idle, attack, decay, sustain, release };
    float remaining (float seconds) const noexcept
    {
        return seconds * (1.0f - static_cast<float> (elapsed) * step);
    }
    void ramp (Stage kind, float goal, float seconds) noexcept
    {
        stage = kind;
        start = value;
        target = goal;
        elapsed = 0;
        duration = juce::roundToInt (rate * seconds);
        activeCurve = nextCurve;
        if (duration <= 0 || start == target) { finish(); return; }
        step = 1.0f / static_cast<float> (duration);
    }
    void finish() noexcept
    {
        value = target;
        if (stage == Stage::attack) ramp (Stage::decay, params.sustain, params.decay);
        else stage = stage == Stage::release ? Stage::idle : Stage::sustain;
    }
    juce::ADSR classic;
    MusicalContour nextCurve, activeCurve;
    Stage stage = Stage::idle;
    Parameters params;
    double rate = 44100.0;
    bool useLog = true, nextLog = true;
    float value = 0.0f, start = 0.0f, target = 0.0f, step = 0.0f;
    int elapsed = 0, duration = 0;
};
