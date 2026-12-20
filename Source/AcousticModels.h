#pragma once

// Modal percussion, pressure-sensitive winds, strings and keyboards. One bank
// per voice, no file I/O or allocation in the audio path. Changes in pitch,
// level and spectral emphasis are smoothed over 32 samples.
#include <array>
#include <algorithm>
#include <cmath>
#include <cstdint>

namespace mutagen::acoustic
{
struct Patch
{
    const char* name;
    float attack, decay, hold, release, cutoff, room, width;
    float force, colour, motion;
};

#if AIMS_INSTRUMENT_FLAVOR == 18
inline constexpr const char* macros[] = { "Pressure", "Bell Focus", "Lip Vibrato" };
inline constexpr Patch patches[] {
    { "Solo Trumpet", .022f,.17f,.88f,.104f,8200,.085f,.02f, 58,55,24 },
    { "French Horn", .064f,.51f,.83f,.24f,4200,.15f,.06f, 45,31,18 },
    { "Tenor Trombone", .043f,.24f,.86f,.16f,5400,.11f,.055f, 62,42,17 },
    { "Muted Trumpet", .018f,.12f,.77f,.087f,6800,.065f,.02f, 59,77,34 },
    { "Brass Section", .045f,.32f,.91f,.21f,7400,.14f,.16f, 73,54,26 }
};
#elif AIMS_INSTRUMENT_FLAVOR == 19
inline constexpr const char* macros[] = { "Mallet Hardness", "Bar Damping", "Tremolo" };
inline constexpr Patch patches[] {
    { "Rosewood Marimba", .001f,.88f,.06f,.27f,6200,.088f,.02f, 40,36,0 },
    { "Concert Vibraphone", .002f,1.96f,.31f,.51f,10000,.09f,.035f, 52,22,47 },
    { "Xylophone", .001f,.32f,.03f,.115f,11900,.046f,.01f, 76,68,0 },
    { "Glockenspiel", .001f,2.43f,.26f,.8f,14800,.13f,.023f, 81,25,0 },
    { "Celesta", .002f,1.48f,.08f,.51f,7600,.124f,.043f, 39,27,0 }
};
#elif AIMS_INSTRUMENT_FLAVOR == 21
inline constexpr const char* macros[] = { "Reed Pressure", "Bore", "Vibrato" };
inline constexpr Patch patches[] {
    { "Orchestral Clarinet", .022f,.19f,.94f,.093f,7400,.08f,.015f, 40,35,9 },
    { "Lyric Oboe", .032f,.33f,.91f,.12f,8800,.13f,.025f, 52,55,37 },
    { "Bassoon", .039f,.30f,.89f,.126f,6100,.11f,.013f, 61,32,19 },
    { "Cor Anglais", .054f,.39f,.94f,.15f,6700,.15f,.032f, 57,50,34 },
    { "Bass Clarinet", .037f,.27f,.88f,.12f,5400,.084f,.018f, 56,24,13 }
};
#elif AIMS_INSTRUMENT_FLAVOR == 22
inline constexpr const char* macros[] = { "Nail", "Pluck Position", "Resonance" };
inline constexpr Patch patches[] {
    { "Concert Harp", .002f,1.82f,.19f,.91f,10500,.17f,.034f, 41,35,58 },
    { "Celtic Harp", .002f,1.42f,.14f,.66f,12000,.11f,.025f, 68,21,47 },
    { "Gut Strings", .004f,1.55f,.15f,.72f,7200,.076f,.016f, 18,58,46 },
    { "Harp Harmonics", .003f,1.95f,.29f,.92f,9300,.185f,.065f, 29,54,68 },
    { "Damped Harp", .002f,.46f,.035f,.19f,6600,.05f,.016f, 48,40,13 }
};
#elif AIMS_INSTRUMENT_FLAVOR == 23
inline constexpr const char* macros[] = { "Hammer", "Pickup", "Tremolo" };
inline constexpr Patch patches[] {
    { "Stage Tines", .002f,1.83f,.20f,.34f,7500,.067f,.034f, 44,46,9 },
    { "Reed Combo", .004f,1.07f,.13f,.19f,6200,.042f,.024f, 68,67,25 },
    { "Bright Dyno", .002f,2.2f,.21f,.49f,12800,.135f,.09f, 77,74,4 },
    { "Digital Bell Keys", .001f,1.45f,.21f,.55f,14500,.125f,.14f, 51,86,4 },
    { "Mellow Suitcase", .006f,2.52f,.18f,.47f,5500,.084f,.075f, 25,26,66 }
};
#elif AIMS_INSTRUMENT_FLAVOR == 24
inline constexpr const char* macros[] = { "Finger Attack", "Body", "Damping" };
inline constexpr Patch patches[] {
    { "Jazz Pizzicato", .004f,1.1f,.11f,.21f,4400,.064f,.008f, 42,52,38 },
    { "Damped Walking", .003f,.54f,.063f,.14f,3100,.042f,0, 64,61,73 },
    { "Warm Upright", .006f,1.88f,.23f,.33f,3300,.064f,.007f, 26,32,21 },
    { "Arco Bass", .104f,.45f,.92f,.35f,5200,.138f,.038f, 48,44,12 },
    { "Slap Upright", .001f,.84f,.10f,.16f,10100,.05f,.01f, 89,72,51 }
};
#else
inline constexpr const char* macros[] = { "Breath", "Vowel", "Voice Spread" };
inline constexpr Patch patches[] {
    { "Solo Ah", .045f,.27f,.93f,.18f,6900,.09f,.034f, 21,3,12 },
    { "Chamber Oo", .096f,.48f,.87f,.39f,5300,.19f,.15f, 29,49,51 },
    { "Bright Ee", .051f,.21f,.95f,.21f,8400,.11f,.078f, 18,99,24 },
    { "Mixed Choir", .118f,.6f,.92f,.47f,7000,.24f,.19f, 27,18,72 },
    { "Hummed Mm", .048f,.42f,.92f,.16f,3100,.067f,.03f, 12,62,19 }
};
#endif
inline juce::StringArray names()
{
    juce::StringArray result;
    for (auto& p : patches) result.add (p.name);
    return result;
}

struct Voice
{
    static constexpr float tau = 6.28318530718f;
    struct Mode { float x=1, y=0, sn=0, cs=1, value=0, step=0; };
   #if AIMS_INSTRUMENT_FLAVOR == 20
    // The first 24 oscillators keep the original five patches unchanged.
    // The optional section adds four singers with independent intonation.
    static constexpr size_t capacity = 24 + 4 * 10;
    float sectionDepth = 0, keyPhase = 0;
   #else
    static constexpr size_t capacity = 24;
   #endif
    std::array<Mode, capacity> modes {};
    float noise = 0, amplitude = 0, breath = 0, pulse = 0;
    std::uint32_t rng = 12317;
    int count = 0, clock = 0;

