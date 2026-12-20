#pragma once

// A second operator and a separately tuned impact resonance can give
// electric keys and struck metal a bright beginning and a mellow body.
// All pitches follow the sounding frequency, including wheel bends.
namespace mutagen::strike
{
struct Dial
{
    const char* id;
    const char* label;
    const char* caption;
    float lo, hi, initial;
};

inline constexpr Dial controls[] {
    { "STRIKEMIX",    "FM Blend",       "Blend",       0.f, 100.f,   0.f },
    { "STRIKERATIO",  "FM Ratio",       "Ratio",      .5f,   8.f,   2.f },
    { "STRIKEINDEX",  "FM Index",       "Index",       0.f,   8.f,  1.6f },
    { "STRIKETOUCH",  "FM Velocity",    "Velocity",    0.f, 100.f,  35.f },
    { "STRIKEDECAY",  "FM Decay",       "Decay (ms)",  5.f, 1505.f, 92.f },
    { "STRIKEHOLD",   "FM Sustain",     "Sustain",     0.f, 100.f,   4.f },
    { "IMPACTRATIO",  "FM Bell Ratio",  "Bell ratio",  1.f,  15.f, 6.25f },
    { "IMPACTLEVEL",  "FM Bell Level",  "Bell level",  0.f, 100.f,  15.f }
};
using Settings = std::array<float, std::size (controls)>;

struct Voice
{
    float phase = 0, mod = 0, ring = 0;
    float amount = 0, ratio = 0, index = 0, bell = 0, gain = 0;
    float mixStep = 0, ratioStep = 0, indexStep = 0, bellStep = 0, gainStep = 0;
    int remaining = 0;
    bool started = false;

    float apply (float sample, const Settings& p, float hz, float dt, float age, float velocity)
    {
        if (p[0] == 0.f && amount == 0.f && remaining == 0) return sample;
        constexpr int interval = 16;
        if (remaining == 0)
        {
            const float hit = std::exp (-1000.f * age / p[4]);
            const float touch = 1.f - .01f*p[3]*(1.f-velocity);
            const float depth = p[2]*touch*(hit + .01f*p[5]*(1.f-hit));
            auto ramp = [this] (float& value, float& step, float next)
            {
                if (! started) value = next;
                step = (next - value) / float (interval);
            };
            ramp (amount,mixStep,.01f*p[0]);
            ramp (ratio,ratioStep,p[1]);
            ramp (index,indexStep,depth);
            ramp (bell,bellStep,p[6]);
            ramp (gain,gainStep,.01f*p[7]*hit*touch);
            remaining = interval;
            started = true;
        }
        --remaining;
        amount += mixStep;
        ratio += ratioStep;
        index += indexStep;
        bell += bellStep;
        gain += gainStep;
        if (remaining == 0 && p[0] == 0.f && mixStep <= 0.f && std::abs (amount) < 1.e-6f)
            amount = 0.f;

        // Reduce the index at high keys as the sidebands approach Nyquist.
        const float step = std::clamp (hz * dt, 1.e-7f, .49f);
        const float limit = std::max (0.f, (.43f / step - 1.f) / ratio - 1.f);
        const float edge = std::clamp ((.47f - bell*step) * 19.f, 0.f, 1.f);
        constexpr float tau = 6.28318530718f;
        const float body = std::sin (phase*tau + std::min (index,limit) * std::sin (mod*tau));
        const float accent = gain * edge * std::sin (ring*tau);
        const float fm = .73f * (body + accent) / std::sqrt (1.f + gain*gain);
        const auto wrap = [] (float x) { return x - std::floor (x); };
        phase = wrap (phase + step);
        mod = wrap (mod + step*ratio);
        ring = wrap (ring + step*bell);
        return sample + amount*(fm - sample);
    }
};
} // namespace mutagen::strike
