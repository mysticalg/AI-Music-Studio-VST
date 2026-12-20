#pragma once
#include "ToneProfiles.h"
#include <juce_core/juce_core.h>

namespace mutagen::tone
{
inline juce::File libraryFolder()
{
    return juce::File::getSpecialLocation (juce::File::userApplicationDataDirectory)
        .getChildFile ("Mutagen").getChildFile ("Tone Fingerprints");
}

// Only numerical tone settings and a display name are read by the instrument.
// The host independently resolves the named patch within its bundled roster.
inline juce::Result readProfile (const juce::File& file, Profile& f, juce::var& data)
{
    using namespace juce;
    if (! file.existsAsFile() || ! file.hasReadAccess() || file.getSize() > 32768)
        return Result::fail ("Choose a Mutagen tone JSON file up to 32 KiB.");
    data = JSON::parse (file);
    if (! data.isObject() || data["format"].toString() != "Mutagen tone 1")
        return Result::fail ("Expected a Mutagen tone file.");
    const auto name = data["name"].toString().trim();
    if (! data["name"].isString() || name.isEmpty() || name.length() > 80 || name.containsAnyOf ("\r\n\t"))
        return Result::fail ("Invalid tone name.");
    f.name = name.toStdString();
    bool valid = true;
    auto value = [&] (const var& v, float upper = 1.f)
    {
        if ((v.isDouble() || v.isInt() || v.isInt64()) && double (v) >= 0 && double (v) <= upper)
            return float (double (v));
        valid = false;
        return 0.f;
    };
    auto* partials = data["partials"].getArray();
    if (! partials || partials->size() != int (f.partials.size()))
        return Result::fail ("This tone needs 15 harmonic levels.");
    for (size_t i = 0; i < f.partials.size(); ++i)
        f.partials[i] = value ((*partials)[int (i)]);
    if (*std::max_element (f.partials.begin(), f.partials.end()) <= .025f)
        return Result::fail ("Silent tone profile.");
    value (data["notes"], 2000000.f);
    f.attackMs = value (data["attack_ms"], 60000.f);
    f.releaseMs = value (data["release_ms"], 12000.f);
    f.sustain = value (data["hold"]);
    f.width = value (data["width"]);
    f.decay = value (data["decay"]);
    f.damping = value (data["damping"]);
    f.strike = value (data["strike"]);
    f.air = value (data["air"]);
    f.stretch = value (data["stretch"]);
    f.beating = value (data["beating"]);
    f.touch = value (data["touch"]);
    f.keyTilt = value (data["key_tilt"]);
    f.choirDepth = data.hasProperty ("choir_depth") ? value (data["choir_depth"]) : 0.f;
    f.vowel = data.hasProperty ("vowel") ? value (data["vowel"]) : 0.f;
    f.recordedVoice = data.hasProperty ("recorded_voice") ? value (data["recorded_voice"]) : 0.f;
    f.bowing = data.hasProperty ("section_bowing") ? value (data["section_bowing"]) : 0.f;
    f.adagioVoice = data.hasProperty ("adagio_voice") ? value (data["adagio_voice"]) : 0.f;
    f.soloVoice = data.hasProperty ("solo_voice") ? value (data["solo_voice"]) : 0.f;
    f.modes = Profile{}.modes;
    if (data.hasProperty ("resonances"))
    {
        auto* list = data["resonances"].getArray();
        if (! list || list->size() != int (f.modes.size()))
            return Result::fail ("Expected four resonance settings.");
        for (size_t i = 0; i < f.modes.size(); ++i)
        {
            const auto& m = (*list)[int (i)];
            if (! m.isObject()) return Result::fail ("Invalid resonance.");
            f.modes[i] = {value (m["ratio"], 20.5f), value (m["level"])};
            if (f.modes[i].ratio < .5f) valid = false;
        }
    }
    return valid ? Result::ok() : Result::fail ("The tone contains a missing or invalid measurement.");
}
} // namespace mutagen::tone