    void start (int key)
    {
        *this = Voice {};
        rng = 354141u * std::uint32_t (key + 1);
       #if AIMS_INSTRUMENT_FLAVOR == 20
        keyPhase = .722f * float (key % 17);
       #endif
        for (size_t i = 0; i < modes.size(); ++i)
        {
            const float phase = .617f * float (i * i + 1) + .013f * key;
            modes[i].x = std::cos (phase);
            modes[i].y = std::sin (phase);
        }
    }
    static float bell (float hz, float centre, float width)
    {
        const auto d = (hz - centre) / width;
        return 1.f / (1.f + d*d);
    }

    void update (float hz, float dt, int program, float t, float velocity,
                 float force, float colour, float motion)
    {
        // Refresh the resonances at the current sounding pitch, including
        // wheel bends and modulation, independent of sample rate.
        const float pressure = std::clamp (.56f * force + .67f * velocity, .08f, 1.18f);
        std::array<float,capacity> gains {}, frequencies {};
        float power = 0;
        int used = 0;
        const auto add = [&] (float frequency, float gain)
        {
            const auto edge = std::clamp ((.488f - frequency * dt) * 25.f, 0.f, 1.f);
            if (used >= int (modes.size())) return;
            const auto i = size_t (used++);
            frequencies[i] = frequency;
            gains[i] = edge * gain;
            power += gains[i] * gains[i];
        };
       #if AIMS_INSTRUMENT_FLAVOR == 18
        const auto lip = std::sin (tau * 5.23f * t) * std::clamp ((t - .094f) * 5.f, 0.f, 1.f);
        const float f = hz * (1.f + .009f * motion * lip - .024f * std::exp (-t * 82.f));
        const bool mute = program == 3, section = program == 4;
        const float formant = (program == 1 ? 590.f : program == 2 ? 890.f : mute ? 1690.f : 1290.f)
                              * (.73f + .54f * colour);
        const float rise = .23f + .77f * (1.f - std::exp (-t * (program == 1 ? 25.f : 67.f)));
        const float edge = (program == 1 ? 3.8f : (mute ? 6.f : 8.5f)) * (.26f + pressure * pressure) * rise;
        for (int i = 1; i <= (section ? 12 : 23); ++i)
        {
            const float n = float (i), partial = n * f;
            const float tube = (mute ? .075f : .47f) + 1.22f * bell (partial, formant, .52f * formant)
                               + .48f * bell (partial, formant * 2.05f, 610.f);
            const auto gain = tube * std::exp (-(n - 1.f) / edge) / std::sqrt (n);
            add (partial, gain);
            if (section) add (partial * (1.0041f + .0012f * lip), gain * .64f);
        }
        breath = .014f * force + .077f * std::exp (-96.f*t);
        amplitude = .65f;
       #elif AIMS_INSTRUMENT_FLAVOR == 19
        // Non-integer bar modes. Harder impacts and high velocities
        // excite the short-lived upper modes disproportionately.
        constexpr float modesByBank[][7] {
            { 1, 4.01f, 9.98f, 17.3f, 24.25f, 2.002f, 6.12f },
            { 1, 3.99f, 10.18f, 16.41f, 22.2f, 2.01f, 4.08f },
            { 1, 3.001f, 6.14f, 10.61f, 14.32f, 2.012f, 8.13f },
            { 1, 2.71f, 5.42f, 8.93f, 13.28f, 18.69f, 1.0027f },
            { 1, 2.015f, 5.47f, 9.21f, 13.47f, 1.006f, 3.02f }
        };
        constexpr float shape[] { 1,.47f,.27f,.14f,.08f,.085f,.08f };
        const auto decay = .32f + 2.7f * colour + (program == 2 ? 1.8f : 0.f);
        for (int i = 0; i < 7; ++i)
        {
            const float ratio = modesByBank[program][i];
            const auto edge = i == 0 ? 1.f : pressure * pressure * (program == 1 ? .55f : 1.f);
            add (hz * ratio, shape[i] * edge * std::exp (-t * decay * (ratio - 1.f)));
        }
        amplitude = .71f * std::exp (-t * decay * .54f)
                         * (1.f - motion * .36f * (1.f - std::cos (tau * t * 5.45f)));
        breath = .38f * pressure * pressure * std::exp (-t * 185.f);
       #elif AIMS_INSTRUMENT_FLAVOR == 21
        // Single reeds favour odd modes of a closed cylindrical bore.
        // A double reed has a broader harmonic series and a prominent
        // upper resonance that stays in the same frequency region.
        const bool cylindrical = program == 0 || program == 4;
        const float taper = std::clamp ((t - .055f) * 6.f, 0.f, 1.f);
        const float oscillation = taper * std::sin (tau * (5.15f + .21f * pressure) * t);
        const float f = hz * (1.f - .014f * std::exp (-67.f*t) + .011f * motion * oscillation);
        constexpr float mainPeak[] { 1170, 1280, 462, 870, 730 };
        constexpr float tip[] { 2480, 2780, 1180, 2080, 1560 };
        const float centre = mainPeak[program] * (.72f + colour * .66f);
        const float brilliance = (.72f + .73f * pressure) * (1.f - .58f*std::exp (-55.f*t));
        for (int h=1; h<=24; ++h)
        {
            const auto n = float (h);
            const float partial = n * f;
            float tube = .29f + 1.13f*bell (partial, centre, .37f*centre)
                           + .52f*bell (partial, tip[program], 352.f);
            if (cylindrical)
            {
                if (h % 2 == 0) tube *= .018f + .18f*pressure*pressure*colour;
                if (h == 1) tube += .50f;
            }
            if (program == 2) tube += .64f*bell (partial, 1620.f, 226.f);
            const float drop = cylindrical ? 5.5f : program == 1 ? 8.7f : 7.2f;
            add (partial, tube*std::exp (-(n-1.f)/(drop*brilliance))/std::pow (n,cylindrical?.55f:.4f));
        }
        amplitude = .64f * (1.f + .052f * motion * oscillation);
        breath = .009f + .012f * force + .097f * std::exp (-98.f*t);
       #elif AIMS_INSTRUMENT_FLAVOR == 22
        // For a pluck, nodes of the vibrating string are determined by
        // the contact position. Upper modes lose energy faster, while
        // sympathetic strings make a gently beating pair in the tail.
        const float contact = .067f + colour*.36f;
        const float stiffness = (program==1 ? .000080f : .000032f)*(.7f+hz/1500.f);
        const float speed = (program==4 ? 5.5f : program==2 ? 2.f : 1.2f) * (1.38f-motion);
        for (int h=1;h<=18;++h)
        {
            const auto n = float (h);
            const float partial = n * hz * std::sqrt (1.f+(n*n-1.f)*stiffness);
            const float node = std::abs (std::sin (tau*.5f*contact*n));
            const float soundboard = 1.f + .6f*bell (partial, 270.f, 90.f) + .35f*bell (partial, 805.f, 194.f);
            const float tone = node * soundboard * std::pow (n, -1.83f+.73f*pressure)
                               * std::exp (-speed*t*(n-1.f)*.52f);
            const float gain = program==3 && h%2==1 ? tone*.09f : tone;
            add (partial, gain);
            if (h<=6) add (partial*(1.0009f+motion*.002f),gain*motion*.45f);
        }
        amplitude = .74f * std::exp (-t*speed*.49f);
        breath = (.11f+.31f*force)*pressure*std::exp (-176.f*t);
       #elif AIMS_INSTRUMENT_FLAVOR == 23
        // The pickup hears the sustained tine and struck, inharmonic
        // upper modes. Keyboard dynamics affect bark and transient
        // brightness independently of note volume.
        const bool reed = program==1;
        const auto drive = pressure*pressure;
        const auto hardness = colour*drive;
        const auto impact = std::exp (-t*(reed ? 13.f : 7.5f));
        const auto bloom = std::exp (-t*(program==3 ? 2.6f : 5.8f));
        const auto f = hz * (1.f+.0034f*drive*std::exp (-t*25.f));
        add (f,1.f);
        add (f*1.0032f,.087f*(1.f-colour));
        add (f*2.f,(reed?.43f:.045f)+hardness*(.18f+.65f*impact));
        add (f*3.f,(.095f+hardness*.39f)*(reed ? .86f : .22f+bloom));
        add (f*4.f,drive*(reed?.21f:.064f)*bloom);
        add (f*5.f,hardness*(reed?.28f:.09f)*impact);
        add (f*6.265f,(program==2?.58f:.25f)*drive*bloom);
        add (f*17.54f,.21f*hardness*impact);
        if (program==3)
        {
            add (hz*2.0009f,.61f*drive*bloom);
            add (hz*4.002f,.46f*colour*impact);
            add (hz*7.013f,.33f*pressure*bloom);
        }
        amplitude = .76f * std::exp (-t*(reed?.8f:.43f)) *
                    (1.f - motion*.34f*(1.f-std::cos (tau*4.53f*t)));
        breath = .18f*drive*std::exp (-t*222.f);
       #elif AIMS_INSTRUMENT_FLAVOR == 24
        const bool bowed=program==3, slap=program==4;
        const float settling = std::exp (-t*34.f);
        const float bend = bowed ? .0032f*std::sin (tau*4.7f*t) : .017f*pressure*settling;
        const float f = hz*(1.f+bend);
        const float loss = bowed ? 0.f : .52f+1.73f*motion;
        for (int h=1;h<=24;++h)
        {
            const auto n = float (h);
            const float partial = n*f*std::sqrt (1.f+.000018f*(n*n-1.f));
            const float body = .45f+1.1f*bell (partial,67.f+colour*59.f,37.f)
                            + .84f*bell (partial,171.f+colour*56.f,69.f)
                            + .47f*bell (partial,580.f,123.f);
            const float touch = bowed ? 1.f : std::abs (std::sin (tau*.5f*n*(.23f-.12f*force)));
            const float edge = std::pow (n,bowed ? -.89f : (-1.63f+.62f*pressure));
            add (partial,touch*body*edge*std::exp (-loss*t*(n-1.f)*.54f));
        }
        amplitude = .76f*std::exp (-t*loss*.5f);
        breath = bowed ? .022f*force : .24f*pressure*std::exp (-t*152.f) +
                        (slap ? .36f*std::exp (-std::abs (t-.029f)*212.f) : 0.f);
       #else
        // Formants live in Hz, while the harmonic series follows the MIDI
        // fundamental. Vowel continuously moves from Ah through Oo to Ee.
        const auto a = std::max (0.f, 1.f-2.f*colour);
        const auto e = std::max (0.f, 2.f*colour-1.f);
        const auto u = 1.f - a - e;
        const auto f1 = 730.f*a + 335.f*u + 280.f*e;
        const auto f2 = 1150.f*a + 840.f*u + 2280.f*e;
        const auto f3 = 2680.f*a + 2320.f*u + 2970.f*e;
        const auto amount = std::clamp ((t-.039f)*4.7f, 0.f, 1.f);
        const auto rise = 1.f - .011f*std::exp (-57.f*t);
        const auto f = rise*hz*(1.f + .0034f * amount * std::sin (tau*t*5.44f));
        for (int i = 1; i <= 16; ++i)
        {
            const float partial = float (i) * f;
            const float throat = .031f + (i == 1 ? .24f : 0.f) + 1.34f*bell (partial, f1, 103.f)
                           + .97f*bell (partial, f2, 146.f) + .45f*bell (partial, f3, 218.f);
            const float gain = throat / std::pow (float (i), program==4 ? 1.38f : .76f);
            add (partial, gain);
            if (i <= 8)
                add (partial * (1.f + motion*(.008f + .0035f*std::sin (tau*t*4.13f))), gain * motion);
        }
       #if AIMS_INSTRUMENT_FLAVOR == 20
        if (sectionDepth > .0001f)
        {
            // Place the singers around the centre pitch. Offsets are in
            // frequency ratios. The vowel peaks stay in Hz and the
            // vibrato builds gradually after the consonant.
            const auto centre = 1.f - .73f * sectionDepth;
            for (int i = 0; i < used; ++i) gains[size_t (i)] *= centre;
            power *= centre * centre;
            for (int j = 0; j < 4; ++j)
            {
                const float seat = float (j) - 1.5f;
                const float phase = keyPhase + 2.39996f * j;
                const float drift = std::sin (phase + tau * (.39f + .083f * j) * t);
                const float vibrato = std::sin (phase + tau * (4.62f + .421f * j) * t);
                const float spread = (.0014f + .0034f * motion) * seat;
                const float pitch = hz * (1.f + spread + .0019f * drift
                                        + (.0026f + .0031f * motion) * amount * vibrato
                                        - .012f * std::exp (-(37.f + 7.f * j) * t));
                const float size = 1.f + .056f * seat + .011f * drift;
                const float onset = std::clamp ((t - .005f * j) * (29.f - 3.f * j), 0.f, 1.f);
                const float level = .61f * sectionDepth * onset * (.94f + .06f * drift);
                for (int i = 1; i <= 10; ++i)
                {
                    const float partial = float (i) * pitch;
                    const float x = partial / size;
                    const float throat = .049f + (i == 1 ? .30f : 0.f)
                                       + 1.24f * bell (x, f1, 133.f)
                                       + .99f * bell (x, f2, 165.f)
                                       + .51f * bell (x, f3, 244.f)
                                       + .28f * bell (x, 3460.f, 390.f);
                    add (partial, level * throat / std::pow (float (i), program == 4 ? 1.3f : .69f));
                }
            }
        }
       #endif
        amplitude = .61f * (.98f + .02f*std::sin (tau*3.94f*t));
        breath = force * (.059f + .18f*std::exp (-26.f*t));
        juce::ignoreUnused (pressure);
       #endif
        const float scale = amplitude / std::sqrt (power + .000001f);
        count = 0;
        for (size_t k = 0; k < modes.size(); ++k)
        {
            auto& m = modes[k];
            const float next = gains[k] * scale;
            m.step = (next - m.value) / 32.f;
            if (next < .000001f && std::abs (m.value) < .000001f) continue;
            count = int (k) + 1;
            m.sn = std::sin (tau * dt * frequencies[k]);
            m.cs = std::cos (tau * dt * frequencies[k]);
            const auto norm = 1.5f - .5f * (m.x*m.x + m.y*m.y);
            m.x *= norm; m.y *= norm;
        }
    }
    float render (float hz, float dt, int program, float t, float velocity,
                  float force, float colour, float motion)
    {
        if (clock == 0)
            update (hz, dt, std::clamp (program, 0, int (std::size (patches)) - 1), t, velocity, force, colour, motion);
        clock = (clock+1) & 31;
        float sum = 0.f;
        for (int i = 0; i < count; ++i)
        {
            auto& m = modes[size_t (i)];
            const auto re = m.x * m.cs - m.y * m.sn;
            m.y = m.x * m.sn + m.y * m.cs;
            m.x = re;
            m.value += m.step;
            sum += m.y * m.value;
        }
        rng = rng * 1664525u + 1013904223u;
        const auto white = float (rng >> 8) / 8388608.f - 1.f;
        noise += .2f * (white - noise);
        pulse += .75f * (white - pulse);
        return sum + (pulse - noise) * breath;
    }
};
} // namespace mutagen::acoustic
