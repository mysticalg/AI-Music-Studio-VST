#include "PluginProcessor.h"
#include "PluginEditor.h"
#include "StudioVirusBank.h"

#if AIMS_INSTRUMENT_FLAVOR == 10
 #include "MutagenMachines.h"
#endif

#if JUCE_WINDOWS
#include <windows.h>
#elif JUCE_MAC || JUCE_LINUX
#include <dlfcn.h>
#endif
#include <limits>
#include <map>
#include <mutex>
#include <set>

#ifndef AIMS_REPO_ROOT_PATH
#define AIMS_REPO_ROOT_PATH "."
#endif

#ifndef AIMS_PIANO_LIBRARY_PATH
#define AIMS_PIANO_LIBRARY_PATH ""
#endif

#ifndef AIMS_OPEN_INSTRUMENT_SAMPLES_PATH
#define AIMS_OPEN_INSTRUMENT_SAMPLES_PATH ""
#endif

namespace
{
constexpr float twoPi = juce::MathConstants<float>::twoPi;
constexpr int pluginStateVersion = 3;
constexpr float eqCacheTolerance = 1.0e-4f;
constexpr std::array<const char*, 15> drumVoiceLevelParamIds {
    "DRUMLEVEL_KICK",
    "DRUMLEVEL_SNARE",
    "DRUMLEVEL_RIM",
    "DRUMLEVEL_CLAP",
    "DRUMLEVEL_CLOSED_HAT",
    "DRUMLEVEL_OPEN_HAT",
    "DRUMLEVEL_LOW_TOM",
    "DRUMLEVEL_MID_TOM",
    "DRUMLEVEL_HIGH_TOM",
    "DRUMLEVEL_CRASH",
    "DRUMLEVEL_RIDE",
    "DRUMLEVEL_COWBELL",
    "DRUMLEVEL_CLAVE",
    "DRUMLEVEL_MARACA",
    "DRUMLEVEL_PERC"
};

constexpr std::array<const char*, 15> drumVoiceLevelNames {
    "Bass Drum Level",
    "Snare Level",
    "Rim Shot Level",
    "Clap Level",
    "Closed Hat Level",
    "Open Hat Level",
    "Low Tom Level",
    "Mid Tom Level",
    "High Tom Level",
    "Crash Level",
    "Ride Level",
    "Cowbell Level",
    "Clave Level",
    "Maraca Level",
    "Perc Level"
};

constexpr std::array<float, 15> drumMachineVoiceLevelDefaults {
    1.0f, 0.96f, 0.72f, 0.9f, 0.84f,
    0.88f, 0.84f, 0.82f, 0.8f, 0.78f,
    0.76f, 0.68f, 0.66f, 0.62f, 0.72f
};

constexpr std::array<float, 15> drum808VoiceLevelDefaults {
    1.08f, 0.94f, 0.7f, 0.8f, 0.72f,
    0.8f, 0.88f, 0.84f, 0.8f, 0.72f,
    0.74f, 0.68f, 0.64f, 0.66f, 0.72f
};

constexpr int vecPadMidiStart = 36;
constexpr int maxVecPadSampleChoices = 4096;
constexpr std::array<const char*, 23> vecPadFolderOrder {
    "VEC1 Bassdrums",
    "VEC1 Bassdrums",
    "VEC1 Snares",
    "VEC1 Snares",
    "VEC1 Claps",
    "VEC1 Claps",
    "VEC1 Cymbals",
    "VEC1 Cymbals",
    "VEC1 Cymbals",
    "VEC1 Cymbals",
    "VEC1 Cymbals",
    "VEC1 Percussion",
    "VEC1 FX",
    "VEC1 Fills",
    "VEC1 BreakBeats",
    "VEC1 303 Acid",
    "VEC1 Long Basses",
    "VEC1 Offbeat Bass",
    "VEC1 Loops",
    "VEC1 Multis",
    "VEC1 Sounds",
    "VEC1 Special Sounds From Produc",
    "VEC1 Vinyl FX and Scratches"
};

constexpr std::array<const char*, 23> vecPadTitles {
    "Bassdrum C",
    "Bassdrum C#",
    "Snare D",
    "Snare D#",
    "Clap E",
    "Clap F",
    "Closed HH",
    "Open HH",
    "Ride",
    "Crash",
    "Rev Crash",
    "Perc",
    "FX",
    "Fills",
    "Breaks",
    "303 Acid",
    "Long Bass",
    "Offbeat",
    "Loops",
    "Multis",
    "Sounds",
    "Special",
    "Vinyl FX"
};

constexpr std::array<const char*, 23> vecPadNotes {
    "C1",  "C#1", "D1",  "D#1", "E1",  "F1",
    "F#1", "G1",  "G#1", "A1",  "A#1", "B1",
    "C2",  "C#2", "D2",  "D#2", "E2",  "F2",
    "F#2", "G2",  "G#2", "A2",  "A#2"
};

// The original Main Library control names remain the parameter IDs shown to
// hosts. Imported percussion has its own readable labels on the pad grid.
constexpr std::array<const char*, 23> personalPadTitles {
    "Kick A", "Kick B", "Snare A", "Snare B", "Clap A", "Clap B",
    "Closed hat", "Open hat", "Ride", "Crash", "Reverse", "Percussion",
    "Perc FX", "Toms / fills", "Toms / rim", "Tom A", "Tom B", "Tom C",
    "Hand drum A", "Multi kick", "Shaker A", "Hand drum B", "Shaker B"
};

constexpr std::array<const char*, 23> vecPadSubfolderNames {
    "",
    "",
    "",
    "",
    "",
    "",
    "VEC1 Close HH",
    "VEC1 Open HH",
    "VEC1 Ride",
    "VEC1 Crash",
    "VEC1 Reverse Crash",
    "",
    "",
    "",
    "",
    "",
    "",
    "",
    "",
    "",
    "",
    "",
    ""
};

juce::StringArray classicOscillatorChoices()
{
    return { "Sine", "Saw", "Square", "Noise", "Sample" };
}

juce::StringArray advancedOscillatorChoices()
{
    return {
        "Sine",
        "Saw",
        "Square",
        "Noise",
        "Sample",
        "HyperSaw",
        "WT Formant",
        "WT Complex",
        "WT Metal",
        "WT Vocal"
    };
}

juce::StringArray builtInAdvancedVirusPresetChoices()
{
    return {
        "Init Saw", "Init Square", "Wide Pad", "Mono Lead",
        "TF Rectify Cm", "Feedy Seq Cm", "Rhy Arp", "Solar Systems Seq Cm",
        "Zipp Cm", "Squib Fm", "Infinity Dbm", "Rev UFO Cm",
        "Lazer Gallop Bbm", "Deep Solar Bass Cm", "Wavepad Cm", "Tweeker",
        "Poly Sin Fm", "Omni Cm", "Mystery G", "Big Sweep Cm"
    };
}

struct ArpPatternStep
{
    bool active = true;
    bool advanceNote = true;
    float velocity = 1.0f;
    float gateScale = 1.0f;
    int octaveOffset = 0;
};

struct ArpPatternDefinition
{
    const char* name = "Straight";
    std::vector<ArpPatternStep> steps;
};

const std::vector<ArpPatternDefinition>& virusArpPatterns()
{
    static const std::vector<ArpPatternDefinition> patterns {
        { "Straight", {
            { true,  true, 1.00f, 1.00f, 0 }, { true,  true, 0.96f, 0.96f, 0 },
            { true,  true, 0.90f, 0.92f, 0 }, { true,  true, 0.96f, 0.96f, 0 },
            { true,  true, 1.00f, 1.00f, 0 }, { true,  true, 0.96f, 0.96f, 0 },
            { true,  true, 0.90f, 0.92f, 0 }, { true,  true, 0.96f, 0.96f, 0 }
        } },
        { "Offbeat", {
            { false, true, 0.00f, 0.00f, 0 }, { true,  true, 0.98f, 0.86f, 0 },
            { false, true, 0.00f, 0.00f, 0 }, { true,  true, 1.00f, 0.86f, 0 },
            { false, true, 0.00f, 0.00f, 0 }, { true,  true, 0.94f, 0.84f, 0 },
            { false, true, 0.00f, 0.00f, 0 }, { true,  true, 1.00f, 0.88f, 0 }
        } },
        { "Gallop", {
            { true,  true, 1.00f, 0.52f, 0 }, { false, true, 0.00f, 0.00f, 0 },
            { true,  true, 0.86f, 0.48f, 0 }, { true,  true, 1.00f, 0.92f, 0 },
            { true,  true, 1.00f, 0.52f, 0 }, { false, true, 0.00f, 0.00f, 0 },
            { true,  true, 0.86f, 0.48f, 0 }, { true,  true, 0.94f, 0.90f, 0 }
        } },
        { "Pulse", {
            { true,  true, 1.00f, 0.46f, 0 }, { true,  true, 0.54f, 0.46f, 0 },
            { true,  true, 0.90f, 0.46f, 0 }, { true,  true, 0.54f, 0.46f, 0 },
            { true,  true, 1.00f, 0.46f, 0 }, { true,  true, 0.54f, 0.46f, 0 },
            { true,  true, 0.90f, 0.46f, 0 }, { true,  true, 0.54f, 0.46f, 0 }
        } },
        { "Broken", {
            { true,  true, 1.00f, 0.82f, 0 }, { true,  false, 0.72f, 0.34f, 0 },
            { false, true, 0.00f, 0.00f, 0 }, { true,  true, 0.90f, 0.78f, 1 },
            { true,  true, 0.82f, 0.68f, 0 }, { false, true, 0.00f, 0.00f, 0 },
            { true,  true, 0.96f, 0.74f, -1 }, { true,  false, 0.62f, 0.36f, -1 }
        } },
        { "Triplet", {
            { true, true, 1.00f, 0.74f, 0 }, { true, true, 0.86f, 0.74f, 0 }, { true, true, 0.92f, 0.74f, 0 },
            { true, true, 1.00f, 0.74f, 1 }, { true, true, 0.86f, 0.74f, 0 }, { true, true, 0.92f, 0.74f, 0 },
            { true, true, 1.00f, 0.74f, 0 }, { true, true, 0.86f, 0.74f, -1 }, { true, true, 0.92f, 0.74f, 0 },
            { true, true, 1.00f, 0.74f, 0 }, { true, true, 0.86f, 0.74f, 0 }, { true, true, 0.92f, 0.74f, 1 }
        } },
        { "Stairs", {
            { true,  true, 0.96f, 0.86f, 0 }, { true,  true, 0.90f, 0.82f, 0 },
            { true,  true, 0.96f, 0.86f, 1 }, { true,  true, 0.90f, 0.82f, 1 },
            { true,  true, 0.96f, 0.86f, 2 }, { true,  true, 0.90f, 0.82f, 2 },
            { true,  true, 0.96f, 0.86f, 1 }, { true,  true, 0.90f, 0.82f, 0 }
        } },
        { "Wide", {
            { true,  true, 1.00f, 0.92f, 0 }, { true,  true, 0.86f, 0.62f, 1 },
            { true,  false, 0.62f, 0.30f, 1 }, { true,  true, 0.94f, 0.82f, -1 },
            { true,  true, 1.00f, 0.92f, 0 }, { true,  true, 0.86f, 0.62f, 1 },
            { true,  false, 0.62f, 0.30f, 1 }, { true,  true, 0.94f, 0.82f, -1 }
        } }
    };

    return patterns;
}

juce::StringArray virusArpPatternChoices()
{
    juce::StringArray choices;
    for (const auto& pattern : virusArpPatterns())
        choices.add (pattern.name);
    return choices;
}

juce::StringArray virusArpModeChoices()
{
    return { "Up", "Down", "UpDown", "Random", "As Played", "Chord" };
}

struct ImportedVirusPresetData
{
    juce::String name;
    juce::String bankLabel;
    juce::String sourceFile;
    int slot = 0;
    std::vector<uint8_t> payload;
};

constexpr std::array<uint8_t, 3> accessManufacturerId { 0x00, 0x20, 0x33 };
constexpr int virusPatchNameOffset = 248;
constexpr int virusPatchNameLength = 10;

juce::String decodeVirusPatchName (const std::vector<uint8_t>& payload)
{
    juce::String result;

    for (int index = 0; index < virusPatchNameLength; ++index)
    {
        const auto offset = virusPatchNameOffset + index;
        if (! juce::isPositiveAndBelow (offset, static_cast<int> (payload.size())))
            break;

        const auto byte = payload[static_cast<size_t> (offset)];
        result += (byte >= 32 && byte <= 126)
                      ? juce::String::charToString (static_cast<juce::juce_wchar> (byte))
                      : " ";
    }

    return result.trim();
}

juce::String shortVirusBankLabel (const juce::File& midiFile, int fileOrdinal)
{
    auto base = midiFile.getFileNameWithoutExtension().trim();
    base = base.retainCharacters ("ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789 ");

    juce::StringArray tokens;
    tokens.addTokens (base, " ", {});
    tokens.removeEmptyStrings();

    juce::String label;
    for (const auto& token : tokens)
    {
        if (token.containsOnly ("0123456789"))
            label << token;
        else
            label << token.substring (0, 1).toUpperCase();
    }

    if (label.isEmpty())
        label = "BANK" + juce::String (fileOrdinal + 1);

    return label.substring (0, 6);
}

std::vector<juce::File> findVirusBankMidiFiles()
{
    std::vector<juce::File> midiFiles;

    auto addMidiFilesFrom = [&midiFiles] (const juce::File& folder)
    {
        if (! folder.isDirectory())
            return;

        auto files = folder.findChildFiles (juce::File::findFiles, false, "*.mid");
        for (const auto& file : files)
        {
            if (! file.getFullPathName().containsIgnoreCase ("__MACOSX"))
                midiFiles.push_back (file);
        }
    };

    auto searchUpwardForFolder = [&addMidiFilesFrom] (juce::File start)
    {
        for (int depth = 0; depth < 12 && start.exists(); ++depth)
        {
            const auto candidate = start.getChildFile ("Virus_TI_EDM_Soundbank_2015");
            if (candidate.isDirectory())
            {
                addMidiFilesFrom (candidate);
                return true;
            }

            start = start.getParentDirectory();
        }

        return false;
    };

    searchUpwardForFolder (juce::File::getCurrentWorkingDirectory());
    searchUpwardForFolder (juce::File::getSpecialLocation (juce::File::currentExecutableFile).getParentDirectory());

   #if JUCE_WINDOWS
    HMODULE moduleHandle = nullptr;
    if (GetModuleHandleExW (GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS | GET_MODULE_HANDLE_EX_FLAG_UNCHANGED_REFCOUNT,
                            reinterpret_cast<LPCWSTR> (&findVirusBankMidiFiles),
                            &moduleHandle) != 0)
    {
        wchar_t modulePath[MAX_PATH] {};
        if (GetModuleFileNameW (moduleHandle, modulePath, MAX_PATH) > 0)
            searchUpwardForFolder (juce::File (juce::String (modulePath)).getParentDirectory());
    }
   #endif

    std::sort (midiFiles.begin(), midiFiles.end(),
               [] (const juce::File& lhs, const juce::File& rhs)
               {
                   return lhs.getFullPathName().compareIgnoreCase (rhs.getFullPathName()) < 0;
               });

    midiFiles.erase (std::unique (midiFiles.begin(), midiFiles.end(),
                                  [] (const juce::File& lhs, const juce::File& rhs)
                                  {
                                      return lhs.getFullPathName().equalsIgnoreCase (rhs.getFullPathName());
                                  }),
                     midiFiles.end());
    return midiFiles;
}

std::vector<ImportedVirusPresetData> loadImportedVirusPresets()
{
    std::vector<ImportedVirusPresetData> presets;
    const auto midiFiles = findVirusBankMidiFiles();
    juce::StringArray usedNames;

    for (int fileIndex = 0; fileIndex < static_cast<int> (midiFiles.size()); ++fileIndex)
    {
        const auto& midiFile = midiFiles[static_cast<size_t> (fileIndex)];
        juce::FileInputStream stream (midiFile);
        if (! stream.openedOk())
            continue;

        juce::MidiFile midi;
        if (! midi.readFrom (stream))
            continue;

        const auto bankLabel = shortVirusBankLabel (midiFile, fileIndex);

        for (int trackIndex = 0; trackIndex < midi.getNumTracks(); ++trackIndex)
        {
            const auto* track = midi.getTrack (trackIndex);
            if (track == nullptr)
                continue;

            for (int eventIndex = 0; eventIndex < track->getNumEvents(); ++eventIndex)
            {
                const auto* event = track->getEventPointer (eventIndex);
                if (event == nullptr || ! event->message.isSysEx())
                    continue;

                const auto* data = event->message.getSysExData();
                const auto dataSize = event->message.getSysExDataSize();
                if (data == nullptr || dataSize < virusPatchNameOffset + virusPatchNameLength)
                    continue;
                if (static_cast<uint8_t> (data[0]) != accessManufacturerId[0]
                    || static_cast<uint8_t> (data[1]) != accessManufacturerId[1]
                    || static_cast<uint8_t> (data[2]) != accessManufacturerId[2])
                    continue;

                ImportedVirusPresetData preset;
                preset.bankLabel = bankLabel;
                preset.sourceFile = midiFile.getFileName();
                preset.slot = static_cast<uint8_t> (data[7]);
                preset.payload.assign (data, data + dataSize);

                auto patchName = decodeVirusPatchName (preset.payload);
                if (patchName.isEmpty())
                    patchName = "Imported " + juce::String (presets.size() + 1);

                auto uniqueName = patchName;
                int duplicateIndex = 2;
                while (usedNames.contains (uniqueName, true))
                    uniqueName = patchName + " (" + bankLabel + " " + juce::String (duplicateIndex++) + ")";

                preset.name = uniqueName;
                usedNames.add (uniqueName);
                presets.push_back (std::move (preset));
            }
        }
    }

    return presets;
}

const std::vector<ImportedVirusPresetData>& importedVirusPresets()
{
    static const auto presets = loadImportedVirusPresets();
    return presets;
}

float importedPayloadNorm (const ImportedVirusPresetData& preset, int offset)
{
    if (preset.payload.empty())
        return 0.0f;

    const auto index = static_cast<size_t> (juce::jlimit (0, static_cast<int> (preset.payload.size()) - 1, offset));
    return static_cast<float> (preset.payload[index]) / 127.0f;
}

bool importedNameContains (const juce::String& lowerName, std::initializer_list<const char*> needles)
{
    for (const auto* needle : needles)
    {
        if (lowerName.containsIgnoreCase (needle))
            return true;
    }

    return false;
}

float importedRange (const ImportedVirusPresetData& preset, int offset, float minValue, float maxValue)
{
    return juce::jmap (importedPayloadNorm (preset, offset), minValue, maxValue);
}

float importedAverageNorm (const ImportedVirusPresetData& preset, int startOffset, int count)
{
    if (preset.payload.empty() || count <= 0)
        return 0.0f;

    double sum = 0.0;
    int actualCount = 0;
    for (int index = 0; index < count; ++index)
    {
        const auto offset = startOffset + index;
        if (! juce::isPositiveAndBelow (offset, static_cast<int> (preset.payload.size())))
            break;

        sum += static_cast<double> (preset.payload[static_cast<size_t> (offset)]) / 127.0;
        ++actualCount;
    }

    if (actualCount == 0)
        return 0.0f;

    return static_cast<float> (sum / static_cast<double> (actualCount));
}

float importedAverageRange (const ImportedVirusPresetData& preset, int startOffset, int count, float minValue, float maxValue)
{
    return juce::jmap (importedAverageNorm (preset, startOffset, count), minValue, maxValue);
}

int importedChoice (const ImportedVirusPresetData& preset, int startOffset, int count, int choiceCount)
{
    if (choiceCount <= 1)
        return 0;

    return juce::jlimit (0, choiceCount - 1,
                         static_cast<int> (std::floor (importedAverageNorm (preset, startOffset, count) * static_cast<float> (choiceCount))));
}

juce::String importedVirusCategoryCode (const ImportedVirusPresetData& preset)
{
    const auto lowerName = preset.name.toLowerCase();
    if (importedNameContains (lowerName, { "pad", "wash", "swell", "choir", "omni", "solar" }))
        return "PAD";
    if (importedNameContains (lowerName, { "lead", "lazer", "solo", "hero", "squib" }))
        return "LEAD";
    if (importedNameContains (lowerName, { "bass", "sub", "303", "acid" }))
        return "BASS";
    if (importedNameContains (lowerName, { "arp", "seq", "step", "gallop" }))
        return "SEQ";
    if (importedNameContains (lowerName, { "pluck", "zip", "chip" }))
        return "PLUCK";
    if (importedNameContains (lowerName, { "ufo", "sweep", "fx", "rev" }))
        return "FX";
    if (importedNameContains (lowerName, { "fm", "sin", "bell", "metal" }))
        return "DIGI";
    return "SYNTH";
}

AdvancedVSTiAudioProcessor::VirusPresetMetadata importedVirusPresetMetadata (const ImportedVirusPresetData& preset)
{
    AdvancedVSTiAudioProcessor::VirusPresetMetadata info;
    info.imported = true;
    info.bankLabel = preset.bankLabel.isEmpty() ? "RAM-I" : preset.bankLabel;
    info.slotLabel = juce::String (preset.slot + 1).paddedLeft ('0', 3);
    info.categoryCode = importedVirusCategoryCode (preset);

    const auto lowerName = preset.name.toLowerCase();
    if (info.categoryCode == "PAD")
        return { true, info.bankLabel, info.slotLabel, info.categoryCode, "ATMOS", "WARM", "WIDE" };
    if (info.categoryCode == "LEAD")
        return { true, info.bankLabel, info.slotLabel, info.categoryCode, "SOLO", "EDGE", "FOCUS" };
    if (info.categoryCode == "BASS")
        return { true, info.bankLabel, info.slotLabel, info.categoryCode, "SUB", "PUNCH", "DRIVE" };
    if (info.categoryCode == "SEQ")
        return { true, info.bankLabel, info.slotLabel, info.categoryCode, "MOTION", "RHYTHM", "STEP" };
    if (info.categoryCode == "PLUCK")
        return { true, info.bankLabel, info.slotLabel, info.categoryCode, "ATTACK", "BRIGHT", "SHORT" };
    if (info.categoryCode == "FX")
        return { true, info.bankLabel, info.slotLabel, info.categoryCode, "SWEEP", "SPACE", "MOTION" };
    if (info.categoryCode == "DIGI")
        return { true, info.bankLabel, info.slotLabel, info.categoryCode, "FM", "GLASS", "METAL" };
    if (importedNameContains (lowerName, { "square" }))
        return { true, info.bankLabel, info.slotLabel, info.categoryCode, "SQUARE", "BRIGHT", "VINTAGE" };
    if (importedNameContains (lowerName, { "saw" }))
        return { true, info.bankLabel, info.slotLabel, info.categoryCode, "SAW", "STACK", "CLASSIC" };
    return { true, info.bankLabel, info.slotLabel, info.categoryCode, "IMPORT", "ACCESS", preset.sourceFile.upToFirstOccurrenceOf (".", false, false).substring (0, 8).toUpperCase() };
}

juce::StringArray virusLfoDestinationChoices()
{
    return {
        "OSC 1",
        "OSC 2/3",
        "PW",
        "RESO",
        "FLT GAIN",
        "CUTOFF 1",
        "CUTOFF 2",
        "SHAPE",
        "FM AMT",
        "PAN",
        "ASSIGN"
    };
}

juce::StringArray matrixSourceChoices()
{
    return {
        "Off",
        "LFO 1",
        "LFO 2",
        "LFO 3",
        "Filter Env",
        "Amp Env",
        "Velocity",
        "Note",
        "Random"
    };
}

juce::StringArray matrixDestinationChoices()
{
    return {
        "Off",
        "Osc1 Pitch",
        "Osc2/3 Pitch",
        "Pulse Width",
        "Resonance",
        "Filter Gain",
        "Cutoff 1",
        "Cutoff 2",
        "Shape",
        "FM Amount",
        "Panorama",
        "Assign",
        "Amp Level",
        "Filter Balance",
        "Osc Volume",
        "Sub Osc Volume",
        "Noise Volume",
        "FX Mix",
        "FX Intensity",
        "Delay Send",
        "Delay Time",
        "Delay Feedback",
        "Reverb Mix",
        "Reverb Time",
        "Low EQ Gain",
        "Mid EQ Gain",
        "High EQ Gain",
        "Reverb Damping",
        "Low EQ Freq",
        "Low EQ Q",
        "Mid EQ Freq",
        "Mid EQ Q",
        "High EQ Freq",
        "High EQ Q",
        "Master Level",
        "Detune",
        "Sync Amount",
        "Gate Length",
        "Filter Env Amt",
        "Osc2 Mix",
        "Ring Mod"
    };
}

struct WavetableFrameDescriptor
{
    std::array<float, 8> harmonics {};
    float phaseWarp = 0.0f;
    float asymmetry = 0.0f;
    float fold = 0.0f;
};

using WavetableFrameSet = std::array<WavetableFrameDescriptor, 5>;

constexpr WavetableFrameSet kVirusFormantFrames { {
    { { 1.00f, 0.24f, 0.12f, 0.08f, 0.04f, 0.02f, 0.00f, 0.00f },  0.02f,  0.01f, 0.02f },
    { { 0.92f, 0.42f, 0.26f, 0.12f, 0.08f, 0.04f, 0.01f, 0.00f },  0.05f,  0.04f, 0.06f },
    { { 0.78f, 0.58f, 0.36f, 0.20f, 0.12f, 0.06f, 0.03f, 0.00f },  0.08f,  0.06f, 0.10f },
    { { 0.62f, 0.46f, 0.52f, 0.30f, 0.18f, 0.10f, 0.06f, 0.02f },  0.11f,  0.10f, 0.14f },
    { { 0.44f, 0.34f, 0.56f, 0.42f, 0.24f, 0.16f, 0.10f, 0.04f },  0.14f,  0.12f, 0.18f }
} };

constexpr WavetableFrameSet kVirusComplexFrames { {
    { { 1.00f, 0.58f, 0.34f, 0.18f, 0.10f, 0.06f, 0.03f, 0.01f },  0.02f, -0.04f, 0.04f },
    { { 0.94f, 0.52f, 0.44f, 0.26f, 0.14f, 0.08f, 0.05f, 0.02f },  0.05f, -0.08f, 0.08f },
    { { 0.86f, 0.46f, 0.40f, 0.34f, 0.22f, 0.12f, 0.07f, 0.03f },  0.08f, -0.12f, 0.12f },
    { { 0.74f, 0.40f, 0.34f, 0.30f, 0.28f, 0.18f, 0.10f, 0.05f },  0.11f, -0.16f, 0.18f },
    { { 0.62f, 0.34f, 0.28f, 0.26f, 0.26f, 0.22f, 0.14f, 0.08f },  0.14f, -0.20f, 0.24f }
} };

constexpr WavetableFrameSet kVirusMetalFrames { {
    { { 1.00f, 0.18f, 0.42f, 0.10f, 0.26f, 0.08f, 0.18f, 0.04f },  0.06f,  0.08f, 0.10f },
    { { 0.92f, 0.14f, 0.48f, 0.16f, 0.32f, 0.12f, 0.24f, 0.06f },  0.10f,  0.12f, 0.18f },
    { { 0.84f, 0.10f, 0.54f, 0.22f, 0.36f, 0.18f, 0.28f, 0.08f },  0.14f,  0.16f, 0.28f },
    { { 0.72f, 0.08f, 0.48f, 0.28f, 0.40f, 0.24f, 0.34f, 0.12f },  0.18f,  0.20f, 0.40f },
    { { 0.60f, 0.06f, 0.40f, 0.34f, 0.44f, 0.30f, 0.38f, 0.16f },  0.22f,  0.24f, 0.54f }
} };

constexpr WavetableFrameSet kVirusVocalFrames { {
    { { 1.00f, 0.22f, 0.08f, 0.22f, 0.06f, 0.03f, 0.00f, 0.00f },  0.02f,  0.02f, 0.02f },
    { { 0.94f, 0.34f, 0.12f, 0.18f, 0.10f, 0.04f, 0.02f, 0.00f },  0.04f,  0.04f, 0.04f },
    { { 0.88f, 0.12f, 0.30f, 0.08f, 0.20f, 0.06f, 0.03f, 0.01f },  0.06f,  0.06f, 0.08f },
    { { 0.82f, 0.26f, 0.10f, 0.24f, 0.12f, 0.08f, 0.03f, 0.02f },  0.08f,  0.08f, 0.10f },
    { { 0.76f, 0.18f, 0.06f, 0.14f, 0.08f, 0.04f, 0.02f, 0.00f },  0.10f,  0.10f, 0.12f }
} };

juce::File bundledInstrumentResourceRoot (const juce::String& folderName);
juce::String regionAttributeValue (const juce::String& line, const juce::String& key);
int regionAttributeInt (const juce::String& line, const juce::String& key, int defaultValue);
float regionAttributeFloat (const juce::String& line, const juce::String& key, float defaultValue);

const WavetableFrameSet& virusWavetableFramesForVariant (int variant)
{
    switch (variant)
    {
        case 0: return kVirusFormantFrames;
        case 1: return kVirusComplexFrames;
        case 2: return kVirusMetalFrames;
        case 3:
        default: return kVirusVocalFrames;
    }
}

float sampleVirusWavetableFrame (float phase,
                                 float frequency,
                                 double sampleRate,
                                 const WavetableFrameDescriptor& frame)
{
    const auto brightnessLimit = juce::jlimit (0.18f, 1.0f,
                                               static_cast<float> ((sampleRate * 0.42) / juce::jmax (frequency * 8.0f, 1.0f)));
    auto warpedPhase = phase + std::sin (twoPi * phase) * frame.phaseWarp * 0.1f;
    warpedPhase += std::sin (twoPi * phase * 2.0f) * frame.asymmetry * 0.025f;
    warpedPhase -= std::floor (warpedPhase);

    float sample = 0.0f;
    float normaliser = 0.0f;

    for (size_t harmonicIndex = 0; harmonicIndex < frame.harmonics.size(); ++harmonicIndex)
    {
        const auto harmonic = static_cast<float> (harmonicIndex + 1);
        if (frequency * harmonic >= static_cast<float> (sampleRate) * 0.45f)
            continue;

        const auto gain = frame.harmonics[harmonicIndex] * brightnessLimit;
        const auto phaseOffset = ((harmonicIndex % 2 == 0) ? frame.asymmetry : -frame.asymmetry) * 0.055f * harmonic;
        sample += std::sin (twoPi * ((warpedPhase * harmonic) + phaseOffset)) * gain;
        normaliser += std::abs (gain);
    }

    if (normaliser > 0.0001f)
        sample /= normaliser;

    const auto folded = std::tanh (sample * (1.0f + frame.fold * 2.8f));
    return juce::jlimit (-1.0f, 1.0f, juce::jmap (juce::jlimit (0.0f, 1.0f, frame.fold * 0.55f), sample, folded));
}

juce::File vecPadLibraryRoot()
{
    const auto bundledRoot = bundledInstrumentResourceRoot ("VEC1");
    if (bundledRoot.isDirectory())
        return bundledRoot;

    // A private plug-in can point to an existing local library. The pointer
    // is local to that bundle. No host, project or global setting is changed.
    const auto custom = bundledInstrumentResourceRoot ("UserKit");
    if (custom.isDirectory())
    {
        const auto file = custom.getChildFile ("VEC1.txt");
        if (! file.existsAsFile() || file.getSize() > 4096)
            return {};
        const auto local = file.loadFileAsString().trim().replaceCharacter ('\\', '/');
        if (! juce::File::isAbsolutePath (local) || local.containsAnyOf ("\r\n"))
            return {};
       #if JUCE_WINDOWS
        if (local.length() < 4 || local.substring (1, 3) != ":/"
            || GetDriveTypeW (local.substring (0, 3).replaceCharacter ('/', '\\').toWideCharPointer()) != DRIVE_FIXED)
            return {};
       #endif
        const juce::File root (local);
        return root.getChildFile ("VEC1 Bassdrums").isDirectory() ? root : juce::File {};
    }

    // Optional user library. A public build must never embed a workstation path.
    const auto chosen = juce::SystemStats::getEnvironmentVariable ("MUTAGEN_VEC1_DIR", {});
    return juce::File::isAbsolutePath (chosen) ? juce::File (chosen) : juce::File {};
}

#if JUCE_DEBUG
juce::File repoLinkedCacheRoot (const juce::String& folderName)
{
    const auto repoRoot = juce::File::createFileWithoutCheckingPath (juce::String (AIMS_REPO_ROOT_PATH));
    if (! repoRoot.isDirectory())
        return {};

    const auto directCacheRoot = repoRoot.getChildFile (".cache").getChildFile (folderName);
    if (directCacheRoot.isDirectory())
        return directCacheRoot;

    auto ancestor = repoRoot;
    for (int depth = 0; depth < 3; ++depth)
    {
        ancestor = ancestor.getParentDirectory();
        if (! ancestor.isDirectory())
            break;

        const auto ancestorCacheRoot = ancestor.getChildFile (".cache").getChildFile (folderName);
        if (ancestorCacheRoot.isDirectory())
            return ancestorCacheRoot;
    }

    const auto siblingParent = repoRoot.getParentDirectory();
    if (! siblingParent.isDirectory())
        return {};

    const auto aiMusicStudioSibling = siblingParent.getChildFile ("AI-Music-Studio").getChildFile (".cache").getChildFile (folderName);
    if (aiMusicStudioSibling.isDirectory())
        return aiMusicStudioSibling;

    for (const auto& sibling : siblingParent.findChildFiles (juce::File::findDirectories, false))
    {
        if (sibling.getFullPathName() == repoRoot.getFullPathName())
            continue;

        const auto siblingCacheRoot = sibling.getChildFile (".cache").getChildFile (folderName);
        if (siblingCacheRoot.isDirectory())
            return siblingCacheRoot;
    }

    return {};
}

juce::File configuredLibraryRoot (const juce::String& configuredPath)
{
    if (configuredPath.trim().isEmpty())
        return {};

    const auto configuredRoot = juce::File::createFileWithoutCheckingPath (configuredPath);
    if (configuredRoot.isDirectory())
        return configuredRoot;

    return {};
}

#endif

juce::File pianoLibraryRoot()
{
    const auto bundledRoot = bundledInstrumentResourceRoot ("Piano");
    if (bundledRoot.isDirectory())
        return bundledRoot;

   #if JUCE_DEBUG
    const auto configuredRoot = configuredLibraryRoot (juce::String (AIMS_PIANO_LIBRARY_PATH));
    if (configuredRoot.isDirectory())
        return configuredRoot;

    return repoLinkedCacheRoot ("SplendidGrandPiano");
   #else
    return {};
   #endif
}

juce::File openInstrumentSamplesRoot()
{
    const auto bundledRoot = bundledInstrumentResourceRoot ("OpenInstrumentSamples");
    if (bundledRoot.isDirectory())
        return bundledRoot;

   #if JUCE_DEBUG
    const auto configuredRoot = configuredLibraryRoot (juce::String (AIMS_OPEN_INSTRUMENT_SAMPLES_PATH));
    if (configuredRoot.isDirectory())
        return configuredRoot;

    return repoLinkedCacheRoot ("OpenInstrumentSamples");
   #else
    return {};
   #endif
}

juce::String normalizeRepoRelativePath (const juce::String& rawPath)
{
    std::vector<juce::String> parts;
    juce::StringArray tokens;
    tokens.addTokens (rawPath.replaceCharacter ('\\', '/'), "/", {});
    tokens.removeEmptyStrings();

    for (const auto& rawToken : tokens)
    {
        const auto token = rawToken.trim();
        if (token.isEmpty() || token == ".")
            continue;
        if (token == "..")
        {
            if (! parts.empty())
                parts.pop_back();
            continue;
        }

        parts.push_back (token);
    }

    juce::StringArray result;
    for (const auto& part : parts)
        result.add (part);
    return result.joinIntoString ("/");
}

juce::File resolveSfzPath (const juce::File& baseDir, const juce::String& relativePath)
{
    if (relativePath.isEmpty())
        return {};

    if (juce::File::isAbsolutePath (relativePath))
        return juce::File::createFileWithoutCheckingPath (relativePath);

    return juce::File::createFileWithoutCheckingPath (
        normalizeRepoRelativePath ((baseDir.getFullPathName().replaceCharacter ('\\', '/')) + "/" + relativePath));
}

using SfzOpcodeMap = std::map<juce::String, juce::String>;

std::vector<std::pair<juce::String, juce::String>> parseSfzOpcodes (const juce::String& line)
{
    std::vector<std::pair<juce::String, juce::String>> result;
    auto cursor = 0;

    auto isOpcodeKeyChar = [] (juce_wchar c) noexcept
    {
        return juce::CharacterFunctions::isLetterOrDigit (c) || c == '_';
    };

    while (cursor < line.length())
    {
        while (cursor < line.length() && juce::CharacterFunctions::isWhitespace (line[cursor]))
            ++cursor;

        const auto equalsIndex = line.indexOfChar (cursor, '=');
        if (equalsIndex <= cursor)
            break;

        const auto key = line.substring (cursor, equalsIndex).trim().toLowerCase();
        if (key.isEmpty())
            break;

        auto valueEnd = line.length();
        for (auto index = equalsIndex + 1; index < line.length(); ++index)
        {
            if (! juce::CharacterFunctions::isWhitespace (line[index]))
                continue;

            auto probe = index + 1;
            while (probe < line.length() && juce::CharacterFunctions::isWhitespace (line[probe]))
                ++probe;

            auto keyEnd = probe;
            while (keyEnd < line.length() && isOpcodeKeyChar (line[keyEnd]))
                ++keyEnd;

            if (keyEnd > probe && keyEnd < line.length() && line[keyEnd] == '=')
            {
                valueEnd = index;
                break;
            }
        }

        result.emplace_back (key, line.substring (equalsIndex + 1, valueEnd).trim());
        cursor = valueEnd;
    }

    return result;
}

int midiNoteFromSfzValue (const juce::String& rawValue, int defaultValue)
{
    const auto value = rawValue.trim();
    if (value.isEmpty())
        return defaultValue;

    if (value.containsOnly ("-0123456789"))
        return value.getIntValue();

    auto normalised = value.toLowerCase().replace ("b", "b", false);
    normalised = normalised.retainCharacters ("abcdefg#b-0123456789");
    if (normalised.isEmpty())
        return defaultValue;

    juce::String notePart;
    juce::String octavePart;
    for (auto index = 0; index < normalised.length(); ++index)
    {
        const auto c = normalised[index];
        if ((c >= '0' && c <= '9') || c == '-')
        {
            notePart = normalised.substring (0, index);
            octavePart = normalised.substring (index);
            break;
        }
    }

    if (notePart.isEmpty() || octavePart.isEmpty())
        return defaultValue;

    static const std::map<juce::String, int> semitoneMap {
        { "c", 0 },  { "c#", 1 }, { "db", 1 }, { "d", 2 },  { "d#", 3 }, { "eb", 3 },
        { "e", 4 },  { "f", 5 },  { "f#", 6 }, { "gb", 6 }, { "g", 7 },  { "g#", 8 },
        { "ab", 8 }, { "a", 9 },  { "a#", 10 }, { "bb", 10 }, { "b", 11 }
    };

    const auto noteIt = semitoneMap.find (notePart);
    if (noteIt == semitoneMap.end())
        return defaultValue;

    const auto octave = octavePart.getIntValue();
    return juce::jlimit (0, 127, (octave + 1) * 12 + noteIt->second);
}

juce::String sfzValueOrEmpty (const SfzOpcodeMap& opcodes, const char* key)
{
    const auto it = opcodes.find (juce::String (key).toLowerCase());
    return it != opcodes.end() ? it->second : juce::String {};
}

int sfzIntValue (const SfzOpcodeMap& opcodes, const char* key, int defaultValue)
{
    return midiNoteFromSfzValue (sfzValueOrEmpty (opcodes, key), defaultValue);
}

float sfzFloatValue (const SfzOpcodeMap& opcodes, const char* key, float defaultValue)
{
    const auto value = sfzValueOrEmpty (opcodes, key);
    return value.isNotEmpty() ? value.getFloatValue() : defaultValue;
}

float controllerCrossfadeGain (const SfzOpcodeMap& opcodes, int cc1Value)
{
    auto gain = 1.0f;

    const auto xfinLo = sfzValueOrEmpty (opcodes, "xfin_locc1");
    const auto xfinHi = sfzValueOrEmpty (opcodes, "xfin_hicc1");
    if (xfinLo.isNotEmpty() || xfinHi.isNotEmpty())
    {
        const auto lo = xfinLo.isNotEmpty() ? xfinLo.getIntValue() : 0;
        const auto hi = xfinHi.isNotEmpty() ? xfinHi.getIntValue() : 127;
        if (cc1Value <= lo)
            return 0.0f;
        if (cc1Value < hi)
            gain *= juce::jlimit (0.0f, 1.0f, static_cast<float> (cc1Value - lo) / static_cast<float> (juce::jmax (1, hi - lo)));
    }

    const auto xfoutLo = sfzValueOrEmpty (opcodes, "xfout_locc1");
    const auto xfoutHi = sfzValueOrEmpty (opcodes, "xfout_hicc1");
    if (xfoutLo.isNotEmpty() || xfoutHi.isNotEmpty())
    {
        const auto lo = xfoutLo.isNotEmpty() ? xfoutLo.getIntValue() : 0;
        const auto hi = xfoutHi.isNotEmpty() ? xfoutHi.getIntValue() : 127;
        if (cc1Value >= hi)
            return 0.0f;
        if (cc1Value > lo)
            gain *= juce::jlimit (0.0f, 1.0f, 1.0f - (static_cast<float> (cc1Value - lo) / static_cast<float> (juce::jmax (1, hi - lo))));
    }

    const auto loCc1 = sfzValueOrEmpty (opcodes, "locc1");
    if (loCc1.isNotEmpty() && cc1Value < loCc1.getIntValue())
        return 0.0f;
    const auto hiCc1 = sfzValueOrEmpty (opcodes, "hicc1");
    if (hiCc1.isNotEmpty() && cc1Value > hiCc1.getIntValue())
        return 0.0f;

    return gain;
}

float sfzVelocityGainDb (const SfzOpcodeMap& opcodes, int cc1Value)
{
    const auto gainCc1 = sfzValueOrEmpty (opcodes, "gain_cc1");
    return gainCc1.isNotEmpty() ? (gainCc1.getFloatValue() * (static_cast<float> (cc1Value) / 127.0f)) : 0.0f;
}

bool isSupportedExternalSampleFile (const juce::File& file)
{
    const auto extension = file.getFileExtension().toLowerCase();
    return extension == ".wav" || extension == ".aif" || extension == ".aiff" || extension == ".flac" || extension == ".ogg";
}

juce::String cleanedExternalSampleName (const juce::File& file)
{
    auto name = file.getFileNameWithoutExtension();
    if (name.startsWithIgnoreCase ("VEC1 "))
        name = name.fromFirstOccurrenceOf (" ", false, false).trim();
    return name;
}

std::vector<juce::File> findSortedChildDirectories (const juce::File& folder)
{
    auto directories = folder.findChildFiles (juce::File::findDirectories, false);
    std::vector<juce::File> result;
    result.reserve (static_cast<size_t> (directories.size()));

    for (const auto& directory : directories)
    {
        const auto name = directory.getFileName();
        if (name.startsWithChar ('.') || name.startsWithIgnoreCase ("__") || name.containsIgnoreCase ("exs"))
            continue;

        result.push_back (directory);
    }

    std::sort (result.begin(), result.end(),
               [] (const juce::File& lhs, const juce::File& rhs)
               {
                   return lhs.getFileName().compareIgnoreCase (rhs.getFileName()) < 0;
               });
    return result;
}

std::vector<juce::File> findSortedAudioFiles (const juce::File& folder)
{
    auto files = folder.findChildFiles (juce::File::findFiles, false);
    std::vector<juce::File> result;
    result.reserve (static_cast<size_t> (files.size()));

    for (const auto& file : files)
    {
        if (isSupportedExternalSampleFile (file))
            result.push_back (file);
    }

    std::sort (result.begin(), result.end(),
               [] (const juce::File& lhs, const juce::File& rhs)
               {
                   return lhs.getFileName().compareIgnoreCase (rhs.getFileName()) < 0;
               });
    return result;
}

float paramValue (const juce::AudioProcessorValueTreeState& apvts, const char* paramId)
{
    if (const auto* value = apvts.getRawParameterValue (paramId))
        return value->load();

    jassertfalse;
    return 0.0f;
}

float paramValue (const juce::AudioProcessorValueTreeState& apvts, const juce::String& paramId)
{
    return paramValue (apvts, paramId.toRawUTF8());
}

int paramIndex (const juce::AudioProcessorValueTreeState& apvts, const char* paramId)
{
    return juce::roundToInt (paramValue (apvts, paramId));
}

int paramIndex (const juce::AudioProcessorValueTreeState& apvts, const juce::String& paramId)
{
    return paramIndex (apvts, paramId.toRawUTF8());
}

enum class DrumVoiceKind
{
    kick,
    snare,
    rim,
    clap,
    closedHat,
    openHat,
    lowTom,
    midTom,
    highTom,
    crash,
    ride,
    cowbell,
    clave,
    maraca,
    perc
};

float midiToHz (int note)
{
    return 440.0f * std::pow (2.0f, (note - 69) / 12.0f);
}

float midiToHzFloat (float note)
{
    return 440.0f * std::pow (2.0f, (note - 69.0f) / 12.0f);
}

bool nearlyEqual (float a, float b) noexcept
{
    return std::abs (a - b) <= eqCacheTolerance;
}

// Round toward minus infinity for negative phase modulation. Signed
// remainders would put a saw ramp or wavetable outside its legal range.
inline float wrapCycle (float phase) noexcept
{
    if (phase >= 0.0f && phase < 2.0f)
        return phase < 1.0f ? phase : phase - 1.0f;

    return phase - std::floor (phase);
}

inline float stepCorrection (float t, float dt) noexcept
{
    if (t < dt)
    {
        const float y = 1.0f - t / dt;
        return -y * y;
    }
    if (t > 1.0f - dt)
    {
        const float y = 1.0f + (t - 1.0f) / dt;
        return y * y;
    }
    return 0.0f;
}

float softSaturate (float value)
{
    return std::tanh (value);
}

float smoothTowards (float target, float coeff, float& state)
{
    state += coeff * (target - state);
    return state;
}

DrumVoiceKind drumKindForMidi (int midiNote)
{
    // Bundled drum machines use a keyboard-friendly layout starting at C:
    // C kick, C# rim, D snare, D# clap, E closed hat, F open hat,
    // F# low tom, G mid tom, G# high tom, A crash, A# ride, B cowbell,
    // next C clave, C# maraca, D perc.
    if (midiNote >= 36)
    {
        switch (midiNote - 36)
        {
            case 0:  return DrumVoiceKind::kick;
            case 1:  return DrumVoiceKind::rim;
            case 2:  return DrumVoiceKind::snare;
            case 3:  return DrumVoiceKind::clap;
            case 4:  return DrumVoiceKind::closedHat;
            case 5:  return DrumVoiceKind::openHat;
            case 6:  return DrumVoiceKind::lowTom;
            case 7:  return DrumVoiceKind::midTom;
            case 8:  return DrumVoiceKind::highTom;
            case 9:  return DrumVoiceKind::crash;
            case 10: return DrumVoiceKind::ride;
            case 11: return DrumVoiceKind::cowbell;
            case 12: return DrumVoiceKind::clave;
            case 13: return DrumVoiceKind::maraca;
            case 14: return DrumVoiceKind::perc;
            default: break;
        }
    }

    switch (midiNote)
    {
        case 35: return DrumVoiceKind::kick;
        case 51:
        case 53:
        case 59: return DrumVoiceKind::ride;
        case 52:
        case 55:
        case 57: return DrumVoiceKind::crash;
        case 56: return DrumVoiceKind::cowbell;
        case 69:
        case 70:
        case 82: return DrumVoiceKind::maraca;
        case 75:
        case 76: return DrumVoiceKind::clave;
        default: return DrumVoiceKind::perc;
    }
}

bool isHatKind (DrumVoiceKind kind) noexcept
{
    return kind == DrumVoiceKind::closedHat || kind == DrumVoiceKind::openHat;
}

float normalizedLogValue (float value, float minValue, float maxValue) noexcept
{
    const auto safeValue = juce::jlimit (minValue, maxValue, value);
    const auto minLog = std::log (minValue);
    const auto maxLog = std::log (maxValue);
    return juce::jlimit (0.0f, 1.0f, (std::log (safeValue) - minLog) / (maxLog - minLog));
}

float filterCascadeBlendForSlope (int slopeIndex) noexcept
{
    switch (slopeIndex)
    {
        case 1: return 1.0f / 3.0f; // Approximate a 16 dB roll-off between 12 and 24 dB.
        case 2: return 1.0f;
        default: return 0.0f;
    }
}

float drumNoiseWeight (DrumVoiceKind kind) noexcept
{
    switch (kind)
    {
        case DrumVoiceKind::snare:
        case DrumVoiceKind::clap:
        case DrumVoiceKind::closedHat:
        case DrumVoiceKind::openHat:
        case DrumVoiceKind::crash:
        case DrumVoiceKind::ride:
        case DrumVoiceKind::maraca:
            return 0.26f;
        case DrumVoiceKind::rim:
        case DrumVoiceKind::cowbell:
        case DrumVoiceKind::clave:
        case DrumVoiceKind::perc:
            return 0.14f;
        default:
            return 0.08f;
    }
}

float drumTransientWeight (DrumVoiceKind kind) noexcept
{
    switch (kind)
    {
        case DrumVoiceKind::kick:
        case DrumVoiceKind::snare:
        case DrumVoiceKind::rim:
        case DrumVoiceKind::clap:
            return 0.1f;
        case DrumVoiceKind::closedHat:
        case DrumVoiceKind::openHat:
        case DrumVoiceKind::crash:
        case DrumVoiceKind::ride:
            return 0.05f;
        default:
            return 0.035f;
    }
}

constexpr size_t drumVoiceIndex (DrumVoiceKind kind) noexcept
{
    return static_cast<size_t> (kind);
}

constexpr std::array<DrumVoiceKind, 7> drumVoiceTuneKinds {
    DrumVoiceKind::kick,
    DrumVoiceKind::snare,
    DrumVoiceKind::lowTom,
    DrumVoiceKind::midTom,
    DrumVoiceKind::highTom,
    DrumVoiceKind::crash,
    DrumVoiceKind::ride
};

constexpr std::array<const char*, 7> drumVoiceTuneParamIds {
    "DRUMTUNE_KICK",
    "DRUMTUNE_SNARE",
    "DRUMTUNE_LOW_TOM",
    "DRUMTUNE_MID_TOM",
    "DRUMTUNE_HIGH_TOM",
    "DRUMTUNE_CRASH",
    "DRUMTUNE_RIDE"
};

constexpr std::array<const char*, 7> drumVoiceTuneNames {
    "Bass Drum Tune",
    "Snare Tune",
    "Low Tom Tune",
    "Mid Tom Tune",
    "High Tom Tune",
    "Crash Tune",
    "Ride Tune"
};

constexpr std::array<DrumVoiceKind, 6> drumVoiceDecayKinds {
    DrumVoiceKind::kick,
    DrumVoiceKind::lowTom,
    DrumVoiceKind::midTom,
    DrumVoiceKind::highTom,
    DrumVoiceKind::closedHat,
    DrumVoiceKind::openHat
};

constexpr std::array<const char*, 6> drumVoiceDecayParamIds {
    "DRUMDECAY_KICK",
    "DRUMDECAY_LOW_TOM",
    "DRUMDECAY_MID_TOM",
    "DRUMDECAY_HIGH_TOM",
    "DRUMDECAY_CLOSED_HAT",
    "DRUMDECAY_OPEN_HAT"
};

constexpr std::array<const char*, 6> drumVoiceDecayNames {
    "Bass Drum Decay",
    "Low Tom Decay",
    "Mid Tom Decay",
    "High Tom Decay",
    "Closed Hat Decay",
    "Open Hat Decay"
};

constexpr std::array<float, 7> drumMachineVoiceTuneDefaults {
    0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f
};

constexpr std::array<float, 7> drum808VoiceTuneDefaults {
    0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f
};

constexpr std::array<float, 6> drumMachineVoiceDecayDefaults {
    0.52f, 0.5f, 0.5f, 0.48f, 0.32f, 0.58f
};

constexpr std::array<float, 6> drum808VoiceDecayDefaults {
    0.72f, 0.62f, 0.58f, 0.54f, 0.28f, 0.74f
};

bool migrateLegacyDrumFilterChoice (juce::ValueTree state)
{
    if (! state.isValid())
        return false;

    if (state.hasProperty ("id") && state["id"].toString() == "FILTERTYPE")
    {
        const auto currentValue = static_cast<float> (state.getProperty ("value", 0.0f));
        state.setProperty ("value", juce::jlimit (1.0f, 4.0f, currentValue + 1.0f), nullptr);
        return true;
    }

    if (state.hasProperty ("FILTERTYPE"))
    {
        const auto currentValue = static_cast<float> (state.getProperty ("FILTERTYPE", 0.0f));
        state.setProperty ("FILTERTYPE", juce::jlimit (1.0f, 4.0f, currentValue + 1.0f), nullptr);
        return true;
    }

    for (int index = 0; index < state.getNumChildren(); ++index)
    {
        if (migrateLegacyDrumFilterChoice (state.getChild (index)))
            return true;
    }

    return false;
}

juce::File bundledInstrumentResourceRoot (const juce::String& folderName)
{
   #if JUCE_WINDOWS
    HMODULE moduleHandle = nullptr;
    if (GetModuleHandleExW (GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS | GET_MODULE_HANDLE_EX_FLAG_UNCHANGED_REFCOUNT,
                            reinterpret_cast<LPCWSTR> (&bundledInstrumentResourceRoot),
                            &moduleHandle) != 0)
    {
        wchar_t modulePath[MAX_PATH] {};
        if (GetModuleFileNameW (moduleHandle, modulePath, MAX_PATH) > 0)
        {
            auto moduleFile = juce::File (juce::String (modulePath));
            // Some portable packages also include a flat compatibility DLL.
            const auto bundle = moduleFile.getParentDirectory();
            const auto flatRoot = bundle.getChildFile ("Contents/Resources").getChildFile (folderName);
            if (flatRoot.isDirectory())
                return flatRoot;
            auto parent = bundle;
            for (int depth = 0; depth < 4; ++depth)
            {
                if (parent.getFileName().equalsIgnoreCase ("vsti"))
                {
                    const auto shared = parent.getChildFile ("Resources").getChildFile (folderName);
                    if (shared.isDirectory())
                        return shared;
                    break;
                }
                parent = parent.getParentDirectory();
            }
            const auto standaloneScopedRoot = moduleFile.getParentDirectory().getChildFile ("Resources").getChildFile (folderName);
            if (standaloneScopedRoot.isDirectory())
                return standaloneScopedRoot;

            const auto parentScopedRoot = moduleFile.getParentDirectory().getParentDirectory().getChildFile ("Resources").getChildFile (folderName);
            if (parentScopedRoot.isDirectory())
                return parentScopedRoot;

            auto contentsDir = moduleFile.getParentDirectory();
            if (contentsDir.getFileName().equalsIgnoreCase ("x86_64-win"))
                contentsDir = contentsDir.getParentDirectory();

            if (contentsDir.getFileName().equalsIgnoreCase ("Contents"))
            {
                const auto bundledRoot = contentsDir.getChildFile ("Resources").getChildFile (folderName);
                if (bundledRoot.isDirectory())
                    return bundledRoot;

                const auto legacyBundledRoot = contentsDir.getParentDirectory().getChildFile ("Resources").getChildFile (folderName);
                if (legacyBundledRoot.isDirectory())
                    return legacyBundledRoot;
            }
        }
    }
   #elif JUCE_MAC || JUCE_LINUX
    // Locate the loaded plug-in, even when another host opens it from
    // a different directory. Both VST3 layouts put Resources beside the
    // MacOS or <architecture>-linux binary directory inside Contents.
    Dl_info module {};
    if (dladdr (reinterpret_cast<const void*> (&bundledInstrumentResourceRoot), &module) != 0
        && module.dli_fname != nullptr)
    {
        const auto binary = juce::File::getCurrentWorkingDirectory().getChildFile (
            juce::String::fromUTF8 (module.dli_fname));
        const auto contents = binary.getParentDirectory().getParentDirectory();
        if (contents.getFileName() == "Contents")
        {
            const auto root = contents.getChildFile ("Resources").getChildFile (folderName);
            if (root.isDirectory())
                return root;
        }
    }
   #endif

    return {};
}

juce::String regionAttributeValue (const juce::String& line, const juce::String& key)
{
    const auto token = key + "=";
    const auto start = line.indexOfIgnoreCase (0, token);
    if (start < 0)
        return {};

    const auto valueStart = start + token.length();
    auto valueEnd = line.length();
    for (int index = valueStart; index < line.length(); ++index)
    {
        if (! juce::CharacterFunctions::isWhitespace (line[index]))
            continue;

        auto probe = index + 1;
        while (probe < line.length() && juce::CharacterFunctions::isWhitespace (line[probe]))
            ++probe;

        if (probe >= line.length())
        {
            valueEnd = index;
            break;
        }

        const auto nextEquals = line.indexOfChar (probe, '=');
        const auto nextBreak = line.indexOfAnyOf (" \t\r\n", probe);
        if (nextEquals > probe && (nextBreak < 0 || nextEquals < nextBreak))
        {
            valueEnd = index;
            break;
        }
    }

    return line.substring (valueStart, valueEnd).trim();
}

int regionAttributeInt (const juce::String& line, const juce::String& key, int defaultValue)
{
    const auto value = regionAttributeValue (line, key);
    return value.isNotEmpty() ? value.getIntValue() : defaultValue;
}

float regionAttributeFloat (const juce::String& line, const juce::String& key, float defaultValue)
{
    const auto value = regionAttributeValue (line, key);
    return value.isNotEmpty() ? value.getFloatValue() : defaultValue;
}
} // namespace

struct AdvancedVSTiAudioProcessor::PianoSampleLibrary
{
    struct Region
    {
        int lowNote = 21;
        int highNote = 108;
        int lowVelocity = 1;
        int highVelocity = 127;
        int rootMidi = 60;
        int startOffset = 0;
        float gain = 1.0f;
        juce::String layerName;
        std::shared_ptr<const ExternalSampleData> sample;
    };

    juce::String displayName;
    juce::String sourcePath;
    std::vector<Region> regions;
    bool available = false;
};

struct AdvancedVSTiAudioProcessor::AcousticSampleLibrary
{
    struct Region
    {
        int lowNote = 21;
        int highNote = 108;
        int lowVelocity = 1;
        int highVelocity = 127;
        int rootMidi = 60;
        int startOffset = 0;
        int loopStart = 0;
        int loopEnd = 0;
        float gain = 1.0f;
        float tuneSemitones = 0.0f;
        bool loopEnabled = false;
        juce::String layerName;
        std::shared_ptr<const ExternalSampleData> sample;
    };

    juce::String displayName;
    juce::String sourcePath;
    std::vector<Region> regions;
    bool available = false;
};

AdvancedVSTiAudioProcessor::AdvancedVSTiAudioProcessor()
    : AudioProcessor (BusesProperties().withOutput ("Output", juce::AudioChannelSet::stereo(), true)),
      apvts (*this, nullptr, "PARAMETERS", createParameterLayout())
{
    heldNotes.ensureStorageAllocated (128);
    arpScratch.ensureStorageAllocated (128);
    pendingPreviewMidi.ensureSize (1024);
    audioFormatManager.registerBasicFormats();
    initializeExternalPadLibrary();
   #if AIMS_INSTRUMENT_FLAVOR == 7
    sessionVoice = apvts.getRawParameterValue ("SESSIONVOICE");
   #endif
    if constexpr (buildFlavor() == InstrumentFlavor::vec1DrumPad)
    {
        kitSelector = apvts.getRawParameterValue ("VECKIT");
        mixSelector = apvts.getRawParameterValue ("VECCONSOLE");
        roomSelector = apvts.getRawParameterValue ("VECROOM");
        concertSelector = apvts.getRawParameterValue ("VECCONCERT");
        for (size_t i = 0; i < kickControls.size(); ++i)
            kickControls[i] = apvts.getRawParameterValue (mutagen::kick::controls[i].id);
        for (int pad=mutagen::percussion::first; pad<=mutagen::percussion::last; ++pad)
            for (size_t i=0; i<percussionControls[pad].size(); ++i)
                percussionControls[pad][i] = apvts.getRawParameterValue (mutagen::percussion::id (pad,i).c_str());
       #if AIMS_INSTRUMENT_FLAVOR == 10
        static_assert (vecPadCount == mutagen::modes::pads);
        for (int pad=0;pad<vecPadCount;++pad)
            resonatorControls.slots[pad]=apvts.getRawParameterValue (mutagen::modes::assignment(pad).c_str());
        for (int b=0;b<mutagen::modes::banks;++b)
            for (int i=0;i<mutagen::modes::size;++i)
                resonatorControls.values[b][i]=apvts.getRawParameterValue (mutagen::modes::id(b,i).c_str());
       #endif
    }
    for (auto* param : getParameters())
        if (auto* identified = dynamic_cast<juce::AudioProcessorParameterWithID*> (param))
            apvts.addParameterListener (identified->paramID, this);
    applyPresetByIndex (0);
    if constexpr (buildFlavor() == InstrumentFlavor::vec1DrumPad)
        if (! hasMainKit())
            setParameterActual ("VECKIT", (float) lmStudioKit);

}

AdvancedVSTiAudioProcessor::~AdvancedVSTiAudioProcessor()
{
    cancelPendingUpdate();
    for (auto* param : getParameters())
        if (auto* identified = dynamic_cast<juce::AudioProcessorParameterWithID*> (param))
            apvts.removeParameterListener (identified->paramID, this);
}

void AdvancedVSTiAudioProcessor::previewDrumPad (int midiNote, float velocity)
{
    if constexpr (! isDrumFlavor())
        return;

    const juce::SpinLock::ScopedLockType lock (pendingPreviewMidiLock);
    pendingPreviewMidi.addEvent (juce::MidiMessage::noteOn (1,
                                                            juce::jlimit (0, 127, midiNote),
                                                            juce::jlimit (0.0f, 1.0f, velocity)),
                                 0);
}

bool AdvancedVSTiAudioProcessor::toggleArpHold()
{
    const bool enabled = ! arpHoldEnabled.load();
    arpHoldEnabled.store (enabled);
    if (! enabled)
        pendingReleaseHeldNotes.store (true);
    return enabled;
}

bool AdvancedVSTiAudioProcessor::isArpHoldEnabled() const noexcept
{
    return arpHoldEnabled.load();
}

void AdvancedVSTiAudioProcessor::panicAllNotes()
{
    pendingPanicAllNotes.store (true);
}

void AdvancedVSTiAudioProcessor::auditionPresetNote (int midiNote, float velocity, int durationMs)
{
    pendingAuditionVelocity.store (juce::jlimit (1, 127, juce::roundToInt (juce::jlimit (0.0f, 1.0f, velocity) * 127.0f)));
    pendingAuditionDurationMs.store (juce::jmax (80, durationMs));
    pendingAuditionNote.store (juce::jlimit (0, 127, midiNote));
}

bool AdvancedVSTiAudioProcessor::isVec1DrumPadFlavor() const noexcept
{
    return buildFlavor() == InstrumentFlavor::vec1DrumPad;
}

int AdvancedVSTiAudioProcessor::externalPadCount() const noexcept
{
    return isVec1DrumPadFlavor() ? vecPadCount : 0;
}

juce::String AdvancedVSTiAudioProcessor::externalPadLevelParameterId (int padIndex) const
{
    return externalPadLevelParameterIdForIndex (padIndex);
}

juce::String AdvancedVSTiAudioProcessor::externalPadSustainParameterId (int padIndex) const
{
    return externalPadSustainParameterIdForIndex (padIndex);
}

juce::String AdvancedVSTiAudioProcessor::externalPadReleaseParameterId (int padIndex) const
{
    return externalPadReleaseParameterIdForIndex (padIndex);
}

bool AdvancedVSTiAudioProcessor::hasLinnKit() const noexcept
{
    return padCatalogue && padCatalogue->linnReady;
}

bool AdvancedVSTiAudioProcessor::hasMainKit() const noexcept
{
    return padCatalogue && padCatalogue->mainReady;
}

bool AdvancedVSTiAudioProcessor::hasLocalMix() const noexcept
{
    return padCatalogue && padCatalogue->printReady;
}

int AdvancedVSTiAudioProcessor::currentKit() const noexcept
{
    if (kitSelector == nullptr || mixSelector == nullptr) return 0;
    if (concertSelector != nullptr && concertSelector->load (std::memory_order_relaxed) >= .5f)
        return concertKit;
    if (roomSelector != nullptr && roomSelector->load (std::memory_order_relaxed) >= .5f)
        return liveRoomKit;
    const auto kit = juce::roundToInt (kitSelector->load (std::memory_order_relaxed));
    if (mixSelector->load (std::memory_order_relaxed) >= .5f)
    {
        if (kit == ldStudioKit) return consoleKit;
        if (kit == localKit) return localMix;
    }
    return kit;
}

void AdvancedVSTiAudioProcessor::selectKit (int kit)
{
    if (kit < 0 || kit > concertKit || kit == currentKit()) return;
    // Preserve the eleven normalised values of the original host parameter.
    setParameterActual ("VECKIT", (float) (kit >= liveRoomKit ? 7 : kit == consoleKit ? ldStudioKit : kit == localMix ? localKit : kit));
    setParameterActual ("VECCONSOLE", kit == consoleKit || kit == localMix ? 1.f : 0.f);
    setParameterActual ("VECROOM", kit == liveRoomKit ? 1.f : 0.f);
    setParameterActual ("VECCONCERT", kit == concertKit ? 1.f : 0.f);
}

juce::StringArray AdvancedVSTiAudioProcessor::drumKitNames()
{
    // Keep revision 2 hosts' normalised parameter values at even indices.
    return { "Main library", "Midnight / 82", "LM-1 / Studio", "Soundstage / FX",
             "LM-1 / Cassette", "Detroit / 89", "LinnDrum / Room", "Sunset / 84",
             "LinnDrum / Studio", "Pulse / Electronic", "LinnDrum / Local" };
}

const AdvancedVSTiAudioProcessor::PadBank* AdvancedVSTiAudioProcessor::kitAt (int index) const noexcept
{
    if (index == 0 && ! hasMainKit())
        index = lmStudioKit;
    if (padCatalogue == nullptr || index <= 0 || index > concertKit)
        return nullptr;
    if (index == concertKit) return &padCatalogue->factory[11];
    if (index == liveRoomKit) return &padCatalogue->factory[10];
    if (index == consoleKit || index == localMix)
        return index == localMix && hasLocalMix() ? &padCatalogue->printed : &padCatalogue->factory[9];
    if (index == localKit)
    {
        if (hasLinnKit()) return &padCatalogue->linn;
        index = ldStudioKit;
    }
    return &padCatalogue->factory[(size_t) (index - 1)];
}

AdvancedVSTiAudioProcessor::ExternalPadState AdvancedVSTiAudioProcessor::getExternalPadState (int padIndex) const
{
    ExternalPadState state;
    if (! isVec1DrumPadFlavor() || ! juce::isPositiveAndBelow (padIndex, vecPadCount))
        return state;

    state.title = vecPadTitles[static_cast<size_t> (padIndex)];
    state.note = vecPadNotes[static_cast<size_t> (padIndex)];
    state.midiNote = vecPadMidiStart + padIndex;

    state.personalSlot = paramIndex (apvts, personalPadId (padIndex).toRawUTF8());
    if (state.personalSlot > 0)
    {
        state.title = personalPadTitles[(size_t) padIndex];
        const auto& choices = personalPadChoices (padIndex);
        if (state.personalSlot <= (int) choices.size())
        {
            const auto& choice = choices[(size_t) state.personalSlot - 1];
            state.preset = choice.group;
            state.sample = choice.title;
            state.canStepLeft = state.personalSlot > 1;
            state.canStepRight = state.personalSlot < (int) choices.size();
            if (! std::atomic_load (&personalSamples[(size_t) padIndex]))
                state.sample = "Unavailable / using kit";
        }
        else
            state.sample = "Missing slot / using kit";
        return state;
    }

    const auto kit = currentKit();
    if (const auto* machine = kitAt (kit))
    {
        if (kit == consoleKit) state.preset = "Linn Mix";
        else if (kit == liveRoomKit) state.preset = "Live Room";
        else if (kit == concertKit) state.preset = "Concert Percussion";
        else if (kit == localMix) state.preset = hasLocalMix() ? "Linn Mix / Local" : "Linn Mix fallback";
        else state.preset = drumKitNames()[kit];
        if (kit == 0 && ! hasMainKit()) state.preset = "LM-1 fallback";
        if (kit == localKit && ! hasLinnKit())
            state.preset = "Studio fallback";
        const auto& sounds = (*machine)[(size_t) padIndex];
        if (sounds.empty())
        {
            state.sample = "Kit missing";
            return state;
        }
        const int offset = kit >= liveRoomKit ? 1 : 0;
        const int last = (int) sounds.size() - 1 + offset;
        const int selected = juce::jlimit (0, last,
            paramIndex (apvts, linnVariantId (padIndex).toRawUTF8()));
        const auto& sound = *sounds[(size_t) juce::jmax (0, selected - offset)];
        state.title = sound.presetName;
        state.sample = selected < offset ? "Auto / velocity" : sound.displayName;
        state.canStepLeft = selected > 0;
        state.canStepRight = selected < last;
        return state;
    }

    if (! padCatalogue || ! juce::isPositiveAndBelow (padIndex, static_cast<int> (padCatalogue->pads.size())))
    {
        state.sample = "Library missing";
        return state;
    }

    const auto& pad = padCatalogue->pads[static_cast<size_t> (padIndex)];
    if (! pad.displayName.isEmpty())
        state.title = pad.displayName;
    if (! pad.noteName.isEmpty())
        state.note = pad.noteName;
    state.midiNote = pad.midiNote;

    if (pad.samples.empty())
    {
        state.sample = "No samples";
        return state;
    }

    const auto selectedIndex = juce::jlimit (0,
                                             juce::jmax (0, static_cast<int> (pad.samples.size()) - 1),
                                             paramIndex (apvts, externalPadSampleParameterIdForIndex (padIndex).toRawUTF8()));
    const auto& selectedSample = pad.samples[static_cast<size_t> (selectedIndex)];
    state.preset = selectedSample.presetName;
    state.sample = selectedSample.displayName;
    state.canStepLeft = selectedIndex > 0;
    state.canStepRight = selectedIndex + 1 < static_cast<int> (pad.samples.size());
    return state;
}

const std::vector<AdvancedVSTiAudioProcessor::PersonalPadChoice>&
AdvancedVSTiAudioProcessor::personalPadChoices (int padIndex) const
{
    static const std::vector<PersonalPadChoice> none;
    if (! padCatalogue || ! juce::isPositiveAndBelow (padIndex, vecPadCount)) return none;
    return padCatalogue->personal[(size_t) padIndex];
}

void AdvancedVSTiAudioProcessor::selectPersonalPadSample (int padIndex, int slot)
{
    if (! padCatalogue || ! juce::isPositiveAndBelow (padIndex, vecPadCount)
        || slot < 0 || slot > (int) personalPadChoices (padIndex).size()) return;
    setParameterActual (personalPadId (padIndex).toRawUTF8(), (float) slot);
    // Editor actions also preview the sound immediately on the message thread.
    loadPersonalPadSample (padIndex);
}

void AdvancedVSTiAudioProcessor::stepExternalPadSample (int padIndex, int delta)
{
    if (! isVec1DrumPadFlavor() || ! padCatalogue
        || ! juce::isPositiveAndBelow (padIndex, static_cast<int> (padCatalogue->pads.size())) || delta == 0)
        return;

    const auto slot = paramIndex (apvts, personalPadId (padIndex).toRawUTF8());
    if (slot > 0)
    {
        const int last = (int) personalPadChoices (padIndex).size();
        if (last > 0) selectPersonalPadSample (padIndex, juce::jlimit (1, last, slot + delta));
        return;
    }

    const auto kit = currentKit();
    if (const auto* machine = kitAt (kit))
    {
        const auto last = (int) (*machine)[(size_t) padIndex].size() - (kit >= liveRoomKit ? 0 : 1);
        if (last <= 0) return;
        const auto id = linnVariantId (padIndex);
        const int selected = juce::jlimit (0, last, paramIndex (apvts, id.toRawUTF8()));
        setParameterActual (id.toRawUTF8(), (float) juce::jlimit (0, last, selected + delta));
        return;
    }

    const auto& pad = padCatalogue->pads[static_cast<size_t> (padIndex)];
    if (pad.samples.empty())
        return;

    const auto currentIndex = juce::jlimit (0,
                                            juce::jmax (0, static_cast<int> (pad.samples.size()) - 1),
                                            paramIndex (apvts, externalPadSampleParameterIdForIndex (padIndex).toRawUTF8()));
    const auto nextIndex = juce::jlimit (0, static_cast<int> (pad.samples.size()) - 1, currentIndex + delta);
    if (nextIndex == currentIndex)
        return;

    setParameterActual (externalPadSampleParameterIdForIndex (padIndex).toRawUTF8(), static_cast<float> (nextIndex));
}

void AdvancedVSTiAudioProcessor::prepareToPlay (double sampleRate, int samplesPerBlock)
{
    offlineSeeded = false;
    roomStrikes = {};
   #if AIMS_INSTRUMENT_FLAVOR == 7
    sessionTurns = {};
   #endif
    padOutputGain = bypassBlend = -1.0f;
    currentSampleRate = sampleRate;
    if constexpr (! isDrumFlavor())
    {
        matching.prepare (apvts, currentSampleRate);
       #if AIMS_LEAD_TEXTURE
        texture.prepare (apvts, currentSampleRate);
       #endif
        harmonics.prepare (apvts, currentSampleRate);
    }
    (void) virusArpPatterns();
    fadeSamples = juce::jmax (1, juce::roundToInt (sampleRate * 0.004));
    cutoffControl = apvts.getRawParameterValue ("CUTOFF");
    if constexpr (buildFlavor() == InstrumentFlavor::vec1DrumPad)
    {
        for (int i = 0; i < vecPadCount; ++i)
            padControls[(size_t) i] = { apvts.getRawParameterValue (externalPadLevelParameterIdForIndex (i)),
                                        apvts.getRawParameterValue (externalPadSustainParameterIdForIndex (i)),
                                        apvts.getRawParameterValue (externalPadReleaseParameterIdForIndex (i)),
                                        apvts.getRawParameterValue (padTuningId (i)),
                                        apvts.getRawParameterValue (padAttackId (i)),
                                        apvts.getRawParameterValue (linnVariantId (i)),
                                        apvts.getRawParameterValue (padPanId (i)) };
    }
    if constexpr (buildFlavor() == InstrumentFlavor::advanced)
        for (int i = 0; i < 6; ++i)
        {
            auto& row = matrixControls[(size_t) i];
            const auto key = "MATRIX" + juce::String (i + 1);
            row[0] = apvts.getRawParameterValue (key + "SOURCE");
            for (int j = 0; j < 3; ++j)
            {
                row[1 + 2*j] = apvts.getRawParameterValue (key + "AMOUNT" + juce::String (j + 1));
                row[2 + 2*j] = apvts.getRawParameterValue (key + "DEST" + juce::String (j + 1));
            }
        }

    cachedEqSettings.valid = false;
    refreshEqFiltersIfNeeded();
    initializePianoSampleLibrary();

    juce::dsp::ProcessSpec spec { sampleRate, static_cast<juce::uint32> (samplesPerBlock), 1 };
    leftFilter.prepare (spec);
    rightFilter.prepare (spec);
    leftFilterCascade.prepare (spec);
    rightFilterCascade.prepare (spec);
    leftFilter2.prepare (spec);
    rightFilter2.prepare (spec);
    leftFilter2Cascade.prepare (spec);
    rightFilter2Cascade.prepare (spec);
    leftFilter.reset();
    rightFilter.reset();
    leftFilterCascade.reset();
    rightFilterCascade.reset();
    leftFilter2.reset();
    rightFilter2.reset();
    leftFilter2Cascade.reset();
    rightFilter2Cascade.reset();

    chorusLeft.prepare (spec);
    chorusRight.prepare (spec);
    chorusLeft.reset();
    chorusRight.reset();
    flangerLeft.prepare (spec);
    flangerRight.prepare (spec);
    flangerLeft.reset();
    flangerRight.reset();
    phaserLeft.prepare (spec);
    phaserRight.prepare (spec);
    phaserLeft.reset();
    phaserRight.reset();
    lowEqLeft.prepare (spec);
    lowEqRight.prepare (spec);
    lowEqLeft.reset();
    lowEqRight.reset();
    midEqLeft.prepare (spec);
    midEqRight.prepare (spec);
    midEqLeft.reset();
    midEqRight.reset();
    highEqLeft.prepare (spec);
    highEqRight.prepare (spec);
    highEqLeft.reset();
    highEqRight.reset();
    reverb.setSampleRate (sampleRate);
    reverb.reset();
    delayBuffer.setSize (2, juce::jmax (samplesPerBlock * 4, static_cast<int> (sampleRate * 3.0)));
    delayBuffer.clear();
    wetScratchBuffer.setSize (2, juce::jmax (1, samplesPerBlock), false, false, true);
    wetScratchBuffer.clear();
    delayWritePosition = 0;
    fxPhase = fxPhaseRight = 0.0;

    for (auto& voice : voices)
    {
        voice.ampEnv.setSampleRate (sampleRate);
        voice.filterEnv.setSampleRate (sampleRate);
        voice.toneState = 0.0f;
        voice.colourState = 0.0f;
    }

    if (preparedBankRate != sampleRate)
    {
        loadedAcousticSampleBank = -1;
        acousticSampleLibrary.reset();
        prepareSampleBanks();
        preparedBankRate = sampleRate;
    }
    updateRenderParameters();
    baseParams = renderParams;
    refreshExternalPadSamples();
    applyEnvelopeSettings();
    expressionPitch.reset (sampleRate, 0.003);
    expressionVibrato.reset (sampleRate, 0.004);
    resetExpression();
    reset();
}

void AdvancedVSTiAudioProcessor::releaseResources()
{
    wetScratchBuffer.setSize (0, 0);
    cachedEqSettings.valid = false;
}

void AdvancedVSTiAudioProcessor::reset()
{
    offlineSeeded = false;
    tract = {};
    roomStrikes = {};
   #if AIMS_INSTRUMENT_FLAVOR == 7
    sessionTurns = {};
   #endif
    wasPlaying = false;
    resetExpression();
    heldNotes.clearQuick();
    resetArpState();
    lfo1Phase = 0.0f;
    lfo2Phase = 0.0f;
    lfo3Phase = 0.0f;
    arpWasEnabled = false;
    arpHoldEnabled.store (false);
    pendingReleaseHeldNotes.store (false);
    pendingPanicAllNotes.store (false);
    pendingAuditionNote.store (-1);
    activeAuditionNote = -1;
    auditionSamplesRemaining = 0;

    leftFilter.reset();
    rightFilter.reset();
    leftFilterCascade.reset();
    rightFilterCascade.reset();
    leftFilter2.reset();
    rightFilter2.reset();
    leftFilter2Cascade.reset();
    rightFilter2Cascade.reset();
    chorusLeft.reset();
    chorusRight.reset();
    flangerLeft.reset();
    flangerRight.reset();
    phaserLeft.reset();
    phaserRight.reset();
    lowEqLeft.reset();
    lowEqRight.reset();
    midEqLeft.reset();
    midEqRight.reset();
    highEqLeft.reset();
    highEqRight.reset();
    reverb.reset();
    delayBuffer.clear();
    delayWritePosition = 0;
    fxPhase = fxPhaseRight = 0.0;
    currentFilterEnvPeak = 0.0f;

    for (auto& voice : voices)
    {
        voice.active = false;
        voice.midiNote = -1;
        voice.velocity = 0.0f;
        voice.phase = 0.0f;
        voice.osc2Phase = 0.0f;
        voice.subPhase = 0.0f;
        voice.fmPhase = 0.0f;
        voice.syncPhase = 0.0f;
        voice.samplePos = 0.0f;
        voice.noteAge = 0.0f;
        voice.auxPhase = 0.0f;
        voice.toneState = 0.0f;
        voice.colourState = 0.0f;
        voice.externalPadIndex = -1;
        voice.externalSamplePosition = 0.0;
        voice.externalSampleTuneSemitones = 0.0f;
        voice.externalSampleLoopStart = 0;
        voice.externalSampleLoopEnd = 0;
        voice.externalSampleLoopEnabled = false;
        voice.externalSample.reset();
        voice.sawBeatPhase.fill (0.0f);
    voice.unisonPhases.fill (0.0f);
        voice.unisonSamplePositions.fill (0.0f);
        voice.ampEnv.reset();
        voice.filterEnv.reset();
    }
}

juce::StringArray AdvancedVSTiAudioProcessor::sampleBankChoices()
{
   #if AIMS_MODELLED_INSTRUMENT
    return mutagen::acoustic::names();
   #endif
    if constexpr (buildFlavor() == InstrumentFlavor::piano)
        return { "Concert Grand", "Felt Upright", "Pop Piano", "Cinematic Hall" };
    if constexpr (buildFlavor() == InstrumentFlavor::stringEnsemble)
        return { "Chamber Ensemble", "Lush Section", "Pizzicato Stage", "Cinematic Swell" };
    if constexpr (buildFlavor() == InstrumentFlavor::violin)
        return { "Solo Legato", "Expressive Vib", "Studio Section", "Rosin Accent" };
    if constexpr (buildFlavor() == InstrumentFlavor::flute)
        return { "Concert Flute", "Breathy Alto", "Whistle Air", "Warm Low Flute" };
    if constexpr (buildFlavor() == InstrumentFlavor::saxophone)
        return { "Tenor Solo", "Tenor Warm", "Tenor Air", "Jazz Tenor" };
    if constexpr (buildFlavor() == InstrumentFlavor::bassGuitar)
        return { "Finger Bass", "Pick Bass", "Muted Bass", "Round Bass" };
    if constexpr (buildFlavor() == InstrumentFlavor::organ)
        return { "Cathedral Principal", "Soft Stops", "Bright Mixture", "Warm Diapason" };
    return { "Dusty Keys", "Tape Choir", "Velvet Pluck", "Vox Chop", "Sub Stab", "Glass Bell" };
}

juce::StringArray AdvancedVSTiAudioProcessor::presetChoicesForFlavor()
{
    if constexpr (isModelledFlavor())
        return sampleBankChoices();
    if constexpr (buildFlavor() == InstrumentFlavor::drumMachine)
        return { "Classic 909", "Tight Club", "Dusty Machine" };
    if constexpr (buildFlavor() == InstrumentFlavor::drum808)
        return { "Classic 808", "Deep 808", "Sharp Electro" };
    if constexpr (buildFlavor() == InstrumentFlavor::vec1DrumPad)
        return { "VEC1 Default" };
    if constexpr (buildFlavor() == InstrumentFlavor::bassSynth)
        return { "Sub Bass", "Saw Bass", "Square Bass", "Picked Bass" };
    if constexpr (buildFlavor() == InstrumentFlavor::stringSynth)
        return {
            "Ensemble", "Soft Strings", "Synth Brass", "Warm Choir", "Cinema Swell", "Studio Section",
            "Vintage Solina", "Octave Ribbon", "Silk Pad", "Muted Chamber", "Airy Tremolo", "Dark Legato",
            "Glass Arcs", "Dream Cascade", "Wide Overture", "Rosin Lead", "Analog Sweep", "Halo Choir",
            "Frozen Bow", "Pulse Ensemble", "Detuned Wash", "Ribbon Machine", "Golden Swell", "Velvet Brass",
            "Aurora Choir", "Neon Strings", "Mono Cello", "Nordic Bloom", "Cathedral Pad", "Lush Motion"
        };
    if constexpr (buildFlavor() == InstrumentFlavor::leadSynth)
        return { "Saw Lead", "Square Solo", "Soft Lead", "Brass Lead" };
    if constexpr (buildFlavor() == InstrumentFlavor::padSynth)
        return { "Warm Pad", "Analog Pad", "Choir Pad", "Slow Sweep" };
    if constexpr (buildFlavor() == InstrumentFlavor::pluckSynth)
        return { "Poly Pluck", "Bell Pluck", "Muted Pluck", "Glass Pluck" };
    if constexpr (buildFlavor() == InstrumentFlavor::sampler)
        return { "Dusty Keys", "Tape Choir", "Velvet Pluck", "Vox Chop", "Sub Stab", "Glass Bell" };
    if constexpr (buildFlavor() == InstrumentFlavor::acid303)
        return { "Acid Saw", "Acid Square", "Rounded 303", "Reso Line" };
    if constexpr (buildFlavor() == InstrumentFlavor::piano)
        return { "Concert Grand", "Felt Upright", "Pop Piano", "Cinematic Hall" };
    if constexpr (buildFlavor() == InstrumentFlavor::stringEnsemble)
        return { "Chamber Ensemble", "Lush Section", "Pizzicato Stage", "Cinematic Swell" };
    if constexpr (buildFlavor() == InstrumentFlavor::violin)
        return { "Solo Legato", "Expressive Vibrato", "Studio Section", "Rosin Accent" };
    if constexpr (buildFlavor() == InstrumentFlavor::flute)
        return { "Concert Flute", "Breathy Alto", "Whistle Air", "Warm Low Flute" };
    if constexpr (buildFlavor() == InstrumentFlavor::saxophone)
        return { "Tenor Solo", "Tenor Warm", "Tenor Air", "Jazz Tenor" };
    if constexpr (buildFlavor() == InstrumentFlavor::bassGuitar)
        return { "Finger Bass", "Pick Bass", "Muted Bass", "Round Bass" };
    if constexpr (buildFlavor() == InstrumentFlavor::organ)
        return { "Cathedral Principal", "Soft Stops", "Bright Mixture", "Warm Diapason" };

    auto names = builtInAdvancedVirusPresetChoices();
    for (const auto& imported : importedVirusPresets())
        names.add (imported.name);
    // Keep indices of the existing factory and imported programs.
    for (const auto* patch : studioVirus::names)
        names.add (patch);
    return names;
}

juce::String AdvancedVSTiAudioProcessor::externalPadSampleParameterIdForIndex (int padIndex)
{
    return "VECPADSELECT_" + juce::String (padIndex + 1);
}

juce::String AdvancedVSTiAudioProcessor::externalPadLevelParameterIdForIndex (int padIndex)
{
    return "VECPADLEVEL_" + juce::String (padIndex + 1);
}

juce::String AdvancedVSTiAudioProcessor::externalPadSustainParameterIdForIndex (int padIndex)
{
    return "VECPADSUSTAIN_" + juce::String (padIndex + 1);
}

juce::String AdvancedVSTiAudioProcessor::externalPadReleaseParameterIdForIndex (int padIndex)
{
    return "VECPADRELEASE_" + juce::String (padIndex + 1);
}

void AdvancedVSTiAudioProcessor::loadFactoryKits (PadCatalogue& catalog)
{
   #if AIMS_INSTRUMENT_FLAVOR == 10
    // Models and room recordings are embedded. Decode once per shared catalogue
    // during construction. A strike only latches a pointer to its wave.
    // Keep upper harmonics when pitching down and prevent foldback when
    // tuning bright metal percussion above the host's Nyquist frequency.
    const auto pi = juce::MathConstants<double>::pi;
    for (int band = 0; band < 24; ++band)
        for (int phase = 0; phase <= 64; ++phase)
        {
            auto& row = catalog.kernels[(size_t) band][(size_t) phase];
            const double ratio = band == 0 ? 1.0 : .94 - (band - 1) * .037;
            double sum = 0.0;
            for (int i = 0; i < 24; ++i)
            {
                const auto x = pi * (i - 11.0 - phase / 64.0);
                const auto win = .42 + .5 * std::cos (x / 12.) + .08 * std::cos (x / 6.);
                const auto tap = win * (std::abs (x) < 1.e-8 ? ratio : std::sin (x * ratio) / x);
                row.taps[i] = (float) tap;
                sum += tap;
            }
            for (auto& v : row.taps) v /= (float) sum;
        }
    loadKitData (catalog, MutagenMachines::DrumMachines_mtg, MutagenMachines::DrumMachines_mtgSize);
    loadKitData (catalog, MutagenMachines::ConcertDrums_mtg, MutagenMachines::ConcertDrums_mtgSize);
   #else
    juce::ignoreUnused (catalog);
   #endif
}

void AdvancedVSTiAudioProcessor::loadKitData (PadCatalogue& catalog, const char* bank, int bytes)
{
   #if AIMS_INSTRUMENT_FLAVOR == 10
    juce::MemoryInputStream stream (bank, (size_t) bytes, false);
    if (stream.readInt() != 0x3147544d) return;
    const int entries = stream.readShort(), waves = stream.readShort();
    const int rate = stream.readInt();
    if (entries <= 0 || entries > 640 || waves <= 0 || waves > entries || rate != 32000) return;
    struct Slot { int kit, pad, wave; juce::String title, articulation; };
    std::vector<Slot> slots;
    slots.reserve ((size_t) entries);
    for (int i = 0; i < entries; ++i)
    {
        const int kit = stream.readByte() - 1, pad = stream.readByte() - vecPadMidiStart;
        const int wave = stream.readShort();
        if (! juce::isPositiveAndBelow (kit, builtInKits) || ! juce::isPositiveAndBelow (pad, vecPadCount)
            || ! juce::isPositiveAndBelow (wave, waves)) return;
        slots.push_back ({ kit, pad, wave, stream.readString(), stream.readString() });
    }
    struct View { const char* data; int frames; };
    std::vector<View> views;
    views.reserve ((size_t) waves);
    for (int i = 0; i < waves; ++i)
    {
        const auto frames = stream.readInt();
        if (frames < 1 || frames > rate * 6 || stream.getNumBytesRemaining() < 2 * frames) return;
        views.push_back ({ bank + stream.getPosition(), frames });
        stream.skipNextBytes (2 * frames);
    }
    for (const auto& slot : slots)
    {
        auto sound = std::make_shared<ExternalSampleData>();
        sound->sampleRate = rate;
        sound->presetName = slot.title;
        sound->displayName = slot.articulation;
        const auto& wave = views[(size_t) slot.wave];
        sound->audio.setSize (1, wave.frames);
        auto* out = sound->audio.getWritePointer (0);
        for (int i = 0; i < wave.frames; ++i)
            out[i] = (float) (std::int16_t) juce::ByteOrder::littleEndianShort (wave.data + 2 * i) / 32768.0f;
        catalog.factory[(size_t) slot.kit][(size_t) slot.pad].push_back (std::move (sound));
    }
   #else
    juce::ignoreUnused (catalog, bank, bytes);
   #endif
}

void AdvancedVSTiAudioProcessor::readPersonalCatalogue (PadCatalogue& catalogue)
{
    // Private samples are independent of the installer and the published kit banks.
    // The index contains relative content IDs only, never an arbitrary file path.
    const auto configured = juce::SystemStats::getEnvironmentVariable ("MUTAGEN_PAD_LIBRARY", {});
    const auto local = juce::SystemStats::getEnvironmentVariable ("LOCALAPPDATA", {});
    const auto appData = juce::File::isAbsolutePath (local) ? juce::File (local)
        : juce::File::getSpecialLocation (juce::File::userApplicationDataDirectory);
    catalogue.personalRoot = juce::File::isAbsolutePath (configured) ? juce::File (configured)
        : appData.getChildFile ("Mutagen Music Studio/Pad Library");
    const auto index = catalogue.personalRoot.getChildFile ("index.tsv");
    if (index.getSize() <= 0 || index.getSize() > 32 * 1024 * 1024) return;
    // readNextLine reads a byte at a time. Read the bounded index in one
    // operation rather than doing a filesystem call per character on Windows.
    juce::MemoryBlock bytes;
    if (! index.loadFileAsData (bytes)) return;
    juce::MemoryInputStream input (bytes, false);
    while (! input.isExhausted())
    {
        const auto line = input.readNextLine();
        if (line.isEmpty()) continue;
        const auto parts = juce::StringArray::fromTokens (line, "\t", "");
        if (parts.size() != 5 || ! parts[0].containsOnly ("0123456789")
            || ! parts[1].containsOnly ("0123456789") || parts[0].length() != 2 || parts[1].length() > 4
            || parts[2].length() != 64 || ! parts[2].containsOnly ("0123456789abcdef")
            || parts[3].isEmpty() || parts[4].isEmpty() || parts[3].length() > 120 || parts[4].length() > 120)
            continue;
        const int pad = parts[0].getIntValue() - vecPadMidiStart;
        const int slot = parts[1].getIntValue();
        if (! juce::isPositiveAndBelow (pad, vecPadCount) || slot <= 0 || slot >= maxVecPadSampleChoices) continue;
        auto& choices = catalogue.personal[(size_t) pad];
        // Refuse to renumber later slots if a line is missing or malformed.
        if (slot == 1 + (int) choices.size())
            choices.push_back ({ parts[3], parts[4], parts[2] });
    }
}

void AdvancedVSTiAudioProcessor::initializeExternalPadLibrary()
{
    if constexpr (buildFlavor() != InstrumentFlavor::vec1DrumPad)
        return;

    // Called only from processor construction. A new generation is scanned
    // when the last instance closes or the pointer changes to another root.
    const auto libraryRoot = vecPadLibraryRoot();
    static std::mutex scan;
    static std::weak_ptr<PadCatalogue> current;
    const std::lock_guard<std::mutex> guard (scan);
    if (auto existing = current.lock(); existing && existing->root == libraryRoot)
    {
        padCatalogue = std::move (existing);
        return;
    }

    auto catalogue = std::make_shared<PadCatalogue>();
    catalogue->root = libraryRoot;
    auto& externalPads = catalogue->pads;
    externalPads.reserve (vecPadCount);
    loadFactoryKits (*catalogue);
    readPersonalCatalogue (*catalogue);
    const auto topLevelFolders = libraryRoot.isDirectory() ? findSortedChildDirectories (libraryRoot)
                                                           : std::vector<juce::File> {};

    for (int padIndex = 0; padIndex < vecPadCount; ++padIndex)
    {
        ExternalPadDefinition pad;
        pad.folderName = vecPadFolderOrder[static_cast<size_t> (padIndex)];
        pad.displayName = vecPadTitles[static_cast<size_t> (padIndex)];
        pad.noteName = vecPadNotes[static_cast<size_t> (padIndex)];
        pad.midiNote = vecPadMidiStart + padIndex;
        const auto preferredSubfolder = juce::String (vecPadSubfolderNames[static_cast<size_t> (padIndex)]).trim();

        auto folderIt = std::find_if (topLevelFolders.begin(), topLevelFolders.end(),
                                      [&pad] (const juce::File& candidate)
                                      {
                                          return candidate.getFileName().compareIgnoreCase (pad.folderName) == 0;
                                      });

        if (folderIt != topLevelFolders.end())
        {
            auto presetFolders = findSortedChildDirectories (*folderIt);

            if (preferredSubfolder.isNotEmpty())
            {
                auto presetIt = std::find_if (presetFolders.begin(), presetFolders.end(),
                                              [&preferredSubfolder] (const juce::File& candidate)
                                              {
                                                  return candidate.getFileName().compareIgnoreCase (preferredSubfolder) == 0;
                                              });

                if (presetIt != presetFolders.end())
                {
                    for (const auto& sampleFile : findSortedAudioFiles (*presetIt))
                    {
                        pad.samples.push_back ({
                            sampleFile.getFullPathName(),
                            cleanedExternalSampleName (sampleFile),
                            presetIt->getFileName().replace ("VEC1 ", "", true).trim()
                        });
                    }
                }
            }
            else
            {
                for (const auto& presetFolder : presetFolders)
                {
                    for (const auto& sampleFile : findSortedAudioFiles (presetFolder))
                    {
                        pad.samples.push_back ({
                            sampleFile.getFullPathName(),
                            cleanedExternalSampleName (sampleFile),
                            presetFolder.getFileName().replace ("VEC1 ", "", true).trim()
                        });
                    }
                }
            }

            if (pad.samples.empty())
            {
                for (const auto& sampleFile : findSortedAudioFiles (*folderIt))
                {
                    pad.samples.push_back ({
                        sampleFile.getFullPathName(),
                        cleanedExternalSampleName (sampleFile),
                        {}
                    });
                }
            }
        }

        catalogue->mainReady |= ! pad.samples.empty();
        externalPads.push_back (std::move (pad));
    }
    // Optional, module-local kit. Never append these to the original lists:
    // projects rely on their original index and on switching back unchanged.
    const auto kits = bundledInstrumentResourceRoot ("Kits");
    auto readLocalKit = [&] (const juce::String& directory, PadBank& bank)
    {
        const auto machine = kits.getChildFile (directory);
        if (! machine.isDirectory()) return false;
        juce::int64 remainingBytes = 16 * 1024 * 1024;
        for (const auto& folder : findSortedChildDirectories (machine))
        {
            const auto label = folder.getFileName();
            const int slot = label.getIntValue() - vecPadMidiStart;
            if (! juce::isPositiveAndBelow (slot, vecPadCount)) continue;
            auto& sounds = bank[(size_t) slot];
            for (const auto& file : findSortedAudioFiles (folder))
            {
                if (file.getSize() <= 0 || file.getSize() > remainingBytes || sounds.size() >= 32
                    || ! file.hasFileExtension ("wav")) continue;
                remainingBytes -= file.getSize();
                const auto name = file.getFileNameWithoutExtension().fromFirstOccurrenceOf (" ", false, false);
                if (auto audio = loadExternalSampleData (file, name, label.substring (3)))
                    sounds.push_back (std::move (audio));
            }
        }
        return std::all_of (bank.begin(), bank.end(),
                                            [] (const auto& pad) { return ! pad.empty(); });
    };
    if (kits.isDirectory())
    {
        catalogue->linnReady = readLocalKit ("LinnDrum", catalogue->linn);
        catalogue->printReady = readLocalKit ("LinnMix", catalogue->printed);
    }
    current = catalogue;
    padCatalogue = std::move (catalogue);
}

void AdvancedVSTiAudioProcessor::refreshExternalPadSamples()
{
    if constexpr (buildFlavor() != InstrumentFlavor::vec1DrumPad)
        return;

    for (int padIndex = 0; padIndex < vecPadCount; ++padIndex)
    {
        loadExternalPadSample (padIndex);
        loadPersonalPadSample (padIndex);
    }
}

std::shared_ptr<const AdvancedVSTiAudioProcessor::ExternalSampleData> AdvancedVSTiAudioProcessor::loadExternalSampleData (const juce::File& sourceFile,
                                                                                                                             const juce::String& displayName,
                                                                                                                             const juce::String& presetName)
{
    std::unique_ptr<juce::AudioFormatReader> reader (audioFormatManager.createReaderFor (sourceFile));
    if (reader == nullptr || reader->lengthInSamples <= 0)
        return {};

    auto sampleData = std::make_shared<ExternalSampleData>();
    sampleData->sampleRate = reader->sampleRate;
    sampleData->displayName = displayName;
    sampleData->presetName = presetName;
    sampleData->audio.setSize (1, static_cast<int> (reader->lengthInSamples));
    sampleData->audio.clear();

    juce::AudioBuffer<float> sourceBuffer (juce::jmax (1, static_cast<int> (reader->numChannels)),
                                           static_cast<int> (reader->lengthInSamples));
    reader->read (&sourceBuffer, 0, static_cast<int> (reader->lengthInSamples), 0, true, true);

    auto* destination = sampleData->audio.getWritePointer (0);
    for (int sample = 0; sample < sourceBuffer.getNumSamples(); ++sample)
    {
        float mixedSample = 0.0f;
        for (int channel = 0; channel < sourceBuffer.getNumChannels(); ++channel)
            mixedSample += sourceBuffer.getSample (channel, sample);

        destination[sample] = mixedSample / static_cast<float> (juce::jmax (1, sourceBuffer.getNumChannels()));
    }

    return std::shared_ptr<const ExternalSampleData> (sampleData);
}

void AdvancedVSTiAudioProcessor::initializePianoSampleLibrary()
{
    if constexpr (buildFlavor() != InstrumentFlavor::piano)
        return;

    if (pianoSampleLibrary != nullptr)
        return;

    static std::mutex cacheMutex;
    static std::weak_ptr<const PianoSampleLibrary> cachedLibrary;

    const std::lock_guard<std::mutex> lock (cacheMutex);
    if (auto shared = cachedLibrary.lock())
    {
        pianoSampleLibrary = std::move (shared);
        return;
    }

    auto library = std::make_shared<PianoSampleLibrary>();
    library->displayName = "Splendid Grand Piano";

    const auto libraryRoot = pianoLibraryRoot();
    library->sourcePath = libraryRoot.getFullPathName();
    if (! libraryRoot.isDirectory())
    {
        pianoSampleLibrary = library;
        cachedLibrary = library;
        return;
    }

    struct LayerConfig
    {
        const char* regionFile;
        const char* layerName;
        int lowVelocity = 1;
        int highVelocity = 127;
    };

    constexpr std::array<LayerConfig, 4> layers {
        LayerConfig { "PP.txt", "PP", 1, 67 },
        LayerConfig { "MP.txt", "MP", 68, 84 },
        LayerConfig { "MF.txt", "MF", 85, 100 },
        LayerConfig { "FF.txt", "FF", 101, 127 }
    };

    const auto dataDir = libraryRoot.getChildFile ("Data");
    const auto sampleDir = libraryRoot.getChildFile ("Samples");

    for (const auto& layer : layers)
    {
        const auto regionFile = dataDir.getChildFile (layer.regionFile);
        if (! regionFile.existsAsFile())
            continue;

        juce::StringArray lines;
        lines.addLines (regionFile.loadFileAsString());

        for (const auto& rawLine : lines)
        {
            const auto line = rawLine.trim();
            if (! line.startsWithIgnoreCase ("<region>"))
                continue;

            auto sampleName = regionAttributeValue (line, "sample");
            if (sampleName.isEmpty())
                continue;

            sampleName = sampleName.replace ("$EXT", "flac");
            const auto sampleFile = sampleDir.getChildFile (sampleName);
            if (! sampleFile.existsAsFile())
                continue;

            const auto sampleData = loadExternalSampleData (sampleFile, sampleFile.getFileNameWithoutExtension(), layer.layerName);
            if (sampleData == nullptr)
                continue;

            PianoSampleLibrary::Region region;
            region.lowNote = juce::jlimit (0, 127, regionAttributeInt (line, "lokey", 21));
            region.highNote = juce::jlimit (region.lowNote, 127, regionAttributeInt (line, "hikey", region.lowNote));
            region.lowVelocity = layer.lowVelocity;
            region.highVelocity = layer.highVelocity;
            region.rootMidi = juce::jlimit (0, 127, regionAttributeInt (line, "pitch_keycenter", region.lowNote));
            region.startOffset = juce::jmax (0, regionAttributeInt (line, "offset", 0));
            region.gain = juce::Decibels::decibelsToGain (regionAttributeFloat (line, "volume", 0.0f));
            region.layerName = layer.layerName;
            region.sample = sampleData;
            library->regions.push_back (std::move (region));
        }
    }

    library->available = ! library->regions.empty();
    pianoSampleLibrary = library;
    cachedLibrary = library;
}

void AdvancedVSTiAudioProcessor::initializeAcousticSampleLibrary (int bankIndex)
{
    if constexpr (! isAcousticFlavor() || buildFlavor() == InstrumentFlavor::piano)
        return;

    const auto clampedBank = juce::jlimit (0, juce::jmax (0, sampleBankChoices().size() - 1), bankIndex);
    if (loadedAcousticSampleBank == clampedBank)
        return;

    auto relativeSfzPath = [&] () -> juce::String
    {
        if constexpr (buildFlavor() == InstrumentFlavor::stringEnsemble)
        {
            switch (clampedBank)
            {
                case 1: return "Sonatina Symphonic Orchestra/Strings - Performance/1st Violins Sustain.sfz";
                case 2: return "Sonatina Symphonic Orchestra/Strings - Performance/All Strings Pizzicato.sfz";
                case 3: return "Sonatina Symphonic Orchestra/Strings - Performance/All Strings Tremolo.sfz";
                default: return "Sonatina Symphonic Orchestra/Strings - Performance/All Strings Sustain.sfz";
            }
        }
        if constexpr (buildFlavor() == InstrumentFlavor::violin)
        {
            switch (clampedBank)
            {
                case 1: return "Sonatina Symphonic Orchestra/Strings - Performance/Violin Solo 2 Sustain.sfz";
                case 2: return "Sonatina Symphonic Orchestra/Strings - Performance/Violin Solo 1 Sustain (looped).sfz";
                case 3: return "Sonatina Symphonic Orchestra/Strings - Performance/Violin Solo 2 Marcato.sfz";
                default: return "Sonatina Symphonic Orchestra/Strings - Performance/Violin Solo 2 Sustain Non-Vibrato.sfz";
            }
        }
        if constexpr (buildFlavor() == InstrumentFlavor::flute)
        {
            switch (clampedBank)
            {
                case 1: return "Sonatina Symphonic Orchestra/Woodwinds - Performance/Alto Flute Solo Sustain.sfz";
                case 2: return "Sonatina Symphonic Orchestra/Woodwinds - Performance/Flute Solo 1 Sustain (looped).sfz";
                case 3: return "Sonatina Symphonic Orchestra/Woodwinds - Performance/Flute Solo 2 Sustain.sfz";
                default: return "Sonatina Symphonic Orchestra/Woodwinds - Performance/Flute Solo 2 Sustain Non-Vibrato.sfz";
            }
        }
        if constexpr (buildFlavor() == InstrumentFlavor::saxophone)
        {
            return "Saxophone/TenorSaxophone-small-SFZ-20200717/TenorSaxophone-small-20200717.sfz";
        }
        if constexpr (buildFlavor() == InstrumentFlavor::bassGuitar)
        {
            switch (clampedBank)
            {
                case 1: return "BassGuitar/PickedBassYR 20190930.sfz";
                default: return "BassGuitar/FingerBassYR 20190930.sfz";
            }
        }
        if constexpr (buildFlavor() == InstrumentFlavor::organ)
        {
            return "Organ/ChurchOrganEmulation-SFZ-20190924/ChurchOrganEmulation-20190924.sfz";
        }
        return {};
    }();

    const auto root = openInstrumentSamplesRoot();
    const auto sfzFile = root.getChildFile (relativeSfzPath);
    if (! root.isDirectory() || relativeSfzPath.isEmpty() || ! sfzFile.existsAsFile())
    {
        acousticSampleLibrary.reset();
        loadedAcousticSampleBank = clampedBank;
        return;
    }

    static std::mutex cacheMutex;
    static std::map<juce::String, std::weak_ptr<const AcousticSampleLibrary>> cachedLibraries;

    const auto cacheKey = sfzFile.getFullPathName();
    {
        const std::lock_guard<std::mutex> lock (cacheMutex);
        if (auto cached = cachedLibraries[cacheKey].lock())
        {
            acousticSampleLibrary = std::move (cached);
            loadedAcousticSampleBank = clampedBank;
            return;
        }
    }

    auto library = std::make_shared<AcousticSampleLibrary>();
    library->displayName = sampleBankChoices()[clampedBank];
    library->sourcePath = sfzFile.getFullPathName();

    std::map<juce::String, std::shared_ptr<const ExternalSampleData>> sampleCache;

    auto mergeOpcodes = [] (SfzOpcodeMap& destination, const SfzOpcodeMap& source)
    {
        for (const auto& [key, value] : source)
            destination[key] = value;
    };

    auto buildRegion = [&] (const SfzOpcodeMap& controlOps, const SfzOpcodeMap& regionOps)
    {
        const auto samplePath = sfzValueOrEmpty (regionOps, "sample");
        if (samplePath.isEmpty())
            return;

        const auto sampleBaseDir = sfzFile.getParentDirectory();
        const auto sampleFile = resolveSfzPath (sampleBaseDir, samplePath);
        if (! sampleFile.existsAsFile())
            return;

        const auto cc1Value = juce::jlimit (0, 127, sfzIntValue (controlOps, "set_cc1", 96));
        const auto crossfadeGain = controllerCrossfadeGain (regionOps, cc1Value);
        if (crossfadeGain <= 0.0001f)
            return;

        auto sampleCacheIt = sampleCache.find (sampleFile.getFullPathName());
        std::shared_ptr<const ExternalSampleData> sampleData;
        if (sampleCacheIt != sampleCache.end())
        {
            sampleData = sampleCacheIt->second;
        }
        else
        {
            sampleData = loadExternalSampleData (sampleFile, sampleFile.getFileNameWithoutExtension(), library->displayName);
            sampleCache.emplace (sampleFile.getFullPathName(), sampleData);
        }

        if (sampleData == nullptr)
            return;

        AcousticSampleLibrary::Region region;
        const auto keyValue = sfzValueOrEmpty (regionOps, "key");
        if (keyValue.isNotEmpty())
        {
            const auto keyMidi = midiNoteFromSfzValue (keyValue, 60);
            region.lowNote = keyMidi;
            region.highNote = keyMidi;
            region.rootMidi = keyMidi;
        }
        else
        {
            region.lowNote = juce::jlimit (0, 127, sfzIntValue (regionOps, "lokey", 21));
            region.highNote = juce::jlimit (region.lowNote, 127, sfzIntValue (regionOps, "hikey", region.lowNote));
            region.rootMidi = juce::jlimit (0, 127, sfzIntValue (regionOps, "pitch_keycenter", region.lowNote));
        }

        region.lowVelocity = juce::jlimit (1, 127, sfzIntValue (regionOps, "lovel", 1));
        region.highVelocity = juce::jlimit (region.lowVelocity, 127, sfzIntValue (regionOps, "hivel", 127));
        region.startOffset = juce::jmax (0, sfzIntValue (regionOps, "offset", 0));
        region.loopStart = juce::jmax (0, sfzIntValue (regionOps, "loop_start", 0));
        region.loopEnd = juce::jmax (region.loopStart + 1, sfzIntValue (regionOps, "loop_end", sampleData->audio.getNumSamples()));
        region.loopEnabled = sfzValueOrEmpty (regionOps, "loop_mode").containsIgnoreCase ("loop");
        region.tuneSemitones = sfzFloatValue (regionOps, "tune", 0.0f) / 100.0f;

        auto gainDb = 0.0f;
        gainDb += sfzFloatValue (regionOps, "master_volume", 0.0f);
        gainDb += sfzFloatValue (regionOps, "group_volume", 0.0f);
        gainDb += sfzFloatValue (regionOps, "volume", 0.0f);
        gainDb += sfzVelocityGainDb (regionOps, cc1Value);
        region.gain = juce::Decibels::decibelsToGain (gainDb) * crossfadeGain;
        region.layerName = library->displayName;
        region.sample = sampleData;
        library->regions.push_back (std::move (region));
    };

    std::function<void(const juce::File&, const SfzOpcodeMap&, const SfzOpcodeMap&, const SfzOpcodeMap&, const SfzOpcodeMap&)> parseSfzFile;
    parseSfzFile = [&] (const juce::File& file,
                        const SfzOpcodeMap& inheritedControl,
                        const SfzOpcodeMap& inheritedMaster,
                        const SfzOpcodeMap& inheritedGlobal,
                        const SfzOpcodeMap& inheritedGroup)
    {
        juce::StringArray lines;
        lines.addLines (file.loadFileAsString());

        auto controlOps = inheritedControl;
        auto masterOps = inheritedMaster;
        auto globalOps = inheritedGlobal;
        auto groupOps = inheritedGroup;
        SfzOpcodeMap regionOps;
        bool regionActive = false;

        enum class Scope
        {
            control,
            master,
            global,
            group,
            region
        };

        auto currentScope = Scope::group;

        auto flushRegion = [&]
        {
            if (regionActive)
                buildRegion (controlOps, regionOps);
            regionOps.clear();
            regionActive = false;
        };

        for (const auto& rawLine : lines)
        {
            auto workingLine = rawLine.trim();
            if (workingLine.isEmpty() || workingLine.startsWith ("//"))
                continue;

            if (workingLine.startsWith ("#include"))
            {
                const auto includePath = workingLine.fromFirstOccurrenceOf ("\"", false, false)
                                                    .upToLastOccurrenceOf ("\"", false, false);
                if (includePath.isNotEmpty())
                {
                    const auto includeFile = resolveSfzPath (file.getParentDirectory(), includePath);
                    if (includeFile.existsAsFile())
                        parseSfzFile (includeFile, controlOps, masterOps, globalOps, groupOps);
                }
                continue;
            }

            if (workingLine.startsWith ("#define"))
                continue;

            while (workingLine.containsChar ('<'))
            {
                const auto tagStart = workingLine.indexOfChar ('<');
                const auto tagEnd = workingLine.indexOfChar (tagStart, '>');
                if (tagStart < 0 || tagEnd <= tagStart)
                    break;

                const auto tag = workingLine.substring (tagStart + 1, tagEnd).trim().toLowerCase();
                if (tag == "control")
                {
                    flushRegion();
                    controlOps.clear();
                    currentScope = Scope::control;
                }
                else if (tag == "master")
                {
                    flushRegion();
                    masterOps.clear();
                    currentScope = Scope::master;
                }
                else if (tag == "global")
                {
                    flushRegion();
                    globalOps.clear();
                    currentScope = Scope::global;
                }
                else if (tag == "group")
                {
                    flushRegion();
                    groupOps.clear();
                    currentScope = Scope::group;
                }
                else if (tag == "region")
                {
                    flushRegion();
                    mergeOpcodes (regionOps, masterOps);
                    mergeOpcodes (regionOps, globalOps);
                    mergeOpcodes (regionOps, groupOps);
                    regionActive = true;
                    currentScope = Scope::region;
                }

                workingLine = (workingLine.substring (0, tagStart) + " " + workingLine.substring (tagEnd + 1)).trim();
            }

            const auto opcodes = parseSfzOpcodes (workingLine);
            if (opcodes.empty())
                continue;

            auto applyOpcodes = [&] (SfzOpcodeMap& target)
            {
                for (const auto& [key, value] : opcodes)
                    target[key] = value;
            };

            switch (currentScope)
            {
                case Scope::control: applyOpcodes (controlOps); break;
                case Scope::master: applyOpcodes (masterOps); break;
                case Scope::global: applyOpcodes (globalOps); break;
                case Scope::group: applyOpcodes (groupOps); break;
                case Scope::region: applyOpcodes (regionOps); break;
            }
        }

        flushRegion();
    };

    parseSfzFile (sfzFile, {}, {}, {}, {});
    library->available = ! library->regions.empty();
    acousticSampleLibrary = library->available ? library : std::shared_ptr<const AcousticSampleLibrary> {};
    loadedAcousticSampleBank = library->available ? clampedBank : -1;

    const std::lock_guard<std::mutex> lock (cacheMutex);
    cachedLibraries[cacheKey] = library;
}

void AdvancedVSTiAudioProcessor::assignAcousticSampleToVoice (VoiceState& voice, int midiNote, float velocity)
{
    if constexpr (! isAcousticFlavor() || buildFlavor() == InstrumentFlavor::piano)
        return;

    voice.externalSample = {};
    voice.externalSamplePosition = 0.0;
    voice.externalSampleRootMidi = midiNote;
    voice.externalSampleGain = 1.0f;
    voice.externalSampleTuneSemitones = 0.0f;
    voice.externalSampleLoopStart = 0;
    voice.externalSampleLoopEnd = 0;
    voice.externalSampleLoopEnabled = false;

    const auto& library = acousticBanks[static_cast<size_t> (juce::jlimit (0, 3, renderParams.sampleBank))];
    if (library == nullptr || ! library->available)
        return;

    const auto velocityMidi = juce::jlimit (1, 127, juce::roundToInt (juce::jlimit (0.0f, 1.0f, velocity) * 127.0f));
    const AcousticSampleLibrary::Region* bestRegion = nullptr;
    auto bestScore = (std::numeric_limits<int>::max)();

    for (const auto& region : library->regions)
    {
        if (region.sample == nullptr || midiNote < region.lowNote || midiNote > region.highNote)
            continue;

        auto score = std::abs (region.rootMidi - midiNote);
        if (velocityMidi >= region.lowVelocity && velocityMidi <= region.highVelocity)
            score -= 512;
        else if (velocityMidi < region.lowVelocity)
            score += (region.lowVelocity - velocityMidi) * 8;
        else
            score += (velocityMidi - region.highVelocity) * 8;

        if (score < bestScore)
        {
            bestScore = score;
            bestRegion = &region;
        }
    }

    if (bestRegion == nullptr || bestRegion->sample == nullptr)
        return;

    voice.externalSample = bestRegion->sample;
    voice.externalSampleRootMidi = bestRegion->rootMidi;
    voice.externalSampleGain = bestRegion->gain;
    voice.externalSampleTuneSemitones = bestRegion->tuneSemitones;
    voice.externalSampleLoopStart = juce::jlimit (0, juce::jmax (0, bestRegion->sample->audio.getNumSamples() - 1), bestRegion->loopStart);
    voice.externalSampleLoopEnd = juce::jlimit (voice.externalSampleLoopStart + 1,
                                                juce::jmax (1, bestRegion->sample->audio.getNumSamples()),
                                                bestRegion->loopEnd);
    voice.externalSampleLoopEnabled = bestRegion->loopEnabled && voice.externalSampleLoopEnd > voice.externalSampleLoopStart;
    const auto startOffset = juce::jlimit (0,
                                           juce::jmax (0, bestRegion->sample->audio.getNumSamples() - 1),
                                           bestRegion->startOffset);
    voice.externalSamplePosition = static_cast<double> (startOffset);
}

void AdvancedVSTiAudioProcessor::loadExternalPadSample (int padIndex)
{
    if constexpr (buildFlavor() != InstrumentFlavor::vec1DrumPad)
        return;

    if (! padCatalogue || ! juce::isPositiveAndBelow (padIndex, static_cast<int> (padCatalogue->pads.size())))
        return;

    const auto& pad = padCatalogue->pads[static_cast<size_t> (padIndex)];
    if (pad.samples.empty())
    {
        std::atomic_store (&externalPadSamples[static_cast<size_t> (padIndex)], std::shared_ptr<const ExternalSampleData> {});
        loadedExternalPadIndices[static_cast<size_t> (padIndex)] = -1;
        return;
    }

    const auto desiredIndex = juce::jlimit (0,
                                            juce::jmax (0, static_cast<int> (pad.samples.size()) - 1),
                                            paramIndex (apvts, externalPadSampleParameterIdForIndex (padIndex).toRawUTF8()));
    if (loadedExternalPadIndices[static_cast<size_t> (padIndex)] == desiredIndex
        && std::atomic_load (&externalPadSamples[static_cast<size_t> (padIndex)]) != nullptr)
        return;

    // Called by setup and message-thread sample changes, never processBlock.
    // Track gains, envelopes and selection indices stay per processor.
    auto sampleData = cachedPadSound (pad.samples[static_cast<size_t> (desiredIndex)]);
    loadedExternalPadIndices[static_cast<size_t> (padIndex)] = sampleData ? desiredIndex : -1;
    std::atomic_store (&externalPadSamples[static_cast<size_t> (padIndex)], std::move (sampleData));
}

void AdvancedVSTiAudioProcessor::loadPersonalPadSample (int padIndex)
{
    if (! padCatalogue || ! juce::isPositiveAndBelow (padIndex, vecPadCount)) return;
    const std::lock_guard<std::mutex> guard (personalLoad);
    const size_t i = (size_t) padIndex;
    const int slot = paramIndex (apvts, personalPadId (padIndex).toRawUTF8());
    if (slot == loadedPersonalSlots[i]) return;
    const auto& choices = personalPadChoices (padIndex);
    std::shared_ptr<const ExternalSampleData> audio;
    if (slot > 0 && slot <= (int) choices.size())
    {
        const auto& choice = choices[(size_t) slot - 1];
        const auto file = padCatalogue->personalRoot.getChildFile ("Audio").getChildFile (choice.digest + ".wav");
        if (file.getSize() <= 12 * 1024 * 1024)
            audio = cachedPadSound ({ file.getFullPathName(), choice.title, choice.group });
    }
    loadedPersonalSlots[i] = audio ? slot : 0;
    std::atomic_store (&personalSamples[i], std::move (audio));
}

std::shared_ptr<const AdvancedVSTiAudioProcessor::ExternalSampleData>
AdvancedVSTiAudioProcessor::cachedPadSound (const ExternalSampleEntry& selected)
{
    const auto sourceFile = juce::File::createFileWithoutCheckingPath (selected.filePath);
    const auto modified = sourceFile.getLastModificationTime();
    const auto bytes = sourceFile.getSize();
    std::shared_ptr<const ExternalSampleData> sampleData;
    {
        const std::lock_guard<std::mutex> guard (padCatalogue->lookup);
        auto& entry = padCatalogue->sounds[selected.filePath];
        if (entry.modified == modified && entry.bytes == bytes && bytes > 0)
            sampleData = entry.audio.lock();
    }
    if (! sampleData && bytes > 0)
    {
        sampleData = loadExternalSampleData (sourceFile, selected.displayName, selected.presetName);
        if (sampleData)
        {
            const std::lock_guard<std::mutex> guard (padCatalogue->lookup);
            padCatalogue->sounds[selected.filePath] = { modified, bytes, sampleData };
        }
    }
    return sampleData;
}

int AdvancedVSTiAudioProcessor::externalPadIndexForMidi (int midiNote) const noexcept
{
    if (! isVec1DrumPadFlavor())
        return -1;

    const auto index = midiNote - vecPadMidiStart;
    return juce::isPositiveAndBelow (index, vecPadCount) ? index : -1;
}

void AdvancedVSTiAudioProcessor::assignPianoSampleToVoice (VoiceState& voice, int midiNote, float velocity)
{
    if constexpr (buildFlavor() != InstrumentFlavor::piano)
        return;

    voice.externalSample = {};
    voice.externalSamplePosition = 0.0;
    voice.externalSampleRootMidi = midiNote;
    voice.externalSampleGain = 1.0f;
    voice.externalSampleTuneSemitones = 0.0f;
    voice.externalSampleLoopStart = 0;
    voice.externalSampleLoopEnd = 0;
    voice.externalSampleLoopEnabled = false;

    const auto library = pianoSampleLibrary;
    if (library == nullptr || ! library->available)
        return;

    const auto velocityMidi = juce::jlimit (1, 127, juce::roundToInt (juce::jlimit (0.0f, 1.0f, velocity) * 127.0f));
    const PianoSampleLibrary::Region* bestRegion = nullptr;
    auto bestScore = (std::numeric_limits<int>::max)();

    for (const auto& region : library->regions)
    {
        if (region.sample == nullptr || midiNote < region.lowNote || midiNote > region.highNote)
            continue;

        auto score = std::abs (region.rootMidi - midiNote);
        if (velocityMidi >= region.lowVelocity && velocityMidi <= region.highVelocity)
            score -= 512;
        else if (velocityMidi < region.lowVelocity)
            score += (region.lowVelocity - velocityMidi) * 8;
        else
            score += (velocityMidi - region.highVelocity) * 8;

        if (score < bestScore)
        {
            bestScore = score;
            bestRegion = &region;
        }
    }

    if (bestRegion == nullptr || bestRegion->sample == nullptr)
        return;

    voice.externalSample = bestRegion->sample;
    voice.externalSampleRootMidi = bestRegion->rootMidi;
    voice.externalSampleGain = bestRegion->gain;
    const auto startOffset = juce::jlimit (0,
                                           juce::jmax (0, bestRegion->sample->audio.getNumSamples() - 1),
                                           bestRegion->startOffset);
    voice.externalSamplePosition = static_cast<double> (startOffset);
}

juce::StringArray AdvancedVSTiAudioProcessor::presetNames() const
{
    return programNames;
}

int AdvancedVSTiAudioProcessor::getNumPrograms()
{
    return juce::jmax (1, programNames.size());
}

int AdvancedVSTiAudioProcessor::getCurrentProgram()
{
    return juce::jlimit (0, juce::jmax (0, getNumPrograms() - 1), currentProgramIndex.load());
}

void AdvancedVSTiAudioProcessor::setCurrentProgram (int index)
{
    auto* parameter = apvts.getParameter ("PRESET");
    if (parameter == nullptr)
        return;

    const auto clamped = juce::jlimit (0, juce::jmax (0, getNumPrograms() - 1), index);
    currentProgramIndex = clamped;
    parameter->setValueNotifyingHost (parameter->convertTo0to1 (static_cast<float> (clamped)));
}

const juce::String AdvancedVSTiAudioProcessor::getProgramName (int index)
{
    const auto& names = programNames;
    if (juce::isPositiveAndBelow (index, names.size()))
        return names[index];
    return {};
}

AdvancedVSTiAudioProcessor::VirusPresetMetadata AdvancedVSTiAudioProcessor::getVirusPresetMetadata (int presetIndex) const
{
    VirusPresetMetadata info;

    if constexpr (buildFlavor() != InstrumentFlavor::advanced)
        return info;

    const auto builtInCount = builtInAdvancedVirusPresetChoices().size();
    const auto importedIndex = presetIndex - builtInCount;
    const auto& imported = importedVirusPresets();

    if (juce::isPositiveAndBelow (importedIndex, static_cast<int> (imported.size())))
        return importedVirusPresetMetadata (imported[static_cast<size_t> (importedIndex)]);

    return info;
}

void AdvancedVSTiAudioProcessor::prepareSampleBanks()
{
    if constexpr (isDrumFlavor() || isModelledFlavor())
        return;
    const auto count = sampleBankChoices().size();
    for (int bank = 0; bank < count; ++bank)
    {
        if constexpr (isAcousticFlavor() && buildFlavor() != InstrumentFlavor::piano)
        {
            initializeAcousticSampleLibrary (bank);
            acousticBanks[static_cast<size_t> (bank)] = acousticSampleLibrary;
        }
        // Keep the generated fallback even for SFZs with incomplete key ranges.
        buildGeneratedSampleBank (bank);
    }
}

void AdvancedVSTiAudioProcessor::buildGeneratedSampleBank (int bankIndex)
{
    // A bank is part of the preset. It can be built before the host declares
    // offline mode, so keep its texture independent of the performance RNG.
    juce::Random bankNoise (0x47534200LL + 256LL * AIMS_INSTRUMENT_FLAVOR + bankIndex);
    auto& loadedSample = generatedBanks[static_cast<size_t> (bankIndex)];
    const auto sampleRateF = static_cast<float> (currentSampleRate);
    if (sampleRateF <= 1000.0f)
    {
        loadedSample.setSize (1, 1);
        loadedSample.clear();
        return;
    }

    auto prepareBuffer = [&] (float seconds)
    {
        const auto samples = juce::jmax (256, juce::roundToInt (seconds * sampleRateF));
        loadedSample.setSize (1, samples);
        loadedSample.clear();
        return samples;
    };

    auto normalizeBuffer = [&]
    {
        auto* normalizeDst = loadedSample.getWritePointer (0);
        const auto totalSamples = loadedSample.getNumSamples();
        float peak = 0.0f;
        for (int i = 0; i < totalSamples; ++i)
            peak = juce::jmax (peak, std::abs (normalizeDst[i]));

        if (peak > 0.0001f)
            juce::FloatVectorOperations::multiply (normalizeDst, 0.92f / peak, totalSamples);
    };

    auto renderAcousticBank = [&] (float lengthSec, const auto& sampleFn)
    {
        const auto numSamples = prepareBuffer (lengthSec);
        auto* dst = loadedSample.getWritePointer (0);
        float phaseA = 0.0f;
        float phaseB = 0.0f;
        float phaseC = 0.0f;
        float phaseD = 0.0f;
        float phaseE = 0.0f;
        float phaseF = 0.0f;
        float stateA = 0.0f;
        float stateB = 0.0f;

        for (int i = 0; i < numSamples; ++i)
        {
            const auto t = static_cast<float> (i) / sampleRateF;
            const auto noise = bankNoise.nextFloat() * 2.0f - 1.0f;
            dst[i] = sampleFn (t, noise, phaseA, phaseB, phaseC, phaseD, phaseE, phaseF, stateA, stateB);
        }

        normalizeBuffer();
    };

    if constexpr (buildFlavor() == InstrumentFlavor::piano)
    {
        float brightness = 1.0f;
        float decay = 1.35f;
        float hammer = 0.95f;
        float resonance = 0.22f;
        float body = 0.18f;
        float hall = 0.08f;
        float acousticLengthSec = 4.8f;

        switch (bankIndex)
        {
            case 1:
                brightness = 0.62f;
                decay = 1.22f;
                hammer = 0.58f;
                resonance = 0.2f;
                body = 0.22f;
                hall = 0.04f;
                acousticLengthSec = 3.9f;
                break;
            case 2:
                brightness = 1.16f;
                decay = 1.7f;
                hammer = 1.12f;
                resonance = 0.16f;
                body = 0.14f;
                hall = 0.06f;
                acousticLengthSec = 4.2f;
                break;
            case 3:
                brightness = 0.84f;
                decay = 0.86f;
                hammer = 0.76f;
                resonance = 0.34f;
                body = 0.24f;
                hall = 0.2f;
                acousticLengthSec = 6.2f;
                break;
            default:
                break;
        }

        const auto numSamples = prepareBuffer (acousticLengthSec);
        auto* dst = loadedSample.getWritePointer (0);
        float phaseA = 0.0f;
        float phaseB = 0.0f;
        float phaseC = 0.0f;
        float phaseD = 0.0f;
        float phaseE = 0.0f;
        float phaseF = 0.0f;
        float stateA = 0.0f;
        float stateB = 0.0f;

        for (int i = 0; i < numSamples; ++i)
        {
            const auto t = static_cast<float> (i) / sampleRateF;
            const auto noise = bankNoise.nextFloat() * 2.0f - 1.0f;
            phaseA = std::fmod (phaseA + (261.6256f / sampleRateF), 1.0f);
            phaseB = std::fmod (phaseB + ((261.6256f * 2.004f) / sampleRateF), 1.0f);
            phaseC = std::fmod (phaseC + ((261.6256f * 3.011f) / sampleRateF), 1.0f);
            phaseD = std::fmod (phaseD + ((261.6256f * 6.04f) / sampleRateF), 1.0f);
            phaseE = std::fmod (phaseE + ((261.6256f * 0.5f) / sampleRateF), 1.0f);
            phaseF = std::fmod (phaseF + ((261.6256f * 8.3f) / sampleRateF), 1.0f);

            const auto attack = juce::jlimit (0.0f, 1.0f, t / 0.0025f);
            const auto env = std::exp (-t * decay);
            const auto hammerEnv = hammer * std::exp (-t * (48.0f + brightness * 18.0f));
            const auto sympathetic = std::sin (twoPi * std::fmod (phaseE * 1.5f, 1.0f)) * resonance * std::exp (-t * 0.9f);
            const auto bodyTone = (std::sin (twoPi * phaseE) * body)
                                  + (std::sin (twoPi * phaseF) * 0.05f * brightness * std::exp (-t * 2.0f));
            stateB += (noise - stateB) * (0.06f + hall * 0.04f);

            float sample = (std::sin (twoPi * phaseA) * 0.72f)
                           + (std::sin (twoPi * phaseB) * 0.22f * brightness)
                           + (std::sin (twoPi * phaseC) * 0.11f * brightness)
                           + (std::sin (twoPi * phaseD) * 0.06f * brightness * std::exp (-t * 1.8f));
            sample = (sample * env) + bodyTone + (sympathetic * 0.12f);
            sample += noise * (0.018f * env + 0.13f * hammerEnv);
            sample += stateB * resonance * 0.035f;
            dst[i] = smoothTowards (sample, 0.05f + hall * 0.02f, stateA) * attack;
        }

        normalizeBuffer();
        return;
    }

    if constexpr (buildFlavor() == InstrumentFlavor::stringEnsemble)
    {
        float brightness = 0.88f;
        float bowNoise = 0.11f;
        float vibrato = 0.0032f;
        float section = 0.14f;
        float pizzicato = 0.0f;
        float swell = 0.0f;
        float acousticLengthSec = 5.2f;

        switch (bankIndex)
        {
            case 1:
                brightness = 0.82f;
                bowNoise = 0.14f;
                vibrato = 0.0038f;
                section = 0.24f;
                acousticLengthSec = 5.8f;
                break;
            case 2:
                brightness = 1.02f;
                bowNoise = 0.05f;
                vibrato = 0.0018f;
                section = 0.06f;
                pizzicato = 1.0f;
                acousticLengthSec = 2.7f;
                break;
            case 3:
                brightness = 0.9f;
                bowNoise = 0.09f;
                vibrato = 0.0024f;
                section = 0.2f;
                swell = 1.0f;
                acousticLengthSec = 6.4f;
                break;
            default:
                break;
        }

        renderAcousticBank (acousticLengthSec, [&] (float t, float noise, float& phaseA, float& phaseB, float& phaseC, float& phaseD,
                                                    float& phaseE, float& phaseF, float& stateA, float& stateB)
        {
            phaseE = std::fmod (phaseE + ((4.6f + swell * 0.8f) / sampleRateF), 1.0f);
            phaseF = std::fmod (phaseF + (0.42f / sampleRateF), 1.0f);
            const auto attackTime = pizzicato > 0.5f ? 0.008f : (0.12f + swell * 0.18f);
            const auto attack = juce::jlimit (0.0f, 1.0f, t / attackTime);
            const auto contour = swell > 0.5f ? juce::jlimit (0.0f, 1.0f, t / 0.55f) : attack;
            const auto release = std::exp (-juce::jmax (0.0f, t - (acousticLengthSec - (pizzicato > 0.5f ? 0.22f : 0.9f)))
                                           * (pizzicato > 0.5f ? 5.6f : 2.4f));
            const auto vib = std::sin (twoPi * phaseE) * vibrato * (0.25f + 0.75f * contour);
            phaseA = std::fmod (phaseA + ((generatedRootHz() * (1.0f + vib)) / sampleRateF), 1.0f);
            phaseB = std::fmod (phaseB + ((generatedRootHz() * 2.01f * (1.0f + vib * 0.55f)) / sampleRateF), 1.0f);
            phaseC = std::fmod (phaseC + ((generatedRootHz() * 3.02f * (1.0f + vib * 0.35f)) / sampleRateF), 1.0f);
            phaseD = std::fmod (phaseD + ((generatedRootHz() * 4.05f) / sampleRateF), 1.0f);
            stateA += (noise - stateA) * (0.05f + bowNoise * 0.04f);

            const auto width = std::sin (twoPi * phaseF) * section;
            float sample = (std::sin (twoPi * std::fmod (phaseA + width * 0.01f, 1.0f)) * 0.52f)
                           + (std::sin (twoPi * std::fmod (phaseB - width * 0.007f, 1.0f)) * 0.24f * brightness)
                           + (std::sin (twoPi * std::fmod (phaseC + width * 0.004f, 1.0f)) * 0.13f * brightness)
                           + (std::sin (twoPi * phaseD) * 0.08f * brightness * std::exp (-t * 1.4f));
            sample += stateA * bowNoise;
            sample += noise * (pizzicato > 0.5f ? 0.18f : 0.07f) * std::exp (-t * (pizzicato > 0.5f ? 52.0f : 24.0f));
            sample = smoothTowards (sample, pizzicato > 0.5f ? 0.075f : 0.028f, stateB);
            return softSaturate (sample * (1.02f + section * 0.08f)) * contour * release;
        });
        return;
    }

    if constexpr (buildFlavor() == InstrumentFlavor::violin)
    {
        float brightness = 0.9f;
        float bowNoise = 0.13f;
        float vibrato = 0.0035f;
        float section = 0.0f;
        float bite = 0.18f;
        float acousticLengthSec = 4.6f;

        switch (bankIndex)
        {
            case 1:
                brightness = 0.98f;
                bowNoise = 0.14f;
                vibrato = 0.0055f;
                bite = 0.14f;
                break;
            case 2:
                brightness = 0.86f;
                bowNoise = 0.1f;
                vibrato = 0.0025f;
                section = 0.12f;
                bite = 0.12f;
                break;
            case 3:
                brightness = 1.04f;
                bowNoise = 0.17f;
                vibrato = 0.0042f;
                section = 0.03f;
                bite = 0.24f;
                acousticLengthSec = 3.8f;
                break;
            default:
                break;
        }

        renderAcousticBank (acousticLengthSec, [&] (float t, float noise, float& phaseA, float& phaseB, float& phaseC, float& phaseD,
                                                    float& phaseE, float& phaseF, float& stateA, float& stateB)
        {
            phaseE = std::fmod (phaseE + (5.8f / sampleRateF), 1.0f);
            const auto swell = juce::jlimit (0.0f, 1.0f, t / (0.08f + section * 0.1f));
            const auto release = std::exp (-juce::jmax (0.0f, t - (acousticLengthSec - 0.7f)) * 2.8f);
            const auto vib = std::sin (twoPi * phaseE) * vibrato * (0.3f + 0.7f * swell);
            phaseA = std::fmod (phaseA + ((generatedRootHz() * (1.0f + vib)) / sampleRateF), 1.0f);
            phaseB = std::fmod (phaseB + ((generatedRootHz() * 2.01f * (1.0f + vib * 0.6f)) / sampleRateF), 1.0f);
            phaseC = std::fmod (phaseC + ((generatedRootHz() * 3.04f * (1.0f + vib * 0.45f)) / sampleRateF), 1.0f);
            phaseD = std::fmod (phaseD + ((generatedRootHz() * 4.08f * (1.0f + vib * 0.25f)) / sampleRateF), 1.0f);
            phaseF = std::fmod (phaseF + ((generatedRootHz() * 0.5f) / sampleRateF), 1.0f);
            stateB += (noise - stateB) * 0.065f;

            float sample = (std::sin (twoPi * phaseA) * 0.54f)
                           + (std::sin (twoPi * phaseB) * 0.24f * brightness)
                           + (std::sin (twoPi * phaseC) * 0.14f * brightness)
                           + (std::sin (twoPi * phaseD) * 0.08f * (0.75f + brightness * 0.3f));
            sample += std::sin (twoPi * phaseF) * 0.05f * (0.6f + section);
            sample += stateB * bowNoise;
            sample += noise * bite * std::exp (-t * 24.0f);
            sample = smoothTowards (sample, 0.035f, stateA);
            return sample * swell * release;
        });
        return;
    }

    if constexpr (buildFlavor() == InstrumentFlavor::flute)
    {
        float breath = 0.16f;
        float brightness = 0.8f;
        float vibrato = 0.004f;
        float warmth = 0.08f;
        float chiff = 0.12f;
        float acousticLengthSec = 4.2f;

        switch (bankIndex)
        {
            case 1:
                breath = 0.24f;
                brightness = 0.68f;
                vibrato = 0.0032f;
                warmth = 0.14f;
                break;
            case 2:
                breath = 0.28f;
                brightness = 1.04f;
                vibrato = 0.0048f;
                chiff = 0.2f;
                break;
            case 3:
                breath = 0.18f;
                brightness = 0.62f;
                vibrato = 0.0028f;
                warmth = 0.2f;
                chiff = 0.08f;
                break;
            default:
                break;
        }

        renderAcousticBank (acousticLengthSec, [&] (float t, float noise, float& phaseA, float& phaseB, float& phaseC, float& phaseD,
                                                    float& phaseE, float& phaseF, float& stateA, float& stateB)
        {
            juce::ignoreUnused (phaseF);
            const auto swell = juce::jlimit (0.0f, 1.0f, t / (0.05f + breath * 0.08f));
            const auto release = std::exp (-juce::jmax (0.0f, t - (acousticLengthSec - 0.55f)) * 3.0f);
            phaseE = std::fmod (phaseE + (5.2f / sampleRateF), 1.0f);
            const auto vib = std::sin (twoPi * phaseE) * vibrato * (0.2f + 0.8f * swell);
            phaseA = std::fmod (phaseA + ((generatedRootHz() * (1.0f + vib)) / sampleRateF), 1.0f);
            phaseB = std::fmod (phaseB + ((generatedRootHz() * 2.0f * (1.0f + vib * 0.45f)) / sampleRateF), 1.0f);
            phaseC = std::fmod (phaseC + ((generatedRootHz() * 3.05f) / sampleRateF), 1.0f);
            phaseD = std::fmod (phaseD + ((generatedRootHz() * 4.1f) / sampleRateF), 1.0f);
            stateA += (noise - stateA) * (0.028f + warmth * 0.03f);

            float sample = (std::sin (twoPi * phaseA) * 0.76f)
                           + (std::sin (twoPi * phaseB) * 0.12f * brightness)
                           + (std::sin (twoPi * phaseC) * 0.06f * brightness)
                           + (std::sin (twoPi * phaseD) * 0.03f * brightness);
            sample += stateA * breath;
            sample += noise * chiff * std::exp (-t * 42.0f);
            sample = smoothTowards (sample, 0.02f + warmth * 0.04f, stateB);
            return sample * swell * release;
        });
        return;
    }

    if constexpr (buildFlavor() == InstrumentFlavor::saxophone)
    {
        float brightness = 0.9f;
        float reed = 0.16f;
        float vibrato = 0.0038f;
        float growl = 0.14f;
        float body = 0.1f;
        float acousticLengthSec = 4.1f;

        switch (bankIndex)
        {
            case 1:
                brightness = 0.78f;
                reed = 0.12f;
                vibrato = 0.0034f;
                growl = 0.1f;
                body = 0.12f;
                break;
            case 2:
                brightness = 0.66f;
                reed = 0.18f;
                vibrato = 0.0026f;
                growl = 0.18f;
                body = 0.16f;
                break;
            case 3:
                brightness = 1.12f;
                reed = 0.22f;
                vibrato = 0.0046f;
                growl = 0.28f;
                body = 0.08f;
                break;
            default:
                break;
        }

        renderAcousticBank (acousticLengthSec, [&] (float t, float noise, float& phaseA, float& phaseB, float& phaseC, float& phaseD,
                                                    float& phaseE, float& phaseF, float& stateA, float& stateB)
        {
            juce::ignoreUnused (stateB);
            const auto swell = juce::jlimit (0.0f, 1.0f, t / 0.06f);
            const auto release = std::exp (-juce::jmax (0.0f, t - (acousticLengthSec - 0.6f)) * 2.8f);
            phaseE = std::fmod (phaseE + (5.0f / sampleRateF), 1.0f);
            phaseF = std::fmod (phaseF + ((generatedRootHz() * 0.5f) / sampleRateF), 1.0f);
            const auto vib = std::sin (twoPi * phaseE) * vibrato * (0.2f + 0.8f * swell);
            phaseA = std::fmod (phaseA + ((generatedRootHz() * (1.0f + vib)) / sampleRateF), 1.0f);
            phaseB = std::fmod (phaseB + ((generatedRootHz() * 2.0f * (1.0f + vib * 0.5f)) / sampleRateF), 1.0f);
            phaseC = std::fmod (phaseC + ((generatedRootHz() * 3.02f) / sampleRateF), 1.0f);
            phaseD = std::fmod (phaseD + ((generatedRootHz() * 5.0f) / sampleRateF), 1.0f);
            stateA += (noise - stateA) * 0.055f;

            const auto growlWave = std::sin ((twoPi * phaseA) + (std::sin (twoPi * phaseE) * (1.2f + growl * 1.6f)));
            float sample = (std::sin (twoPi * phaseA) * 0.56f)
                           + (std::sin (twoPi * phaseB) * 0.24f * brightness)
                           + (std::sin (twoPi * phaseC) * 0.18f * brightness)
                           + (std::sin (twoPi * phaseD) * 0.08f * brightness);
            sample += growlWave * growl * 0.18f;
            sample += stateA * reed;
            sample += std::sin (twoPi * phaseF) * body * 0.12f;
            sample += noise * 0.12f * std::exp (-t * 28.0f);
            return softSaturate (sample * 1.08f) * swell * release;
        });
        return;
    }

    if constexpr (buildFlavor() == InstrumentFlavor::bassGuitar)
    {
        float brightness = 0.76f;
        float attack = 0.72f;
        float body = 0.18f;
        float round = 0.16f;
        float muted = 0.0f;
        float acousticLengthSec = 3.6f;

        switch (bankIndex)
        {
            case 1:
                brightness = 1.02f;
                attack = 1.05f;
                body = 0.14f;
                round = 0.12f;
                break;
            case 2:
                brightness = 0.64f;
                attack = 0.6f;
                body = 0.12f;
                round = 0.1f;
                muted = 0.92f;
                acousticLengthSec = 2.6f;
                break;
            case 3:
                brightness = 0.58f;
                attack = 0.52f;
                body = 0.22f;
                round = 0.24f;
                acousticLengthSec = 4.0f;
                break;
            default:
                break;
        }

        renderAcousticBank (acousticLengthSec, [&] (float t, float noise, float& phaseA, float& phaseB, float& phaseC, float& phaseD,
                                                    float& phaseE, float& phaseF, float& stateA, float& stateB)
        {
            juce::ignoreUnused (stateA);
            phaseA = std::fmod (phaseA + (generatedRootHz() / sampleRateF), 1.0f);
            phaseB = std::fmod (phaseB + ((generatedRootHz() * 2.0f) / sampleRateF), 1.0f);
            phaseC = std::fmod (phaseC + ((generatedRootHz() * 3.01f) / sampleRateF), 1.0f);
            phaseD = std::fmod (phaseD + ((generatedRootHz() * 5.02f) / sampleRateF), 1.0f);
            phaseE = std::fmod (phaseE + ((generatedRootHz() * 0.5f) / sampleRateF), 1.0f);
            phaseF = std::fmod (phaseF + ((2.0f * generatedRootHz()) / sampleRateF), 1.0f);
            const auto env = std::exp (-t * (0.92f + muted * 0.85f));
            const auto attackEnv = attack * std::exp (-t * (34.0f + muted * 26.0f));
            stateB += (noise - stateB) * 0.12f;

            float sample = (std::sin (twoPi * phaseA) * 0.78f)
                           + (std::sin (twoPi * phaseB) * 0.16f * brightness)
                           + (std::sin (twoPi * phaseC) * 0.09f * brightness)
                           + (std::sin (twoPi * phaseD) * 0.05f * brightness * std::exp (-t * 2.1f));
            sample = (sample + std::sin (twoPi * phaseE) * round * 0.18f
                             + std::sin (twoPi * phaseF) * body * 0.14f) * env;
            sample += noise * 0.1f * attackEnv;
            sample += stateB * 0.05f * attackEnv;
            return softSaturate (sample * 1.1f) * (1.0f - muted * 0.1f);
        });
        return;
    }

    if constexpr (buildFlavor() == InstrumentFlavor::organ)
    {
        float h2 = 0.62f;
        float h3 = 0.36f;
        float h4 = 0.18f;
        float h5 = 0.08f;
        float click = 0.08f;
        float chorus = 0.02f;
        float acousticLengthSec = 4.6f;

        switch (bankIndex)
        {
            case 1:
                h2 = 0.48f;
                h3 = 0.28f;
                h4 = 0.1f;
                h5 = 0.04f;
                click = 0.05f;
                chorus = 0.018f;
                break;
            case 2:
                h2 = 0.74f;
                h3 = 0.52f;
                h4 = 0.26f;
                h5 = 0.12f;
                click = 0.11f;
                chorus = 0.015f;
                break;
            case 3:
                h2 = 0.56f;
                h3 = 0.31f;
                h4 = 0.14f;
                h5 = 0.06f;
                click = 0.06f;
                chorus = 0.03f;
                break;
            default:
                break;
        }

        renderAcousticBank (acousticLengthSec, [&] (float t, float noise, float& phaseA, float& phaseB, float& phaseC, float& phaseD,
                                                    float& phaseE, float& phaseF, float& stateA, float& stateB)
        {
            juce::ignoreUnused (stateA, stateB);
            phaseA = std::fmod (phaseA + (261.6256f / sampleRateF), 1.0f);
            phaseB = std::fmod (phaseB + ((261.6256f * 2.0f) / sampleRateF), 1.0f);
            phaseC = std::fmod (phaseC + ((261.6256f * 3.0f) / sampleRateF), 1.0f);
            phaseD = std::fmod (phaseD + ((261.6256f * 4.0f) / sampleRateF), 1.0f);
            phaseE = std::fmod (phaseE + ((261.6256f * 5.0f) / sampleRateF), 1.0f);
            phaseF = std::fmod (phaseF + (0.72f / sampleRateF), 1.0f);
            const auto attack = juce::jlimit (0.0f, 1.0f, t / 0.006f);
            const auto release = std::exp (-juce::jmax (0.0f, t - (acousticLengthSec - 0.8f)) * 2.2f);
            const auto drift = std::sin (twoPi * phaseF) * chorus;

            float sample = std::sin (twoPi * phaseA)
                           + (std::sin (twoPi * std::fmod (phaseB + drift, 1.0f)) * h2)
                           + (std::sin (twoPi * std::fmod (phaseC - drift * 0.6f, 1.0f)) * h3)
                           + (std::sin (twoPi * phaseD) * h4)
                           + (std::sin (twoPi * phaseE) * h5);
            sample = (sample * 0.42f) + (noise * click * std::exp (-t * 58.0f));
            return softSaturate (sample * 1.1f) * attack * release;
        });
        return;
    }

    float lengthSec = 1.8f;
    switch (bankIndex)
    {
        case 1: lengthSec = 2.6f; break;
        case 2: lengthSec = 1.4f; break;
        case 3: lengthSec = 1.1f; break;
        case 4: lengthSec = 1.2f; break;
        case 5: lengthSec = 2.8f; break;
        default: break;
    }

    const auto numSamples = juce::jmax (256, juce::roundToInt (lengthSec * sampleRateF));
    loadedSample.setSize (1, numSamples);
    loadedSample.clear();

    auto* dst = loadedSample.getWritePointer (0);
    float phaseA = 0.0f;
    float phaseB = 0.0f;
    float phaseC = 0.0f;
    float phaseD = 0.0f;
    float stateA = 0.0f;

    for (int i = 0; i < numSamples; ++i)
    {
        const auto t = static_cast<float> (i) / sampleRateF;
        const auto noise = bankNoise.nextFloat() * 2.0f - 1.0f;
        float sample = 0.0f;

        switch (bankIndex)
        {
            case 1:
            {
                phaseA = std::fmod (phaseA + (261.6256f / sampleRateF), 1.0f);
                phaseB = std::fmod (phaseB + (523.2511f / sampleRateF), 1.0f);
                phaseC = std::fmod (phaseC + (130.8128f / sampleRateF), 1.0f);
                phaseD = std::fmod (phaseD + (0.33f / sampleRateF), 1.0f);
                const auto swell = juce::jlimit (0.0f, 1.0f, t / 0.18f);
                const auto env = swell * std::exp (-t * 0.55f);
                const auto saw = (2.0f * phaseA) - 1.0f;
                const auto tri = 1.0f - (4.0f * std::abs (phaseB - 0.5f));
                sample = (saw * 0.46f) + (tri * 0.2f) + (std::sin (twoPi * phaseC) * 0.24f) + (noise * 0.01f);
                sample = smoothTowards (sample, 0.04f, stateA);
                sample += std::sin (twoPi * phaseD) * 0.07f * env;
                sample *= env;
                break;
            }
            case 2:
            {
                phaseA = std::fmod (phaseA + (261.6256f / sampleRateF), 1.0f);
                phaseB = std::fmod (phaseB + (527.0f / sampleRateF), 1.0f);
                const auto env = std::exp (-t * 5.4f);
                const auto click = std::exp (-t * 55.0f);
                sample = ((std::sin (twoPi * phaseA) * 0.7f) + (std::sin (twoPi * phaseB) * 0.28f)) * env;
                sample += noise * 0.17f * click;
                sample = softSaturate (sample * 1.22f);
                break;
            }
            case 3:
            {
                phaseA = std::fmod (phaseA + (220.0f / sampleRateF), 1.0f);
                phaseB = std::fmod (phaseB + (660.0f / sampleRateF), 1.0f);
                phaseC = std::fmod (phaseC + (1210.0f / sampleRateF), 1.0f);
                phaseD = std::fmod (phaseD + (330.0f / sampleRateF), 1.0f);
                const auto attack = juce::jlimit (0.0f, 1.0f, t / 0.03f);
                const auto env = attack * std::exp (-t * 1.9f);
                const auto vowel = (std::sin (twoPi * phaseA) * 0.4f) + (std::sin (twoPi * phaseB) * 0.22f) + (std::sin (twoPi * phaseC) * 0.13f);
                sample = smoothTowards (vowel + (noise * 0.05f), 0.09f, stateA);
                sample += std::sin (twoPi * phaseD) * 0.08f * std::exp (-std::pow ((t - 0.24f) * 4.2f, 2.0f));
                sample *= env;
                break;
            }
            case 4:
            {
                phaseA = std::fmod (phaseA + (65.4064f / sampleRateF), 1.0f);
                phaseB = std::fmod (phaseB + (130.8128f / sampleRateF), 1.0f);
                const auto attack = juce::jlimit (0.0f, 1.0f, t * 28.0f);
                const auto env = attack * std::exp (-t * 3.4f);
                const auto square = phaseB < 0.5f ? 1.0f : -1.0f;
                sample = ((std::sin (twoPi * phaseA) * 0.78f) + (square * 0.14f)) * env;
                sample += noise * 0.04f * std::exp (-t * 44.0f);
                sample = softSaturate (sample * 1.35f);
                break;
            }
            case 5:
            {
                phaseA = std::fmod (phaseA + (261.6256f / sampleRateF), 1.0f);
                phaseB = std::fmod (phaseB + ((261.6256f * 2.76f) / sampleRateF), 1.0f);
                phaseC = std::fmod (phaseC + ((261.6256f * 4.17f) / sampleRateF), 1.0f);
                const auto env = std::exp (-t * 1.55f);
                const auto mod = std::sin (twoPi * phaseB) * (1.8f * std::exp (-t * 2.4f));
                const auto bell = std::sin ((twoPi * phaseA) + mod);
                const auto sparkle = std::sin (twoPi * phaseC) * std::exp (-t * 3.0f);
                sample = (bell * env) + (sparkle * 0.32f) + (noise * 0.012f * std::exp (-t * 7.0f));
                break;
            }
            case 0:
            default:
            {
                phaseA = std::fmod (phaseA + (261.6256f / sampleRateF), 1.0f);
                phaseB = std::fmod (phaseB + (523.2511f / sampleRateF), 1.0f);
                phaseC = std::fmod (phaseC + (784.8768f / sampleRateF), 1.0f);
                const auto env = std::exp (-t * 2.9f);
                const auto hammer = std::exp (-t * 38.0f);
                sample = ((std::sin (twoPi * phaseA) * 0.72f) + (std::sin (twoPi * phaseB) * 0.22f) + (std::sin (twoPi * phaseC) * 0.08f)) * env;
                sample += noise * (0.026f * env + 0.11f * hammer);
                sample = smoothTowards (sample, 0.08f, stateA);
                sample += std::sin (twoPi * std::fmod (phaseA * 0.5f, 1.0f)) * 0.05f * env;
                break;
            }
        }

        dst[i] = sample;
    }

    normalizeBuffer();
}

void AdvancedVSTiAudioProcessor::resetExpression() noexcept
{
    previousPitch = -1.0f;
    noteStartedAtThisSample = false;
    wheel = bend = 0.0f;
    expressionPitch.setCurrentAndTargetValue (pitchNow = renderParams.pitchOffset);
    expressionVibrato.setCurrentAndTargetValue (depthNow = renderParams.vibratoDepth);
}

void AdvancedVSTiAudioProcessor::setExpressionTargets() noexcept
{
    expressionPitch.setTargetValue (renderParams.pitchOffset + bend * renderParams.bendRange);
    expressionVibrato.setTargetValue (renderParams.vibratoDepth + wheel * renderParams.wheelDepth);
}

int AdvancedVSTiAudioProcessor::activeVoiceLimit() const noexcept
{
    if (renderParams.monoEnabled) return 1;
    if constexpr (buildFlavor() == InstrumentFlavor::stringSynth
                  || buildFlavor() == InstrumentFlavor::stringEnsemble)
        return juce::jlimit (1, voiceLimitForFlavor(), renderParams.polyphony);

    return voiceLimitForFlavor();
}

void AdvancedVSTiAudioProcessor::resetArpState()
{
    arpPatternStep = -1;
    arpNoteIndex = -1;
    arpOctaveIndex = 0;
    arpDirection = 1;
    arpSamplesUntilNextStep = 0;
    arpGateSamplesRemaining = 0;
    arpSwingPhase = false;
}

void AdvancedVSTiAudioProcessor::startVoiceForMidiNote (int midiNote, float velocity, int externalPadIndex, bool isArpControlled)
{
    const auto polyphonyLimit = activeVoiceLimit();
    int voiceIndex = 0;
    bool foundVoice = false;
    float oldestVoiceAge = -1.0f;
    float glideStartNote = static_cast<float> (midiNote);

    const auto mono = polyphonyLimit == 1;
    const auto glideMode = renderParams.glideMode;
    const auto vintage = glideMode == 3 && renderParams.monoEnabled;

    for (int i = 0; i < polyphonyLimit; ++i)
    {
        auto& candidate = voices[static_cast<size_t> (i)];
        if (! candidate.active)
        {
            voiceIndex = i;
            foundVoice = true;
            break;
        }

        if (candidate.noteAge > oldestVoiceAge)
        {
            oldestVoiceAge = candidate.noteAge;
            voiceIndex = i;
        }
    }

    auto& voice = voices[static_cast<size_t> (voiceIndex)];
    if constexpr (! isDrumFlavor())
    {
        // Only one pitch source per sample. Members of a chord must never
        // glide from one another just because their MIDI arrived in order.
        const bool connected = mono ? (voice.active && voice.keyDown && voice.stopFade == 0)
                                    : heldNotes.size() > 1;
        const bool glide = renderParams.glideSamples > 0 && previousPitch >= 0.0f
            && ! noteStartedAtThisSample && (glideMode == 2 || (glideMode == 1 && connected)
                                           || (vintage && voice.active));
        if (glide)
            glideStartNote = mono && voice.active && voice.stopFade == 0 ? voice.currentMidiNote : previousPitch;
        previousPitch = static_cast<float> (midiNote);
        noteStartedAtThisSample = true;
        voice.targetMidiNote = previousPitch;
        voice.currentMidiNote = glideStartNote;
        voice.glideRemaining = glide && ! vintage && glideStartNote != previousPitch ? renderParams.glideSamples : 0;
        voice.glideStep = voice.glideRemaining > 0 ? (previousPitch - glideStartNote) / voice.glideRemaining : 0.0f;
        if (mono && connected && glideMode == 1 && ! isArpControlled && ! isAcousticFlavor())
        {
            voice.midiNote = midiNote;
            voice.noteAge = 0.0f;
            return; // Continuous phase, gate and envelopes on a legato phrase.
        }
        voice.keyDown = true;
        voice.vibratoPhase = 0.0f;
        voice.vibratoAge = 0;
    }

    if (! foundVoice && voice.active)
    {
        voice.ampEnv.reset();
        voice.filterEnv.reset();
    }

    voice.active = true;
    voice.stopFade = 0;
    voice.arpControlled = isArpControlled;
    voice.midiNote = midiNote;
    if constexpr (! isDrumFlavor())
    {
        voice.matchVoice.start (midiNote);
       #if AIMS_LEAD_TEXTURE
        voice.textureVoice.start (midiNote, texture);
       #endif
        voice.harmonicEQ.start();
    }
   #if defined(MUTAGEN_RECORDED_VOICES)
    voice.recording.start (performer, renderParams.recording, midiNote, velocity,
                           renderParams.recordedMix, currentSampleRate);
   #if AIMS_ADAGIO
    float joined = 0.f;
    for (const auto& neighbour : voices)
        if (&neighbour != &voice && neighbour.active && neighbour.noteAge > .065f &&
            std::abs (neighbour.midiNote - midiNote) <= 7)
        {
            if (neighbour.keyDown) joined = 1.f;
            else if (neighbour.desk.offAge >= 0.f)
                joined = juce::jmax (joined, 1.f - neighbour.desk.offAge / .095f);
        }
    voice.desk.start (performer, stage, renderParams.adagio, renderParams.recording, midiNote, velocity,
                      joined, currentSampleRate);
   #endif
   #endif
   #if AIMS_MODELLED_INSTRUMENT
    voice.acoustic.start (midiNote);
   #if AIMS_STRIKE_FM
    voice.fmStrike = {};
   #endif
   #endif
    voice.velocity = velocity;
    voice.phase = 0.0f;
    voice.osc2Phase = 0.0f;
    voice.subPhase = 0.0f;
    voice.fmPhase = 0.0f;
    voice.syncPhase = 0.0f;
    voice.samplePos = 0.0f;
   #if AIMS_INSTRUMENT_FLAVOR == 7
    voice.session.start (sessionBank, juce::roundToInt (sessionVoice->load (std::memory_order_relaxed)),
                         midiNote, velocity, sessionTurns[(size_t) juce::jlimit (0, 127, midiNote)],
                         renderParams.sampleStart, renderParams.sampleEnd, currentSampleRate);
   #endif
    voice.noteAge = 0.0f;
    voice.auxPhase = 0.0f;
    voice.toneState = 0.0f;
    voice.colourState = 0.0f;
    voice.articulationState = 0.0f;
    if constexpr (isAcousticFlavor())
    {
        const auto seedA = 0.5f + (0.5f * std::sin ((static_cast<float> (midiNote) * 0.713f) + (velocity * 3.91f)));
        const auto seedB = std::cos ((static_cast<float> (midiNote) * 1.173f) + (velocity * 5.27f));
        voice.auxPhase = std::fmod (seedA * 0.97f, 1.0f);
        voice.toneState = seedB * 0.018f;
        voice.colourState = (seedA - 0.5f) * 0.028f;
        voice.articulationState = seedB * 0.012f;
    }
    voice.externalPadIndex = externalPadIndex;
    voice.externalSampleRootMidi = midiNote;
    voice.externalSamplePosition = 0.0;
    voice.externalSampleGain = 1.0f;
    voice.externalSampleTuneSemitones = 0.0f;
    voice.externalSampleLoopStart = 0;
    voice.externalSampleLoopEnd = 0;
    voice.externalSampleLoopEnabled = false;
    voice.externalSample.reset();
    if constexpr (buildFlavor() == InstrumentFlavor::vec1DrumPad)
    {
        if (juce::isPositiveAndBelow (externalPadIndex, vecPadCount))
        {
            const auto index = static_cast<size_t> (externalPadIndex);
            const auto& controls = padControls[index];
            const auto selectedKit = currentKit();
            voice.externalSample = std::atomic_load (&personalSamples[index]);
            const auto* machine = voice.externalSample ? nullptr : kitAt (selectedKit);
            if (machine != nullptr)
            {
                const auto& variants = (*machine)[index];
                if (! variants.empty())
                {
                    int requested = juce::roundToInt (controls[5]->load (std::memory_order_relaxed));
                    if (selectedKit >= liveRoomKit)
                    {
                        // Zero follows the player's touch. The other positions
                        // lock a specific microphone take for sound design.
                        if (requested > 0) --requested;
                        else
                        {
                            const int layers = (int) variants.size() / 2;
                            const int layer = layers == 3 ? (velocity < .47f ? 0 : velocity < .81f ? 1 : 2)
                                                         : (layers == 2 && velocity >= .72f ? 1 : 0);
                            requested = 2 * layer + (int) (roomStrikes[index][(size_t) layer]++ & 1u);
                        }
                    }
                    const int choice = juce::jlimit (0, (int) variants.size() - 1, requested);
                    voice.externalSample = variants[(size_t) choice];
                }
            }
            else if (! voice.externalSample)
                voice.externalSample = std::atomic_load (&externalPadSamples[index]);

            // Latch pitch and attack at the strike. No retuning a sounding
            // tail when the next hit has an automated tuning or sample change.
            voice.kick.mix = 0.f;
            if (externalPadIndex == 0)
                voice.kick.start (kickControls, currentSampleRate, controls[3]->load());
            voice.percussion.mix = 0.f;
            if (mutagen::percussion::supported (externalPadIndex))
                voice.percussion.start (percussionControls[index],currentSampleRate,controls[3]->load(),externalPadIndex);
            bool synthesising = voice.kick.mix > 0.f || voice.percussion.mix > 0.f;
           #if AIMS_INSTRUMENT_FLAVOR == 10
            voice.resonator.start (resonatorControls, externalPadIndex, currentSampleRate, controls[3]->load());
            synthesising |= voice.resonator.mix > 0.f;
           #endif
            if (voice.externalSample || synthesising)
            {
                const double tune = controls[3]->load();
                const double sampleRate = voice.externalSample ? voice.externalSample->sampleRate : currentSampleRate;
                voice.padStep = juce::jlimit (0.125, 8.0, sampleRate / currentSampleRate
                                                    * (tune == 0.0 ? 1.0 : std::exp2 (tune / 12.0)));
                const auto modelled = machine != nullptr && (selectedKit != localKit || ! hasLinnKit())
                                    && (selectedKit != localMix || ! hasLocalMix());
                voice.padFilter = ! modelled ? -1 : voice.padStep <= 1.0 ? 0 :
                    juce::jlimit (1, 23, 1 + juce::roundToInt ((.94 - .94 / voice.padStep) / .037));
                const auto attack = controls[4]->load();
                voice.padAttackRate = attack > 0 ? (float) (1.0 / (currentSampleRate * attack)) : 0.0f;
                voice.padAttackPhase = attack > 0 ? 0.0f : 1.0f;
            }
        }
    }
    if constexpr (buildFlavor() == InstrumentFlavor::piano)
        assignPianoSampleToVoice (voice, midiNote, velocity);
    else if constexpr (isAcousticFlavor() && ! isModelledFlavor())
    {
        assignAcousticSampleToVoice (voice, midiNote, velocity);
    }
    voice.sawBeatPhase.fill (0.0f);
    voice.unisonPhases.fill (0.0f);
    if constexpr (supportsStack())
        if (renderParams.stackPhase > 0.0f && renderParams.unisonVoices > 1)
            for (int i = 1; i < renderParams.unisonVoices; ++i)
                voice.unisonPhases[static_cast<size_t> (i)] = renderParams.stackPhase
                    * std::fmod (0.618034f * i + 0.073f * midiNote, 1.0f);
    voice.unisonSamplePositions.fill (0.0f);
    voice.ampEnv.noteOn();
    voice.filterEnv.noteOn();

    if (renderParams.lfo1EnvMode)
        lfo1Phase = 0.0f;
    if (renderParams.lfo2EnvMode)
        lfo2Phase = 0.0f;
    if (renderParams.lfo3EnvMode)
        lfo3Phase = 0.0f;
}

void AdvancedVSTiAudioProcessor::releaseArpVoices (bool immediate)
{
    for (auto& voice : voices)
    {
        if (! voice.active || ! voice.arpControlled)
            continue;

        if (immediate)
        {
            voice.active = false;
            voice.arpControlled = false;
            voice.midiNote = -1;
            voice.currentMidiNote = -1.0f;
            voice.targetMidiNote = -1.0f;
            voice.velocity = 0.0f;
            voice.ampEnv.reset();
            voice.filterEnv.reset();
        }
        else
        {
            voice.ampEnv.noteOff();
            voice.filterEnv.noteOff();
        }
    }
}

void AdvancedVSTiAudioProcessor::triggerArpStep()
{
    if (! renderParams.arpEnabled || heldNotes.isEmpty())
    {
        releaseArpVoices (false);
        resetArpState();
        return;
    }

    const auto& patterns = virusArpPatterns();
    if (patterns.empty())
        return;

    const auto patternIndex = juce::jlimit (0, static_cast<int> (patterns.size()) - 1, renderParams.arpPattern);
    const auto& pattern = patterns[static_cast<size_t> (patternIndex)];
    if (pattern.steps.empty())
        return;

    const auto previousPatternStep = arpPatternStep;
    arpPatternStep = (arpPatternStep + 1) % static_cast<int> (pattern.steps.size());
    const bool patternWrapped = previousPatternStep >= 0 && arpPatternStep == 0;
    const auto& step = pattern.steps[static_cast<size_t> (arpPatternStep)];

    const auto arpOctaves = juce::jlimit (1, 4, renderParams.arpOctaves);
    const auto arpMode = renderParams.arpMode;

    auto& orderedNotes = arpScratch;
    orderedNotes.clearQuick();
    orderedNotes.addArray (heldNotes);
    if (arpMode != 4)
        orderedNotes.sort();

    if (orderedNotes.isEmpty())
        return;

    auto nextOrderedNote = [&orderedNotes, this, arpMode, arpOctaves, &step] (bool shouldAdvance) -> int
    {
        const auto noteCount = orderedNotes.size();
        if (noteCount <= 0)
            return -1;

        if (arpMode == 3)
        {
            if (shouldAdvance || arpNoteIndex < 0 || arpNoteIndex >= noteCount)
                arpNoteIndex = random.nextInt (noteCount);

            const auto octaveIndex = juce::jlimit (0, arpOctaves - 1,
                                                   random.nextInt (arpOctaves) + step.octaveOffset);
            return orderedNotes[arpNoteIndex] + (octaveIndex * 12);
        }

        if (arpNoteIndex < 0 || arpNoteIndex >= noteCount)
        {
            arpDirection = arpMode == 1 ? -1 : 1;
            arpNoteIndex = arpMode == 1 ? noteCount - 1 : 0;
        }
        else if (shouldAdvance)
        {
            bool wrapped = false;

            switch (arpMode)
            {
                case 1:
                    --arpNoteIndex;
                    if (arpNoteIndex < 0)
                    {
                        arpNoteIndex = noteCount - 1;
                        wrapped = true;
                    }
                    break;
                case 2:
                    if (noteCount == 1)
                    {
                        wrapped = true;
                    }
                    else
                    {
                        arpNoteIndex += arpDirection;
                        if (arpNoteIndex >= noteCount)
                        {
                            arpDirection = -1;
                            arpNoteIndex = noteCount - 2;
                            wrapped = true;
                        }
                        else if (arpNoteIndex < 0)
                        {
                            arpDirection = 1;
                            arpNoteIndex = 1;
                            wrapped = true;
                        }
                    }
                    break;
                case 4:
                case 0:
                default:
                    ++arpNoteIndex;
                    if (arpNoteIndex >= noteCount)
                    {
                        arpNoteIndex = 0;
                        wrapped = true;
                    }
                    break;
            }

            if (wrapped && arpOctaves > 1)
                arpOctaveIndex = (arpOctaveIndex + 1) % arpOctaves;
        }

        const auto transposedOctave = juce::jlimit (0, arpOctaves - 1, arpOctaveIndex + step.octaveOffset);
        return orderedNotes[juce::jlimit (0, noteCount - 1, arpNoteIndex)] + (transposedOctave * 12);
    };

    releaseArpVoices (true);

    if (arpMode == 5 && patternWrapped && arpOctaves > 1)
        arpOctaveIndex = (arpOctaveIndex + 1) % arpOctaves;

    if (step.active)
    {
        const auto stepVelocity = juce::jlimit (0.05f, 1.0f, step.velocity);

        if (arpMode == 5)
        {
            for (const auto note : orderedNotes)
            {
                const auto transposedOctave = juce::jlimit (0, arpOctaves - 1, arpOctaveIndex + step.octaveOffset);
                startVoiceForMidiNote (note + (transposedOctave * 12), stepVelocity, -1, true);
            }
        }
        else
        {
            const auto midiNote = nextOrderedNote (step.advanceNote || previousPatternStep < 0);
            if (midiNote >= 0)
                startVoiceForMidiNote (midiNote, stepVelocity, -1, true);
        }
    }

    const auto baseStepSamples = juce::jmax (1, static_cast<int> (currentSampleRate / juce::jmax (0.25f, renderParams.arpRate)));
    const auto swingAmount = juce::jlimit (0.0f, 0.75f, renderParams.arpSwing);
    const auto swingScale = swingAmount <= 0.0001f
                                ? 1.0f
                                : (arpSwingPhase ? 1.0f + (swingAmount * 0.5f)
                                                 : juce::jmax (0.25f, 1.0f - (swingAmount * 0.5f)));
    arpSwingPhase = ! arpSwingPhase;
    arpSamplesUntilNextStep = juce::jmax (1, juce::roundToInt (static_cast<float> (baseStepSamples) * swingScale));
    arpGateSamplesRemaining = step.active
                                  ? juce::jmax (1,
                                                juce::roundToInt (static_cast<float> (arpSamplesUntilNextStep)
                                                                  * juce::jlimit (0.08f, 1.5f, renderParams.arpGate)
                                                                  * juce::jlimit (0.1f, 1.5f, step.gateScale)))
                                  : 0;
}

void AdvancedVSTiAudioProcessor::handleMidiMessage (const juce::MidiMessage& msg)
{
    if constexpr (! isDrumFlavor())
    {
        if (msg.isPitchWheel() || msg.isControllerOfType (1) || msg.isResetAllControllers())
        {
            if (msg.isPitchWheel())
            {
                const int shift = msg.getPitchWheelValue() - 8192;
                bend = static_cast<float> (shift) / (shift > 0 ? 8191.0f : 8192.0f);
            }
            else if (msg.isControllerOfType (1)) wheel = msg.getControllerValue() / 127.0f;
            else bend = wheel = 0.0f;
            setExpressionTargets();
            return;
        }
    }
    if (msg.isAllNotesOff() || msg.isAllSoundOff())
    {
        resetExpression();
        heldNotes.clearQuick();
        resetArpState();
        for (auto& voice : voices)
        {
            voice.keyDown = false;
            if (msg.isAllSoundOff() || isDrumFlavor())
                voice.active = false;
            voice.ampEnv.noteOff();
            voice.filterEnv.noteOff();
        }
        return;
    }
    if (msg.isNoteOn())
    {
        int externalPadIndex = -1;
        if constexpr (buildFlavor() == InstrumentFlavor::vec1DrumPad)
        {
            externalPadIndex = externalPadIndexForMidi (msg.getNoteNumber());
            if (externalPadIndex < 0)
                return;
        }

        if constexpr (isSynthDrumFlavor())
        {
            const auto triggeredKind = drumKindForMidi (msg.getNoteNumber());
            if (isHatKind (triggeredKind))
            {
                for (auto& activeVoice : voices)
                {
                    if (! activeVoice.active)
                        continue;

                    if (isHatKind (drumKindForMidi (activeVoice.midiNote)))
                    {
                        activeVoice.active = false;
                        activeVoice.ampEnv.reset();
                        activeVoice.filterEnv.reset();
                    }
                }
            }
        }

        if constexpr (! isDrumFlavor())
        {
            heldNotes.removeAllInstancesOf (msg.getNoteNumber());
            heldNotes.add (msg.getNoteNumber());
            heldVelocities[static_cast<size_t> (msg.getNoteNumber())] = msg.getFloatVelocity();

            if (renderParams.arpEnabled)
            {
                if (heldNotes.size() == 1)
                    resetArpState();

                arpSamplesUntilNextStep = 0;
                arpGateSamplesRemaining = 0;
                return;
            }
        }

        startVoiceForMidiNote (msg.getNoteNumber(), msg.getFloatVelocity(), externalPadIndex, false);
        return;
    }

    if (msg.isNoteOff())
    {
        if constexpr (buildFlavor() == InstrumentFlavor::vec1DrumPad)
        {
            const auto note = msg.getNoteNumber();
            for (auto& voice : voices)
            {
                if (! voice.active || voice.midiNote != note || ! juce::isPositiveAndBelow (voice.externalPadIndex, vecPadCount))
                    continue;

                const auto padIndex = static_cast<size_t> (voice.externalPadIndex);
                const auto sustainTime = juce::jmax (0.0f, renderParams.externalPadSustainTimes[padIndex]);
                const auto releaseTime = juce::jmax (0.0f, renderParams.externalPadReleaseTimes[padIndex]);
                if (releaseTime <= 0.0f)
                {
                    voice.active = false;
                }
                else
                {
                    voice.noteAge = juce::jmax (voice.noteAge, sustainTime);
                }
            }
            return;
        }

        if constexpr (isDrumFlavor())
            return;

        const auto note = msg.getNoteNumber();
        const bool keepLatchedForArp = arpHoldEnabled.load() && renderParams.arpEnabled;
        if (keepLatchedForArp)
            return;

        heldNotes.removeAllInstancesOf (note);
        if (renderParams.arpEnabled)
        {
            if (heldNotes.isEmpty())
            {
                releaseArpVoices (false);
                resetArpState();
            }
            return;
        }

        if (renderParams.glideMode == 1 && activeVoiceLimit() == 1 && ! heldNotes.isEmpty()
            && voices.front().active && voices.front().midiNote == note)
        {
            const auto held = heldNotes.getLast();
            startVoiceForMidiNote (held, heldVelocities[static_cast<size_t> (held)], -1, false);
            return;
        }

        for (auto& voice : voices)
        {
            if (voice.active && voice.midiNote == note)
            {
                voice.keyDown = false;
               #if AIMS_ADAGIO
                voice.desk.offAge = 0.f;
               #endif
                voice.ampEnv.noteOff();
                voice.filterEnv.noteOff();
            }
        }
    }
}

float AdvancedVSTiAudioProcessor::lfoValue (int shape, float phase) const
{
    const auto wrapped = phase - std::floor (phase);
    if (shape == 1)
        return 1.0f - 4.0f * std::abs (wrapped - 0.5f);
    if (shape == 2)
        return 2.0f * wrapped - 1.0f;
    if (shape == 3)
    {
        const auto hashed = std::sin ((wrapped + 1.0f) * 12345.6789f) * 43758.5453f;
        return 2.0f * (hashed - std::floor (hashed)) - 1.0f;
    }
    if (shape == 4)
        return wrapped < 0.5f ? 1.0f : -1.0f;
    return std::sin (twoPi * wrapped);
}

float AdvancedVSTiAudioProcessor::oscSampleForState (float& phase, float& samplePos, float baseFreq, OscType type,
                                                     float syncAmount, float fmIndex, float pulseWidth, float& beatPhase)
{
    // The master advances by exactly one cycle per played period. Deriving
    // the slave from the fractional master phase preserves sub-sample resets
    // even at non-integral ratios, during pitch bends and across buffers.
    baseFreq = juce::jlimit (1.0f, 0.48f * static_cast<float> (currentSampleRate), baseFreq);
    const auto increment = baseFreq / static_cast<float> (currentSampleRate);
    phase = wrapCycle (phase + increment);
    if (type == OscType::sample)
    {
        const auto& loadedSample = generatedBanks[static_cast<size_t> (juce::jlimit (0, 5, renderParams.sampleBank))];
        if (loadedSample.getNumSamples() <= 1)
            return 0.0f;
        const auto totalSamples = loadedSample.getNumSamples();
        const auto loopStart = juce::jlimit (0, totalSamples - 1, juce::roundToInt (renderParams.sampleStart * static_cast<float> (totalSamples - 1)));
        const auto loopEnd = juce::jlimit (loopStart + 1, totalSamples, juce::roundToInt (renderParams.sampleEnd * static_cast<float> (totalSamples)));
        // A held plucked string must not attack a second time on high notes.
        // Retain sample looping when the user deliberately sets a short slice.
        const auto pluckedString = buildFlavor() == InstrumentFlavor::bassGuitar
                                && loopStart == 0 && renderParams.sampleEnd >= 0.9599f;
        if (pluckedString && samplePos >= static_cast<float> (loopEnd))
            return 0.0f;
        if (samplePos < static_cast<float> (loopStart) || samplePos >= static_cast<float> (loopEnd))
            samplePos = static_cast<float> (loopStart);

        auto interpolatedLoadedSampleAt = [&] (float position) -> float
        {
            const auto indexA = juce::jlimit (loopStart, loopEnd - 1, static_cast<int> (position));
            const auto indexB = (indexA + 1 < loopEnd) ? (indexA + 1) : loopStart;
            const auto alpha = position - static_cast<float> (indexA);
            const auto sampleA = loadedSample.getSample (0, indexA);
            const auto sampleB = loadedSample.getSample (0, indexB);
            return juce::jmap (alpha, sampleA, sampleB);
        };

        auto sample = interpolatedLoadedSampleAt (samplePos);
        const auto loopLength = juce::jmax (1, loopEnd - loopStart);
        const auto crossfadeSamples = juce::jlimit (16, 256, loopLength / 3);
        const auto distanceToLoopEnd = static_cast<float> (loopEnd) - samplePos;

        if (pluckedString)
        {
            const auto fade = juce::jmin (1.0f, distanceToLoopEnd / (0.035f * static_cast<float> (currentSampleRate)));
            samplePos += baseFreq / generatedRootHz();
            return sample * fade;
        }
        if (crossfadeSamples > 0 && distanceToLoopEnd <= static_cast<float> (crossfadeSamples))
        {
            const auto wrappedPosition = static_cast<float> (loopStart)
                                         + (static_cast<float> (crossfadeSamples) - distanceToLoopEnd);
            const auto headSample = interpolatedLoadedSampleAt (wrappedPosition);
            const auto blend = juce::jlimit (0.0f, 1.0f, 1.0f - (distanceToLoopEnd / static_cast<float> (crossfadeSamples)));
            sample = juce::jmap (blend, sample, headSample);
        }

        // baseFreq was already bounded below Nyquist. A fixed 8x clamp
        // collapses the upper register of low-rooted instruments to one note.
        const auto playbackRatio = isAcousticFlavor() ? baseFreq / generatedRootHz()
                                                     : juce::jlimit (0.125f, 8.0f, baseFreq / generatedRootHz());
        samplePos += playbackRatio;
        if (samplePos >= static_cast<float> (loopEnd))
        {
            const auto wrappedOffset = std::fmod (samplePos - static_cast<float> (loopStart), static_cast<float> (loopLength));
            samplePos = static_cast<float> (loopStart) + wrappedOffset;
        }
        return sample;
    }

    // Integrate a 2:1 FM pair in phase space. The bounded modulation
    // index is independent of register and cannot detune a stacked voice.
    const auto offset = fmIndex > 0.0f ? -fmIndex * std::sin (2.0f * twoPi * phase) : 0.0f;
    const auto position = wrapCycle (phase + offset / (1.0f + syncAmount));
    const auto width = juce::jlimit (0.05f, 0.95f, pulseWidth);
    if (syncAmount <= 0.0f || type == OscType::noise)
        return waveformAt (position, baseFreq, type, width, beatPhase);
    const float ratio = juce::jmin (1.0f + syncAmount, 0.48f / increment);
    const float slave = wrapCycle (phase * ratio + offset);
    // Retain a fundamental at high integer ratios. Advance the hypersaw
    // beat clock only once for each output sample.
    float slaveBeat = beatPhase;
    const float masterSample = waveformAt (position, baseFreq, type, width, beatPhase);
    const float slaveSample = waveformAt (slave, baseFreq * ratio, type, width, slaveBeat);
    return masterSample + 0.44f * (slaveSample - masterSample);
}

float AdvancedVSTiAudioProcessor::basicOscSample (float& phase, float frequency, OscType type, float pulseWidth, float& beatPhase)
{
    phase = wrapCycle (phase + frequency / static_cast<float> (currentSampleRate));
    return waveformAt (phase, frequency, type, pulseWidth, beatPhase);
}

float AdvancedVSTiAudioProcessor::waveformAt (float phase, float frequency, OscType type, float clampedPulseWidth, float& beatPhase)
{
    const auto increment = frequency / static_cast<float> (currentSampleRate);
    switch (type)
    {
        case OscType::saw:
            return 2.0f * phase - 1.0f - stepCorrection (phase, increment);
        case OscType::square:
            return (phase < clampedPulseWidth ? 1.0f : -1.0f)
                 + stepCorrection (phase, increment)
                 - stepCorrection (wrapCycle (phase - clampedPulseWidth), increment);
        case OscType::noise: return random.nextFloat() * 2.0f - 1.0f;
        case OscType::hypersaw: return hypersawSample (phase, increment, clampedPulseWidth, beatPhase);
        case OscType::wavetableFormant: return wavetableOscSample (phase, frequency, clampedPulseWidth, 0);
        case OscType::wavetableComplex: return wavetableOscSample (phase, frequency, clampedPulseWidth, 1);
        case OscType::wavetableMetal: return wavetableOscSample (phase, frequency, clampedPulseWidth, 2);
        case OscType::wavetableVocal: return wavetableOscSample (phase, frequency, clampedPulseWidth, 3);
        case OscType::sample:
        case OscType::sine:
        default:
            return std::sin (twoPi * phase);
    }
}

void AdvancedVSTiAudioProcessor::applyPendingUiActions (juce::MidiBuffer& midiMessages, int blockSamples)
{
    auto releaseAllNotes = [this] (bool hardKill)
    {
        resetExpression();
        heldNotes.clearQuick();
        resetArpState();
        keyboardState.reset();

        for (auto& voice : voices)
        {
            if (! voice.active)
                continue;

            if (hardKill)
            {
                voice.active = false;
                voice.arpControlled = false;
                voice.midiNote = -1;
                voice.currentMidiNote = -1.0f;
                voice.targetMidiNote = -1.0f;
                voice.velocity = 0.0f;
                voice.ampEnv.reset();
                voice.filterEnv.reset();
            }
            else
            {
                voice.ampEnv.noteOff();
                voice.filterEnv.noteOff();
            }
        }
    };

    if (pendingPanicAllNotes.exchange (false))
    {
        pendingReleaseHeldNotes.store (false);
        activeAuditionNote = -1;
        auditionSamplesRemaining = 0;
        releaseAllNotes (true);
    }
    else if (pendingReleaseHeldNotes.exchange (false))
    {
        activeAuditionNote = -1;
        auditionSamplesRemaining = 0;
        releaseAllNotes (false);
    }

    if (activeAuditionNote >= 0)
    {
        auditionSamplesRemaining -= blockSamples;
        if (auditionSamplesRemaining <= 0)
        {
            midiMessages.addEvent (juce::MidiMessage::noteOff (1, activeAuditionNote), 0);
            activeAuditionNote = -1;
            auditionSamplesRemaining = 0;
        }
    }

    const auto requestedNote = pendingAuditionNote.exchange (-1);
    if (requestedNote >= 0)
    {
        if (activeAuditionNote >= 0)
            midiMessages.addEvent (juce::MidiMessage::noteOff (1, activeAuditionNote), 0);

        const auto velocity = static_cast<juce::uint8> (juce::jlimit (1, 127, pendingAuditionVelocity.load()));
        midiMessages.addEvent (juce::MidiMessage::noteOn (1, requestedNote, velocity), 0);
        activeAuditionNote = requestedNote;
        auditionSamplesRemaining = juce::jmax (1,
                                               juce::roundToInt (currentSampleRate
                                                                 * static_cast<double> (juce::jmax (80, pendingAuditionDurationMs.load()))
                                                                 / 1000.0));
    }
}

float AdvancedVSTiAudioProcessor::hypersawSample (float phase, float increment, float shape, float& beatPhase) const
{
    // One continuous beat phase fans the five saws out symmetrically.
    // At maximum width the outer pair runs approximately +/- 16 cents.
    const float delta = increment * shape * .005f;
    beatPhase += delta;
    beatPhase -= std::floor (beatPhase);
    float sample = 0;
    for (int n = -2; n <= 2; ++n)
    {
        float t = phase + n * (beatPhase + .043f);
        t -= std::floor (t);
        const float dt = juce::jlimit (.00001f, .49f, std::abs (increment + n * delta));
        float saw = 2*t - 1;
        // Polynomial step correction at the wrap reduces aliasing on high notes.
        if (t < dt) { const float x = 1 - t / dt; saw += x*x; }
        else if (t > 1-dt) { const float x = 1 + (t-1)/dt; saw -= x*x; }
        sample += saw * (n == 0 ? .32f : std::abs(n) == 1 ? .24f : .19f);
    }
    return juce::jlimit (-1.0f, 1.0f, sample);
}

float AdvancedVSTiAudioProcessor::wavetableOscSample (float& phase, float frequency, float shape, int variant)
{
    const auto position = juce::jmap (juce::jlimit (0.05f, 0.95f, shape), 0.05f, 0.95f, 0.0f, 1.0f);
    const auto& frames = virusWavetableFramesForVariant (variant);
    const auto framePosition = position * static_cast<float> (frames.size() - 1);
    const auto frameA = juce::jlimit (0, static_cast<int> (frames.size()) - 1, static_cast<int> (std::floor (framePosition)));
    const auto frameB = juce::jlimit (0, static_cast<int> (frames.size()) - 1, frameA + 1);
    const auto blend = framePosition - static_cast<float> (frameA);

    const auto sampleA = sampleVirusWavetableFrame (phase,
                                                    frequency,
                                                    currentSampleRate,
                                                    frames[static_cast<size_t> (frameA)]);
    const auto sampleB = sampleVirusWavetableFrame (phase,
                                                    frequency,
                                                    currentSampleRate,
                                                    frames[static_cast<size_t> (frameB)]);

    return juce::jlimit (-1.0f, 1.0f, juce::jmap (blend, sampleA, sampleB));
}

float AdvancedVSTiAudioProcessor::renderDrumVoiceSample (VoiceState& voice)
{
    if (! voice.active)
        return 0.0f;

    const auto age = voice.noteAge;
    const auto dt = 1.0f / static_cast<float> (currentSampleRate);
    const auto noise = random.nextFloat() * 2.0f - 1.0f;
    const auto kind = drumKindForMidi (voice.midiNote);
    const auto voiceIndex = drumVoiceIndex (kind);
    const auto voiceTune = renderParams.detune + renderParams.drumVoiceTunes[voiceIndex];
    const auto tuneRatio = std::pow (2.0f, voiceTune / 12.0f);
    const auto accent = juce::jlimit (0.0f, 1.0f, renderParams.fmAmount / 200.0f);
    const auto punch = accent;
    const auto attack = juce::jlimit (0.0f, 1.0f, renderParams.syncAmount);
    const auto kickAttack = juce::jlimit (0.0f, 1.0f, 0.35f * attack + 0.65f * renderParams.drumKickAttack);
    const auto snareTone = juce::jlimit (0.0f, 1.0f, renderParams.drumSnareTone);
    const auto snareSnappy = juce::jlimit (0.0f, 1.0f, renderParams.drumSnareSnappy);
    const auto decayMacro = std::sqrt (juce::jlimit (0.0f, 1.0f, renderParams.gateLength / 2.4f));
    const auto decayScale = juce::jmap (decayMacro, 0.68f, buildFlavor() == InstrumentFlavor::drum808 ? 2.25f : 1.95f);
    const auto voiceDecayScale = 0.4f + renderParams.drumVoiceDecays[voiceIndex] * 1.2f;
    const auto brightness = normalizedLogValue (renderParams.cutoff, 120.0f, 20000.0f);
    const auto noiseMacro = juce::jlimit (0.0f, 1.0f, renderParams.filterEnvAmount);
    const auto ring = juce::jlimit (0.0f, 1.0f, (renderParams.resonance - 0.1f) / 1.1f);
    const auto pitchScale = tuneRatio * juce::jmap (brightness, 0.94f, 1.08f);

    float output = 0.0f;
    float duration = 0.4f;
    auto scaledHz = [pitchScale] (float hz) -> float
    {
        return hz * pitchScale;
    };
    auto advanceSine = [dt] (float& phase, float hz) -> float
    {
        phase = wrapCycle (phase + hz * dt);
        return std::sin (twoPi * phase);
    };
    auto advanceSquare = [dt] (float& phase, float hz) -> float
    {
        phase = wrapCycle (phase + hz * dt);
        return phase < 0.5f ? 1.0f : -1.0f;
    };

    if constexpr (buildFlavor() == InstrumentFlavor::drum808)
    {
        switch (kind)
        {
            case DrumVoiceKind::kick:
            {
                duration = 1.45f;
                const auto pitch = scaledHz (34.0f + (82.0f + (punch * 26.0f)) * std::exp (-age * (7.5f + kickAttack * 5.0f)));
                voice.auxPhase = wrapCycle (voice.auxPhase + pitch * dt);
                const auto body = std::sin (twoPi * voice.auxPhase) * std::exp (-age * (2.2f + ring * 0.6f));
                const auto sub = std::sin (twoPi * wrapCycle (voice.auxPhase * 0.5f)) * std::exp (-age * 1.8f);
                const auto beater = noise * (0.03f + punch * 0.06f + kickAttack * 0.06f) * std::exp (-age * 95.0f);
                output = (body * 0.92f) + (sub * 0.42f) + beater;
                break;
            }
            case DrumVoiceKind::snare:
            {
                duration = 0.62f;
                const auto toneScale = juce::jmap (snareTone, 0.84f, 1.28f);
                const auto body = ((advanceSine (voice.phase, scaledHz (182.0f * toneScale)) * 0.6f)
                                   + (advanceSine (voice.fmPhase, scaledHz (331.0f * toneScale)) * 0.38f)) * std::exp (-age * (8.4f - snareTone * 1.8f));
                const auto rattle = noise * std::exp (-age * (14.0f - brightness * 2.0f - snareSnappy * 3.0f));
                output = (body * juce::jmap (snareTone, 0.66f, 0.52f)) + (rattle * juce::jmap (snareSnappy, 0.62f, 0.96f));
                break;
            }
            case DrumVoiceKind::rim:
            {
                duration = 0.12f;
                const auto wood = (advanceSine (voice.phase, scaledHz (1710.0f)) * 0.54f) + (advanceSine (voice.fmPhase, scaledHz (2440.0f)) * 0.24f);
                const auto click = noise * std::exp (-age * 78.0f);
                output = (wood * std::exp (-age * 26.0f)) + (click * 0.12f);
                break;
            }
            case DrumVoiceKind::clap:
            {
                duration = 0.5f;
                const auto pulseA = std::exp (-std::pow ((age - 0.00f) * 38.0f, 2.0f));
                const auto pulseB = std::exp (-std::pow ((age - 0.034f) * 34.0f, 2.0f));
                const auto pulseC = std::exp (-std::pow ((age - 0.072f) * 30.0f, 2.0f));
                const auto tail = std::exp (-age * 7.6f);
                output = noise * ((0.82f * pulseA) + (0.78f * pulseB) + (0.66f * pulseC) + (0.4f * tail));
                break;
            }
            case DrumVoiceKind::closedHat:
            case DrumVoiceKind::openHat:
            {
                duration = kind == DrumVoiceKind::closedHat ? 0.16f : 0.72f;
                const auto metallic =
                    advanceSine (voice.phase, scaledHz (4180.0f))
                    + advanceSine (voice.fmPhase, scaledHz (6450.0f))
                    + advanceSine (voice.auxPhase, scaledHz (8630.0f))
                    + advanceSine (voice.syncPhase, scaledHz (10940.0f));
                const auto decayWeight = juce::jmap (voiceDecayScale, 1.18f, 0.74f);
                const auto env = std::exp (-age * (kind == DrumVoiceKind::closedHat ? 34.0f : 10.5f) / decayWeight);
                const auto airy = noise * std::exp (-age * (kind == DrumVoiceKind::closedHat ? 42.0f : 12.5f) / decayWeight);
                output = (metallic * 0.13f + airy * 0.78f) * env;
                break;
            }
            case DrumVoiceKind::lowTom:
            case DrumVoiceKind::midTom:
            case DrumVoiceKind::highTom:
            {
                const auto basePitch = kind == DrumVoiceKind::lowTom ? 98.0f
                                       : kind == DrumVoiceKind::midTom ? 146.0f
                                                                       : 198.0f;
                duration = kind == DrumVoiceKind::lowTom ? 1.0f
                           : kind == DrumVoiceKind::midTom ? 0.86f
                                                           : 0.7f;
                const auto pitch = scaledHz (juce::jlimit (72.0f, 250.0f, basePitch + (voice.midiNote - 45) * 1.6f));
                const auto sweep = 1.0f + 0.42f * std::exp (-age * 5.4f);
                const auto fundamental = advanceSine (voice.auxPhase, pitch * sweep);
                const auto overtone = advanceSine (voice.syncPhase, (pitch * 1.49f) * (0.95f + std::exp (-age * 4.6f) * 0.1f));
                output = (fundamental * 0.94f * std::exp (-age * 3.4f)) + (overtone * 0.18f * std::exp (-age * 4.1f));
                break;
            }
            case DrumVoiceKind::crash:
            {
                duration = 1.28f;
                const auto cluster =
                    advanceSine (voice.phase, scaledHz (2890.0f))
                    + advanceSine (voice.fmPhase, scaledHz (4310.0f))
                    + advanceSine (voice.auxPhase, scaledHz (6120.0f))
                    + advanceSine (voice.syncPhase, scaledHz (9150.0f));
                const auto wash = noise * (0.86f + brightness * 0.08f);
                output = (cluster * 0.11f + wash * 0.82f) * std::exp (-age * 2.9f);
                output += noise * 0.08f * std::exp (-age * 10.0f);
                break;
            }
            case DrumVoiceKind::ride:
            {
                duration = 1.85f;
                const auto bell = advanceSine (voice.phase, scaledHz (612.0f));
                const auto metallic =
                    advanceSine (voice.fmPhase, scaledHz (3020.0f))
                    + advanceSine (voice.auxPhase, scaledHz (4680.0f))
                    + advanceSine (voice.syncPhase, scaledHz (7010.0f));
                output = (bell * 0.34f * std::exp (-age * 2.1f)) + ((metallic * 0.16f) + (noise * 0.22f)) * std::exp (-age * 2.7f);
                break;
            }
            case DrumVoiceKind::cowbell:
            {
                duration = 0.42f;
                const auto bellA = advanceSquare (voice.phase, scaledHz (541.0f));
                const auto bellB = advanceSquare (voice.fmPhase, scaledHz (811.0f));
                const auto env = std::exp (-age * 8.8f);
                output = ((bellA * 0.46f) + (bellB * 0.34f)) * env;
                break;
            }
            case DrumVoiceKind::clave:
            {
                duration = 0.14f;
                const auto body = advanceSine (voice.phase, scaledHz (2470.0f)) * std::exp (-age * 28.0f);
                const auto click = noise * std::exp (-age * 96.0f);
                output = body + (click * 0.05f);
                break;
            }
            case DrumVoiceKind::maraca:
            {
                duration = 0.18f;
                const auto shaker = noise * std::exp (-age * 20.0f);
                const auto grain = advanceSine (voice.phase, scaledHz (5200.0f)) * 0.08f * std::exp (-age * 26.0f);
                output = shaker * 0.82f + grain;
                break;
            }
            case DrumVoiceKind::perc:
            default:
            {
                duration = 0.38f;
                const auto squareA = advanceSquare (voice.phase, scaledHz (540.0f));
                const auto squareB = advanceSquare (voice.fmPhase, scaledHz (846.0f));
                output = (squareA * 0.42f + squareB * 0.34f) * std::exp (-age * 9.4f);
                output += noise * 0.08f * std::exp (-age * 20.0f);
                break;
            }
        }
    }
    else
    {
        switch (kind)
        {
            case DrumVoiceKind::kick:
            {
                duration = 1.0f;
                const auto pitch = scaledHz (46.0f + (126.0f + (punch * 40.0f)) * std::exp (-age * (10.5f + kickAttack * 4.8f)));
                voice.auxPhase = wrapCycle (voice.auxPhase + pitch * dt);
                const auto tone = std::sin (twoPi * voice.auxPhase) * std::exp (-age * (4.7f + ring * 1.3f));
                const auto thump = std::sin (twoPi * wrapCycle (voice.auxPhase * 0.5f)) * 0.22f * std::exp (-age * 3.6f);
                const auto click = noise * (0.13f + punch * 0.11f + kickAttack * 0.07f) * std::exp (-age * 85.0f);
                output = tone + thump + click;
                break;
            }
            case DrumVoiceKind::snare:
            {
                duration = 0.48f;
                const auto toneScale = juce::jmap (snareTone, 0.82f, 1.22f);
                const auto body = ((advanceSine (voice.phase, scaledHz (186.0f * toneScale)) * 0.56f)
                                   + (advanceSine (voice.fmPhase, scaledHz (329.0f * toneScale)) * 0.31f)) * std::exp (-age * (10.6f - snareTone * 2.2f));
                const auto sizzle = noise * std::exp (-age * (17.0f - brightness * 4.0f - snareSnappy * 3.5f));
                output = (body * juce::jmap (snareTone, 0.68f, 0.52f)) + (sizzle * juce::jmap (snareSnappy, 0.66f, 1.02f));
                break;
            }
            case DrumVoiceKind::rim:
            {
                duration = 0.11f;
                const auto crack = (advanceSine (voice.phase, scaledHz (1825.0f)) * 0.46f) + (advanceSine (voice.fmPhase, scaledHz (2510.0f)) * 0.26f);
                const auto click = noise * std::exp (-age * 92.0f);
                output = (crack * std::exp (-age * 30.0f)) + (click * 0.08f);
                break;
            }
            case DrumVoiceKind::clap:
            {
                duration = 0.36f;
                const auto pulseA = std::exp (-std::pow ((age - 0.00f) * 44.0f, 2.0f));
                const auto pulseB = std::exp (-std::pow ((age - 0.032f) * 42.0f, 2.0f));
                const auto pulseC = std::exp (-std::pow ((age - 0.068f) * 36.0f, 2.0f));
                const auto tail = std::exp (-age * 9.4f);
                output = noise * ((0.86f * pulseA) + (0.74f * pulseB) + (0.58f * pulseC) + (0.32f * tail));
                break;
            }
            case DrumVoiceKind::closedHat:
            case DrumVoiceKind::openHat:
            {
                duration = kind == DrumVoiceKind::closedHat ? 0.13f : 0.56f;
                const auto metallic =
                    advanceSine (voice.phase, scaledHz (4620.0f))
                    + advanceSine (voice.fmPhase, scaledHz (6840.0f))
                    + advanceSine (voice.auxPhase, scaledHz (9470.0f))
                    + advanceSine (voice.syncPhase, scaledHz (12030.0f));
                const auto body = metallic * 0.1f;
                const auto air = noise * (0.74f + brightness * 0.14f);
                const auto decayWeight = juce::jmap (voiceDecayScale, 1.18f, 0.74f);
                const auto env = std::exp (-age * (kind == DrumVoiceKind::closedHat ? 44.0f : 12.8f) / decayWeight);
                output = (body + air) * env;
                break;
            }
            case DrumVoiceKind::lowTom:
            case DrumVoiceKind::midTom:
            case DrumVoiceKind::highTom:
            {
                const auto basePitch = kind == DrumVoiceKind::lowTom ? 112.0f
                                       : kind == DrumVoiceKind::midTom ? 162.0f
                                                                       : 222.0f;
                duration = kind == DrumVoiceKind::lowTom ? 0.82f
                           : kind == DrumVoiceKind::midTom ? 0.66f
                                                           : 0.5f;
                const auto pitch = scaledHz (juce::jlimit (90.0f, 280.0f, basePitch + (voice.midiNote - 45) * 1.8f));
                const auto sweep = 0.84f + 0.31f * std::exp (-age * 6.2f);
                const auto ringTone = advanceSine (voice.auxPhase, pitch * sweep) * std::exp (-age * 5.1f);
                const auto overtone = advanceSine (voice.syncPhase, pitch * 1.52f) * 0.18f * std::exp (-age * 7.2f);
                output = ringTone + overtone + noise * 0.05f * std::exp (-age * 24.0f);
                break;
            }
            case DrumVoiceKind::crash:
            {
                duration = 1.14f;
                const auto metallic =
                    advanceSine (voice.phase, scaledHz (3420.0f))
                    + advanceSine (voice.fmPhase, scaledHz (5180.0f))
                    + advanceSine (voice.auxPhase, scaledHz (7760.0f))
                    + advanceSine (voice.syncPhase, scaledHz (10520.0f));
                const auto air = noise * (0.82f + brightness * 0.12f);
                output = (metallic * 0.12f + air * 0.78f) * std::exp (-age * 3.8f);
                break;
            }
            case DrumVoiceKind::ride:
            {
                duration = 1.72f;
                const auto bell = advanceSine (voice.phase, scaledHz (680.0f));
                const auto metallic =
                    advanceSine (voice.fmPhase, scaledHz (3510.0f))
                    + advanceSine (voice.auxPhase, scaledHz (5630.0f))
                    + advanceSine (voice.syncPhase, scaledHz (8240.0f));
                output = (bell * 0.32f * std::exp (-age * 2.4f)) + ((metallic * 0.14f) + (noise * 0.18f)) * std::exp (-age * 3.0f);
                break;
            }
            case DrumVoiceKind::cowbell:
            {
                duration = 0.34f;
                const auto bellA = advanceSquare (voice.phase, scaledHz (587.0f));
                const auto bellB = advanceSquare (voice.fmPhase, scaledHz (845.0f));
                const auto env = std::exp (-age * 10.5f);
                output = ((bellA * 0.4f) + (bellB * 0.28f)) * env;
                break;
            }
            case DrumVoiceKind::clave:
            {
                duration = 0.12f;
                const auto body = advanceSine (voice.phase, scaledHz (2860.0f)) * std::exp (-age * 36.0f);
                const auto click = noise * std::exp (-age * 120.0f);
                output = body + (click * 0.04f);
                break;
            }
            case DrumVoiceKind::maraca:
            {
                duration = 0.16f;
                const auto shaker = noise * std::exp (-age * 24.0f);
                const auto grit = advanceSine (voice.phase, scaledHz (6100.0f)) * 0.05f * std::exp (-age * 28.0f);
                output = shaker * 0.88f + grit;
                break;
            }
            case DrumVoiceKind::perc:
            default:
            {
                duration = 0.28f;
                const auto metallic = (advanceSine (voice.phase, scaledHz (460.0f)) * 0.52f) + (advanceSine (voice.fmPhase, scaledHz (744.0f)) * 0.31f);
                const auto chop = advanceSquare (voice.syncPhase, scaledHz (1220.0f));
                output = (metallic + chop * 0.16f) * std::exp (-age * 13.0f);
                output += noise * 0.11f * std::exp (-age * 26.0f);
                break;
            }
        }
    }

    const auto transientDrive = kind == DrumVoiceKind::kick ? kickAttack : attack;
    duration *= decayScale * voiceDecayScale;
    output *= std::exp (-age * juce::jmap (decayMacro, 10.5f, 1.15f) / voiceDecayScale);
    output += noise * drumTransientWeight (kind) * (transientDrive * 0.45f + punch * 0.12f) * std::exp (-age * 120.0f);
    output += noise * drumNoiseWeight (kind) * noiseMacro * std::exp (-age * juce::jmap (brightness, 30.0f, 12.0f));

    const auto toneCoeff = juce::jmap (brightness, 0.035f, 0.22f);
    const auto body = smoothTowards (output, toneCoeff, voice.colourState);
    const auto edge = output - body;
    output = (body * juce::jmap (brightness, 1.2f, 0.8f)) + (edge * juce::jmap (brightness, 0.3f, 1.7f));
    output = softSaturate (output * (1.08f + punch * 0.26f + noiseMacro * 0.08f)) * (buildFlavor() == InstrumentFlavor::drum808 ? 0.94f : 0.92f);

    voice.noteAge += dt;
    if (voice.noteAge >= duration)
        voice.active = false;

    return output * voice.velocity * renderParams.drumVoiceLevels[voiceIndex] * renderParams.drumMasterLevel;
}

float AdvancedVSTiAudioProcessor::renderExternalPadVoiceSample (VoiceState& voice)
{
    if (! voice.active)
        return 0.0f;

    const auto& sampleData = voice.externalSample;
    const auto totalSamples = sampleData ? sampleData->audio.getNumSamples() : 0;
    const bool hasSample = voice.externalSamplePosition < static_cast<double> (totalSamples);
    const auto synthesising = [&] {
       #if AIMS_INSTRUMENT_FLAVOR == 10
        if (voice.resonator.mix > 0.f && voice.resonator.remaining) return true;
       #endif
        return (voice.kick.mix > 0.f && voice.kick.remaining) ||
               (voice.percussion.mix > 0.f && voice.percussion.remaining);
    };
    if (voice.externalPadIndex < 0 || (! hasSample && ! synthesising()))
    {
        voice.active = false;
        return 0.0f;
    }
    float output = 0.f;
    if (hasSample && voice.kick.mix < 1.f && voice.percussion.mix < 1.f)
    {
        const auto indexA = juce::jlimit (0, totalSamples - 1, static_cast<int> (voice.externalSamplePosition));
        const auto indexB = juce::jmin (totalSamples - 1, indexA + 1);
        const auto alpha = static_cast<float> (voice.externalSamplePosition - static_cast<double> (indexA));
        const auto sampleA = sampleData->audio.getSample (0, indexA);
        const auto sampleB = sampleData->audio.getSample (0, indexB);
        output = juce::jmap (alpha, sampleA, sampleB);
        if (voice.padFilter >= 0)
        {
            const auto* src = sampleData->audio.getReadPointer (0);
            const auto& kernel = padCatalogue->kernels[(size_t) voice.padFilter][(size_t) juce::roundToInt (alpha * 64.0f)];
            const int left = indexA - 11;
            const int first = juce::jmax (0, -left), last = juce::jmin (24, totalSamples - left);
            output = 0.0f;
            for (int i = first; i < last; ++i)
                output += kernel.taps[i] * src[left + i];
        }
    }
    if (voice.kick.mix > 0.f)
        output = voice.kick.process (output);
    if (voice.percussion.mix > 0.f)
        output = voice.percussion.process (output);
   #if AIMS_INSTRUMENT_FLAVOR == 10
    if (voice.resonator.mix > 0.f)
        output = voice.resonator.process (output);
   #endif
    const auto padIndex = juce::jlimit (0, vecPadCount - 1, voice.externalPadIndex);
    const auto sustainTime = juce::jmax (0.0f, renderParams.externalPadSustainTimes[static_cast<size_t> (padIndex)]);
    const auto releaseTime = juce::jmax (0.0f, renderParams.externalPadReleaseTimes[static_cast<size_t> (padIndex)]);
    auto envelope = 1.0f;

    if (releaseTime <= 0.0f)
    {
        if (voice.noteAge > sustainTime)
        {
            voice.active = false;
            return 0.0f;
        }
    }
    else if (voice.noteAge > sustainTime)
    {
        const auto progress = juce::jlimit (0.0f, 1.0f, (voice.noteAge - sustainTime) / releaseTime);
        envelope = renderParams.logEnv ? renderParams.contour.tail (progress) : 1.0f - progress;
        if (envelope <= 0.0f)
        {
            voice.active = false;
            return 0.0f;
        }
    }

    if (voice.padAttackPhase < 1.0f)
    {
        envelope *= renderParams.logEnv ? renderParams.contour.attack (voice.padAttackPhase) : voice.padAttackPhase;
        voice.padAttackPhase += voice.padAttackRate;
    }
    voice.externalSamplePosition += voice.padStep;
    voice.noteAge += 1.0f / static_cast<float> (currentSampleRate);
    if ((voice.externalSamplePosition >= static_cast<double> (totalSamples) || voice.kick.mix >= 1.f
         || voice.percussion.mix >= 1.f) && ! synthesising())
        voice.active = false;
    if (releaseTime <= 0.0f)
    {
        if (voice.noteAge > sustainTime)
            voice.active = false;
    }
    else if (voice.noteAge > (sustainTime + releaseTime))
    {
        voice.active = false;
    }

    const auto padLevel = renderParams.externalPadLevels[static_cast<size_t> (padIndex)];
    return output * envelope * voice.velocity * padLevel * renderParams.drumMasterLevel;
}

float AdvancedVSTiAudioProcessor::renderInstrumentMultisampleVoice (VoiceState& voice, float soundingMidiNote)
{
    if (voice.externalSample == nullptr || voice.externalSample->audio.getNumSamples() <= 0)
        return 0.0f;

    const auto totalSamples = voice.externalSample->audio.getNumSamples();
    if (! voice.externalSampleLoopEnabled && voice.externalSamplePosition >= static_cast<double> (totalSamples))
    {
        voice.active = false;
        return 0.0f;
    }

    if (voice.externalSampleLoopEnabled && voice.externalSamplePosition >= static_cast<double> (voice.externalSampleLoopEnd))
    {
        const auto loopLength = juce::jmax (1, voice.externalSampleLoopEnd - voice.externalSampleLoopStart);
        while (voice.externalSamplePosition >= static_cast<double> (voice.externalSampleLoopEnd))
            voice.externalSamplePosition -= static_cast<double> (loopLength);
    }

    auto interpolatedSampleAt = [&voice, totalSamples] (double position) -> float
    {
        const auto indexA = juce::jlimit (0, totalSamples - 1, static_cast<int> (position));
        const auto indexB = juce::jmin (totalSamples - 1, indexA + 1);
        const auto alpha = static_cast<float> (position - static_cast<double> (indexA));
        const auto sampleA = voice.externalSample->audio.getSample (0, indexA);
        const auto sampleB = voice.externalSample->audio.getSample (0, indexB);
        return juce::jmap (alpha, sampleA, sampleB);
    };

    auto output = interpolatedSampleAt (voice.externalSamplePosition);

    if (voice.externalSampleLoopEnabled)
    {
        const auto loopLength = juce::jmax (1, voice.externalSampleLoopEnd - voice.externalSampleLoopStart);
        const auto crossfadeSamples = juce::jlimit (8, 128, loopLength / 4);
        const auto distanceToLoopEnd = static_cast<double> (voice.externalSampleLoopEnd) - voice.externalSamplePosition;

        if (crossfadeSamples > 0 && distanceToLoopEnd <= static_cast<double> (crossfadeSamples))
        {
            const auto wrappedPosition = static_cast<double> (voice.externalSampleLoopStart)
                                         + (static_cast<double> (crossfadeSamples) - distanceToLoopEnd);
            const auto headSample = interpolatedSampleAt (wrappedPosition);
            const auto blend = juce::jlimit (0.0f,
                                             1.0f,
                                             static_cast<float> (1.0 - (distanceToLoopEnd / static_cast<double> (crossfadeSamples))));
            output = juce::jmap (blend, output, headSample);
        }
    }
    else
    {
        const auto tailFadeSamples = juce::jlimit (16, 192, totalSamples / 32);
        const auto samplesRemaining = static_cast<double> (totalSamples) - voice.externalSamplePosition;
        if (samplesRemaining <= static_cast<double> (tailFadeSamples))
            output *= juce::jlimit (0.0f, 1.0f, static_cast<float> (samplesRemaining / static_cast<double> (tailFadeSamples)));
    }

    const auto pitchRatio = std::pow (2.0,
                                      (static_cast<double> ((soundingMidiNote + voice.externalSampleTuneSemitones)
                                                            - static_cast<float> (voice.externalSampleRootMidi)))
                                          / 12.0);
    const auto increment = juce::jlimit (0.125,
                                         8.0,
                                         (voice.externalSample->sampleRate / juce::jmax (1.0, currentSampleRate)) * pitchRatio);

    voice.externalSamplePosition += increment;
    if (voice.externalSampleLoopEnabled && voice.externalSamplePosition >= static_cast<double> (voice.externalSampleLoopEnd))
    {
        const auto loopLength = juce::jmax (1, voice.externalSampleLoopEnd - voice.externalSampleLoopStart);
        while (voice.externalSamplePosition >= static_cast<double> (voice.externalSampleLoopEnd))
            voice.externalSamplePosition -= static_cast<double> (loopLength);
    }
    else if (voice.externalSamplePosition >= static_cast<double> (totalSamples))
        voice.active = false;

    return output * voice.externalSampleGain;
}

float AdvancedVSTiAudioProcessor::renderVoiceSample (VoiceState& voice, SampleModulationSums& sampleModSums)
{
    if (! voice.active)
        return 0.0f;

    if constexpr (buildFlavor() == InstrumentFlavor::vec1DrumPad)
        return renderExternalPadVoiceSample (voice);

    if constexpr (isSynthDrumFlavor())
        return renderDrumVoiceSample (voice);

    const auto& params = renderParams;

    const auto lfoPhaseFor = [&] (int index) -> float
    {
        switch (index)
        {
            case 1: return params.lfo2EnvMode ? std::fmod (params.lfo2Rate * voice.noteAge, 1.0f) : lfo2Phase;
            case 2: return params.lfo3EnvMode ? std::fmod (params.rhythmGateRate * voice.noteAge, 1.0f) : lfo3Phase;
            default: return params.lfo1EnvMode ? std::fmod (params.lfo1Rate * voice.noteAge, 1.0f) : lfo1Phase;
        }
    };

    const auto ampInput = voice.ampEnv.getNextSample();
    const auto filterInput = voice.filterEnv.getNextSample();
    if (voice.ampEnv.isLog())
    {
        voice.shapedAmp = ampInput;
        voice.shapedFilter = filterInput;
        voice.lastAmpInput = voice.lastFilterInput = -1.0f;
    }
    else
    {
        const bool curveChanged = voice.lastCurve != params.envCurve;
        if (curveChanged || voice.lastAmpInput != ampInput)
        {
            voice.lastAmpInput = ampInput;
            voice.shapedAmp = MusicalContour::classic (ampInput, params.envCurve);
        }
        if (curveChanged || voice.lastFilterInput != filterInput)
        {
            voice.lastFilterInput = filterInput;
            voice.shapedFilter = MusicalContour::classic (filterInput, params.envCurve);
        }
        voice.lastCurve = params.envCurve;
    }
    const auto ampEnv = voice.shapedAmp;
    const auto filtEnv = voice.shapedFilter;

    struct VoiceModulation
    {
        float osc1Pitch = 0.0f;
        float osc23Pitch = 0.0f;
        float pulseWidth = 0.0f;
        float shape = 0.0f;
        float fmAmount = 0.0f;
        float detune = 0.0f;
        float syncAmount = 0.0f;
        float gateLength = 0.0f;
        float filterGain = 0.0f;
        float ampLevel = 0.0f;
        float oscVolume = 0.0f;
        float subOscVolume = 0.0f;
        float noiseVolume = 0.0f;
        float osc2Mix = 0.0f;
        float ringModAmount = 0.0f;
    } voiceMod;

    auto applyMatrixDestination = [&] (int destination, float value)
    {
        switch (static_cast<MatrixDestination> (destination))
        {
            case MatrixDestination::osc1Pitch: voiceMod.osc1Pitch += value * 24.0f; break;
            case MatrixDestination::osc23Pitch: voiceMod.osc23Pitch += value * 24.0f; break;
            case MatrixDestination::pulseWidth: voiceMod.pulseWidth += value * 0.35f; break;
            case MatrixDestination::resonance: sampleModSums.resonance += value * 0.8f; break;
            case MatrixDestination::filterGain: voiceMod.filterGain += value * 0.9f; break;
            case MatrixDestination::cutoff1: sampleModSums.cutoff1 += value * 6000.0f; break;
            case MatrixDestination::cutoff2: sampleModSums.cutoff2 += value * 6000.0f; break;
            case MatrixDestination::shape: voiceMod.shape += value * 0.4f; break;
            case MatrixDestination::fmAmount: voiceMod.fmAmount += value * 800.0f; break;
            case MatrixDestination::panorama: sampleModSums.panorama += value * 0.9f; break;
            case MatrixDestination::ampLevel: voiceMod.ampLevel += value * 0.85f; break;
            case MatrixDestination::filterBalance: sampleModSums.filterBalance += value * 0.75f; break;
            case MatrixDestination::oscVolume: voiceMod.oscVolume += value * 0.8f; break;
            case MatrixDestination::subOscVolume: voiceMod.subOscVolume += value * 0.6f; break;
            case MatrixDestination::noiseVolume: voiceMod.noiseVolume += value * 0.45f; break;
            case MatrixDestination::fxMix: sampleModSums.fxMix += value * 0.5f; break;
            case MatrixDestination::fxIntensity: sampleModSums.fxIntensity += value * 0.5f; break;
            case MatrixDestination::delaySend: sampleModSums.delaySend += value * 0.5f; break;
            case MatrixDestination::delayTime: sampleModSums.delayTime += value * 0.15f; break;
            case MatrixDestination::delayFeedback: sampleModSums.delayFeedback += value * 0.35f; break;
            case MatrixDestination::reverbMix: sampleModSums.reverbMix += value * 0.45f; break;
            case MatrixDestination::reverbTime: sampleModSums.reverbTime += value * 0.3f; break;
            case MatrixDestination::lowEqGain: sampleModSums.lowEqGain += value * 10.0f; break;
            case MatrixDestination::midEqGain: sampleModSums.midEqGain += value * 10.0f; break;
            case MatrixDestination::highEqGain: sampleModSums.highEqGain += value * 10.0f; break;
            case MatrixDestination::reverbDamping: sampleModSums.reverbDamping += value * 0.35f; break;
            case MatrixDestination::lowEqFreq: sampleModSums.lowEqFreq += value * 280.0f; break;
            case MatrixDestination::lowEqQ: sampleModSums.lowEqQ += value * 0.28f; break;
            case MatrixDestination::midEqFreq: sampleModSums.midEqFreq += value * 1200.0f; break;
            case MatrixDestination::midEqQ: sampleModSums.midEqQ += value * 0.8f; break;
            case MatrixDestination::highEqFreq: sampleModSums.highEqFreq += value * 2400.0f; break;
            case MatrixDestination::highEqQ: sampleModSums.highEqQ += value * 0.22f; break;
            case MatrixDestination::masterLevel: sampleModSums.masterLevel += value * 0.28f; break;
            case MatrixDestination::detune: voiceMod.detune += value * 0.08f; break;
            case MatrixDestination::syncAmount: voiceMod.syncAmount += value * 0.45f; break;
            case MatrixDestination::gateLength: voiceMod.gateLength += value * 1.2f; break;
            case MatrixDestination::filterEnvAmount: sampleModSums.filterEnvAmount += value * 0.4f; break;
            case MatrixDestination::osc2Mix: voiceMod.osc2Mix += value * 0.45f; break;
            case MatrixDestination::ringModAmount: voiceMod.ringModAmount += value * 0.4f; break;
            case MatrixDestination::assign:
            case MatrixDestination::off:
            default:
                break;
        }
    };

    if constexpr (buildFlavor() == InstrumentFlavor::advanced)
    {
        const auto lfo1ValueNow = params.lfo1Enabled ? lfoValue (params.lfo1Shape, lfoPhaseFor (0)) : 0.0f;
        const auto lfo2ValueNow = params.lfo2Enabled ? lfoValue (params.lfo2Shape, lfoPhaseFor (1)) : 0.0f;
        const auto lfo3ValueNow = params.lfo3Enabled ? lfoValue (params.lfo3Shape, lfoPhaseFor (2)) : 0.0f;

        auto applyLfoDestination = [&] (int destination, int assignDestination, float value)
        {
            switch (destination)
            {
                case 0: applyMatrixDestination (static_cast<int> (MatrixDestination::osc1Pitch), value); break;
                case 1: applyMatrixDestination (static_cast<int> (MatrixDestination::osc23Pitch), value); break;
                case 2: applyMatrixDestination (static_cast<int> (MatrixDestination::pulseWidth), value); break;
                case 3: applyMatrixDestination (static_cast<int> (MatrixDestination::resonance), value); break;
                case 4: applyMatrixDestination (static_cast<int> (MatrixDestination::filterGain), value); break;
                case 5: applyMatrixDestination (static_cast<int> (MatrixDestination::cutoff1), value); break;
                case 6: applyMatrixDestination (static_cast<int> (MatrixDestination::cutoff2), value); break;
                case 7: applyMatrixDestination (static_cast<int> (MatrixDestination::shape), value); break;
                case 8: applyMatrixDestination (static_cast<int> (MatrixDestination::fmAmount), value); break;
                case 9: applyMatrixDestination (static_cast<int> (MatrixDestination::panorama), value); break;
                case 10: applyMatrixDestination (assignDestination, value); break;
                default: break;
            }
        };

        applyLfoDestination (params.lfo1Destination, params.lfo1AssignDestination, lfo1ValueNow * params.lfo1Amount);
        applyLfoDestination (params.lfo2Destination, params.lfo2AssignDestination, lfo2ValueNow * params.lfo2Amount);
        applyLfoDestination (params.lfo3Destination, params.lfo3AssignDestination, lfo3ValueNow * params.lfo3Amount);

        auto sourceValueForMatrix = [&] (int source) -> float
        {
            switch (static_cast<MatrixSource> (source))
            {
                case MatrixSource::lfo1: return lfo1ValueNow;
                case MatrixSource::lfo2: return lfo2ValueNow;
                case MatrixSource::lfo3: return lfo3ValueNow;
                case MatrixSource::filterEnv: return filtEnv;
                case MatrixSource::ampEnv: return ampEnv;
                case MatrixSource::velocity: return voice.velocity;
                case MatrixSource::note: return juce::jmap (static_cast<float> (voice.midiNote), 24.0f, 96.0f, -1.0f, 1.0f);
                case MatrixSource::random:
                {
                    const auto randomPhase = std::sin ((static_cast<float> (voice.midiNote) * 17.31f) + (voice.noteAge * 13.7f));
                    return juce::jlimit (-1.0f, 1.0f, randomPhase);
                }
                case MatrixSource::off:
                default:
                    return 0.0f;
            }
        };

        for (const auto& slot : params.modulationMatrix)
        {
            const auto sourceValue = sourceValueForMatrix (slot.source);
            if (std::abs (sourceValue) < 0.00001f)
                continue;

            for (const auto& target : slot.targets)
            {
                if (std::abs (target.amount) < 0.00001f)
                    continue;
                applyMatrixDestination (target.destination, sourceValue * target.amount);
            }
        }
    }
    else
    {
        if (params.lfo1Enabled && std::abs (params.lfo1Amount) > 0.00001f)
        {
            const auto lfo1ValueNow = lfoValue (params.lfo1Shape, lfoPhaseFor (0));
            applyMatrixDestination (static_cast<int> (MatrixDestination::osc1Pitch), lfo1ValueNow * params.lfo1Amount);
        }

        if (params.lfo2Enabled && std::abs (params.lfo2Amount) > 0.00001f)
        {
            const auto lfo2ValueNow = lfoValue (params.lfo2Shape, lfoPhaseFor (1));
            applyMatrixDestination (static_cast<int> (MatrixDestination::cutoff1), lfo2ValueNow * params.lfo2Amount);
        }

        if (params.lfo3Enabled && std::abs (params.lfo3Amount) > 0.00001f)
        {
            const auto lfo3ValueNow = lfoValue (params.lfo3Shape, lfoPhaseFor (2));
            applyMatrixDestination (static_cast<int> (MatrixDestination::ampLevel), lfo3ValueNow * params.lfo3Amount);
        }
    }

    if (voice.glideRemaining > 0)
        voice.currentMidiNote = voice.targetMidiNote - voice.glideStep * static_cast<float> (--voice.glideRemaining);
    else if (params.glideMode == 3 && params.vintageGlideCoefficient > 0.0f)
        voice.currentMidiNote += (voice.targetMidiNote - voice.currentMidiNote) * params.vintageGlideCoefficient;
    else
        voice.currentMidiNote = voice.targetMidiNote;
    auto soundingMidiNote = voice.currentMidiNote + pitchNow;
    const auto vibratoTime = static_cast<float> (voice.vibratoAge) / static_cast<float> (currentSampleRate);
    if (vibratoTime < 5.0f) ++voice.vibratoAge;
    if (depthNow > 0.0f && vibratoTime >= params.vibratoDelay)
    {
        const float wet = params.vibratoFadeRate > 0.0f
            ? juce::jmin (1.0f, (vibratoTime - params.vibratoDelay) * params.vibratoFadeRate) : 1.0f;
        soundingMidiNote += depthNow * wet * std::sin (twoPi * voice.vibratoPhase);
        voice.vibratoPhase = wrapCycle (voice.vibratoPhase + params.vibratoStep);
    }
    float multisamplePitchSemitones = voiceMod.osc1Pitch;
    if constexpr (buildFlavor() == InstrumentFlavor::saxophone)
    {
        const auto tenorBank = params.sampleBank == 1;
        const auto bariBank = params.sampleBank == 2;
        const auto jazzBank = params.sampleBank == 3;
        const auto vibratoMacro = std::sqrt (juce::jlimit (0.0f, 1.0f, params.lfo1Pitch / 24.0f));
        const auto vibratoRate = jazzBank ? 5.6f : (bariBank ? 4.5f : (tenorBank ? 4.9f : 5.2f));
        const auto vibratoRamp = std::pow (juce::jlimit (0.0f,
                                                         1.0f,
                                                         (voice.noteAge - (jazzBank ? 0.04f : 0.08f))
                                                             / (tenorBank ? 0.28f : 0.24f)),
                                           1.2f);
        const auto vibratoPhase = std::fmod (voice.auxPhase + (voice.noteAge * vibratoRate), 1.0f);
        const auto sampleVibratoSemitones = std::sin (twoPi * vibratoPhase)
                                            * juce::jmap (vibratoMacro, 0.0f, 0.58f)
                                            * vibratoRamp;
        multisamplePitchSemitones = sampleVibratoSemitones + (voiceMod.osc1Pitch * 0.08f);
    }
    const auto multisampleMidiNote = juce::jlimit (0.0f, 127.0f, soundingMidiNote + multisamplePitchSemitones);

    if (voice.lastPitch != soundingMidiNote)
    {
        voice.pitchHz = midiToHzFloat (soundingMidiNote);
        voice.lastPitch = soundingMidiNote;
    }
    auto baseHz = voice.pitchHz;
    if (voiceMod.osc1Pitch != 0.0f)
        baseHz *= std::pow (2.0f, voiceMod.osc1Pitch / 12.0f);
    const auto useInstrumentMultisample = isAcousticFlavor()
                                          && voice.externalSample != nullptr;
    const auto releaseHint = juce::jlimit (0.0f, 1.0f, (0.6f - ampEnv) * 2.4f)
                             * juce::jlimit (0.0f, 1.0f, (voice.noteAge - 0.05f) * 6.0f);
    float s = 0.0f;

   #if AIMS_INSTRUMENT_FLAVOR == 7
    if (voice.session.source != nullptr)
    {
        s = voice.session.render (sessionBank, baseHz, voice.active);
    }
    else
   #endif
   #if AIMS_MODELLED_INSTRUMENT
   #if AIMS_INSTRUMENT_FLAVOR == 20
    voice.acoustic.sectionDepth = params.sectionDepth;
   #endif
    s = voice.acoustic.render (baseHz, 1.f / static_cast<float> (currentSampleRate), params.sampleBank,
                               voice.noteAge, voice.velocity, params.excite, params.shape, params.motion);
   #else
    if (useInstrumentMultisample)
    {
        voice.phase = std::fmod (voice.phase + (baseHz / static_cast<float> (currentSampleRate)), 1.0f);
        s = renderInstrumentMultisampleVoice (voice, multisampleMidiNote);
       #if defined(MUTAGEN_RECORDED_VOICES)
        if ((voice.recording.enabled
            #if AIMS_ADAGIO
              || params.adagio[0] > 0.f || params.adagio[12] > 0.f
            #endif
            ) && ! voice.active)
        {
            voice.active = true;
            s = 0.f;
        }
       #endif
        if (! voice.active)
            return 0.0f;
    }
    else
    {
        const auto fm = params.fmEnabled ? juce::jmax (0.0f, params.fmAmount + voiceMod.fmAmount) : 0.0f;
        const auto fmIndex = 0.28f * fm / (fm + 650.0f);
        const auto sync = params.syncEnabled ? juce::jlimit (0.0f, 4.0f, params.syncAmount + voiceMod.syncAmount) : 0.0f;
        const auto osc1Shape = juce::jlimit (0.05f, 0.95f, params.osc1PulseWidth + voiceMod.pulseWidth + voiceMod.shape);

        for (int i = 0; i < params.unisonVoices; ++i)
        {
            const auto spread = (static_cast<float> (i) - (params.unisonVoices - 1) * 0.5f)
                                * juce::jlimit (0.0f, 0.25f, params.detune + voiceMod.detune);
            const auto osc1Pitch = params.osc1Semitone + params.osc1Detune + spread;
            s += oscSampleForState (voice.unisonPhases[static_cast<size_t> (i)],
                                    voice.unisonSamplePositions[static_cast<size_t> (i)],
                                    baseHz * (voiceMod.detune == 0.0f ? params.ratios[(size_t) i] : std::pow (2.0f, osc1Pitch / 12.0f)),
                                    params.oscType, sync, fmIndex,
                                    osc1Shape, voice.sawBeatPhase[(size_t) i]);
        }

        s /= static_cast<float> (params.unisonVoices);
        // Keep derived harmonics at the nominal key, not the lowest detuned
        // member. The lower octave must run its own complete cycle.
        voice.phase = params.unisonVoices == 1 ? voice.unisonPhases[0]
            : wrapCycle (voice.phase + baseHz / static_cast<float> (currentSampleRate));
        voice.samplePos = voice.unisonSamplePositions[0];
    }
   #endif
    if constexpr (buildFlavor() != InstrumentFlavor::advanced && ! isDrumFlavor())
        voice.subPhase = wrapCycle (voice.subPhase + 0.5f * baseHz / static_cast<float> (currentSampleRate));

    if constexpr (buildFlavor() == InstrumentFlavor::bassSynth)
    {
        voice.auxPhase = wrapCycle (voice.auxPhase + (baseHz * 0.5f) / static_cast<float> (currentSampleRate));
        const auto sub = std::sin (twoPi * voice.auxPhase);
        const auto squareSub = voice.auxPhase < 0.5f ? 1.0f : -1.0f;
        s = (s * 0.76f) + (sub * 0.18f) + (squareSub * 0.08f);
        s = smoothTowards (s, params.oscTone, voice.toneState);
        s = softSaturate (s * 1.18f) * 0.9f;
    }
    else if constexpr (buildFlavor() == InstrumentFlavor::stringSynth)
    {
        voice.auxPhase = wrapCycle (voice.auxPhase + 0.12f / static_cast<float> (currentSampleRate));
        const auto driftA = std::sin (twoPi * voice.auxPhase) * 0.006f;
        const auto driftB = std::sin (twoPi * wrapCycle (voice.auxPhase + 0.31f)) * 0.008f;
        const auto ensembleA = std::sin (twoPi * wrapCycle (voice.phase + driftA));
        const auto ensembleB = std::sin (twoPi * std::fmod ((voice.phase * 1.004f) + driftB + 0.17f, 1.0f));
        s = (s * 0.74f) + (ensembleA * 0.14f) + (ensembleB * 0.12f);
        s = smoothTowards (s, params.oscTone, voice.toneState);
        s = softSaturate (s * 1.08f) * 0.9f;
    }
    else if constexpr (buildFlavor() == InstrumentFlavor::leadSynth)
    {
        voice.auxPhase = wrapCycle (voice.auxPhase + 4.6f / static_cast<float> (currentSampleRate));
        const auto vibrato = std::sin (twoPi * voice.auxPhase) * 0.006f;
        const auto octave = std::sin (twoPi * std::fmod ((voice.phase * 2.0f) + vibrato, 1.0f));
        const auto bite = std::exp (-voice.noteAge * 4.0f);
        s = (s * 0.82f) + (octave * 0.12f * bite);
        s = softSaturate (s * 1.2f) * 0.92f;
    }
    else if constexpr (buildFlavor() == InstrumentFlavor::padSynth)
    {
        voice.auxPhase = wrapCycle (voice.auxPhase + params.padMotion / static_cast<float> (currentSampleRate));
        const auto driftA = std::sin (twoPi * voice.auxPhase) * 0.007f;
        const auto driftB = std::sin (twoPi * wrapCycle (voice.auxPhase + 0.31f)) * 0.01f;
        const auto wideA = std::sin (twoPi * wrapCycle (voice.phase + driftA));
        const auto wideB = std::sin (twoPi * wrapCycle (voice.subPhase + driftB + 0.23f));
        s = (s * 0.72f) + (wideA * 0.12f) + (wideB * params.padBody);
        s = smoothTowards (s, params.padAir, voice.toneState);
        s = softSaturate (s * 1.04f) * 0.88f;
    }
    else if constexpr (buildFlavor() == InstrumentFlavor::pluckSynth)
    {
        const auto attackNoise = (random.nextFloat() * 2.0f - 1.0f) * 0.08f * std::exp (-voice.noteAge * 80.0f);
        const auto body = std::sin (twoPi * std::fmod ((voice.phase * 1.01f) + 0.13f, 1.0f)) * 0.12f * std::exp (-voice.noteAge * 2.8f);
        s = (s * 0.8f) + body + attackNoise;
        s = smoothTowards (s, params.oscTone, voice.toneState);
        s = softSaturate (s * 1.16f) * 0.9f;
    }
    else if constexpr (buildFlavor() == InstrumentFlavor::sampler)
    {
       #if AIMS_INSTRUMENT_FLAVOR == 7
        if (voice.session.source == nullptr)
        {
            const auto glue = smoothTowards (s, 0.09f, voice.toneState);
            const auto body = std::sin (twoPi * voice.subPhase) * 0.08f;
            s = (s * 0.88f) + (glue * 0.1f) + body;
            s = softSaturate (s * 1.08f) * 0.95f;
        }
       #endif
    }
    else if constexpr (buildFlavor() == InstrumentFlavor::piano)
    {
        voice.auxPhase = std::fmod (voice.auxPhase + (5.2f / static_cast<float> (currentSampleRate)), 1.0f);
        if (useInstrumentMultisample)
        {
            const auto body = std::sin (twoPi * std::fmod (voice.subPhase + (voice.auxPhase * 0.02f), 1.0f))
                              * (0.018f + voice.velocity * 0.01f) * std::exp (-voice.noteAge * 1.6f);
            const auto air = smoothTowards (s, 0.015f, voice.colourState) * 0.04f;
            s = smoothTowards ((s * 0.98f) + body + air, 0.02f, voice.toneState);
            s = softSaturate (s * (1.0f + voice.velocity * 0.04f)) * 0.985f;
        }
        else
        {
            const auto hammer = (random.nextFloat() * 2.0f - 1.0f) * 0.06f * std::exp (-voice.noteAge * 72.0f);
            const auto body = std::sin (twoPi * std::fmod (voice.subPhase + (voice.auxPhase * 0.03f), 1.0f))
                              * (0.08f + voice.velocity * 0.04f) * std::exp (-voice.noteAge * 1.9f);
            s = smoothTowards ((s * 0.9f) + body + hammer, 0.055f, voice.toneState);
            s = softSaturate (s * (1.04f + voice.velocity * 0.12f)) * 0.94f;
        }
    }
    else if constexpr (buildFlavor() == InstrumentFlavor::stringEnsemble)
    {
        const auto isLushBank = params.sampleBank == 1;
        const auto isPizzicatoBank = params.sampleBank == 2;
        const auto isCinematicBank = params.sampleBank == 3;
        const auto attackBlend = juce::jlimit (0.0f, 1.0f, voice.noteAge / (isPizzicatoBank ? 0.012f : (isCinematicBank ? 0.22f : 0.085f)));
        const auto vibratoRamp = isPizzicatoBank ? 0.0f
                                                 : std::pow (juce::jlimit (0.0f,
                                                                           1.0f,
                                                                           (voice.noteAge - (isLushBank ? 0.08f : 0.11f))
                                                                               / (isCinematicBank ? 0.6f : 0.34f)),
                                                             1.35f);
        voice.auxPhase = std::fmod (voice.auxPhase + ((isCinematicBank ? 3.8f : (isLushBank ? 4.1f : 4.6f))
                                                      / static_cast<float> (currentSampleRate)),
                                    1.0f);
        const auto vibrato = std::sin (twoPi * voice.auxPhase) * (0.0008f + voice.velocity * (isLushBank ? 0.0034f : 0.0026f)) * vibratoRamp;
        voice.colourState = smoothTowards ((random.nextFloat() * 2.0f - 1.0f) * (isPizzicatoBank ? 0.06f : 0.1f),
                                           isPizzicatoBank ? 0.08f : 0.04f,
                                           voice.colourState);
        const auto sectionA = std::sin (twoPi * std::fmod (voice.phase + vibrato, 1.0f));
        const auto sectionB = std::sin (twoPi * std::fmod ((voice.phase * 1.997f) - (vibrato * 0.35f) + 0.13f, 1.0f));
        const auto body = std::sin (twoPi * std::fmod ((voice.phase * 0.503f) + (voice.auxPhase * 0.021f), 1.0f))
                          * (isPizzicatoBank ? 0.09f : (isCinematicBank ? 0.14f : 0.11f));
        const auto rosin = voice.colourState * (isPizzicatoBank ? 0.05f : 0.09f) * std::exp (-voice.noteAge * (isPizzicatoBank ? 70.0f : 18.0f));
        const auto transient = (random.nextFloat() * 2.0f - 1.0f)
                               * (isPizzicatoBank ? (0.16f + voice.velocity * 0.08f) : 0.05f)
                               * std::exp (-voice.noteAge * (isPizzicatoBank ? 68.0f : 32.0f));
        const auto releaseBloom = releaseHint * (isCinematicBank ? 0.08f : 0.04f);
        if (useInstrumentMultisample)
        {
            const auto motion = isPizzicatoBank ? 0.0f : ((sectionA * 0.018f) + (sectionB * 0.012f));
            s = smoothTowards ((s * (isPizzicatoBank ? 0.96f : 0.985f))
                                   + motion
                                   + (body * (isPizzicatoBank ? 0.02f : 0.035f))
                                   + (rosin * 0.32f)
                                   + transient
                                   + releaseBloom,
                               isPizzicatoBank ? 0.05f : 0.02f,
                               voice.toneState);
            s = softSaturate (s * (1.0f + voice.velocity * 0.03f + (isLushBank ? 0.015f : 0.0f)))
                * (isPizzicatoBank ? 0.95f : 0.985f) * attackBlend;
        }
        else
        {
            s = smoothTowards ((s * (isPizzicatoBank ? 0.7f : 0.76f))
                                   + (sectionA * 0.12f)
                                   + (sectionB * 0.08f)
                                   + body
                                   + rosin
                                   + transient
                                   + releaseBloom,
                               isPizzicatoBank ? 0.09f : 0.03f,
                               voice.toneState);
            s = softSaturate (s * (1.02f + voice.velocity * 0.05f + (isLushBank ? 0.03f : 0.0f)))
                * (isPizzicatoBank ? 0.91f : 0.94f) * attackBlend;
        }
    }
    else if constexpr (buildFlavor() == InstrumentFlavor::violin)
    {
        const auto expressiveBank = params.sampleBank == 1;
        const auto sectionBank = params.sampleBank == 2;
        const auto rosinBank = params.sampleBank == 3;
        const auto attackBlend = juce::jlimit (0.0f, 1.0f, voice.noteAge / (sectionBank ? 0.11f : 0.07f));
        const auto vibratoRamp = std::pow (juce::jlimit (0.0f,
                                                         1.0f,
                                                         (voice.noteAge - (rosinBank ? 0.05f : 0.08f))
                                                             / (expressiveBank ? 0.18f : 0.28f)),
                                           1.3f);
        voice.auxPhase = std::fmod (voice.auxPhase + ((expressiveBank ? 6.0f : 5.4f) / static_cast<float> (currentSampleRate)), 1.0f);
        const auto vibrato = std::sin (twoPi * voice.auxPhase) * (0.0014f + voice.velocity * (expressiveBank ? 0.0052f : 0.0036f)) * vibratoRamp;
        const auto singing = std::sin (twoPi * std::fmod ((voice.phase * 2.01f) + vibrato, 1.0f)) * (expressiveBank ? 0.14f : 0.1f);
        const auto body = std::sin (twoPi * std::fmod (voice.subPhase + (voice.auxPhase * 0.02f), 1.0f)) * (sectionBank ? 0.11f : 0.08f);
        const auto releaseSigh = releaseHint * (0.03f + (sectionBank ? 0.02f : 0.0f));
        if (useInstrumentMultisample)
        {
            const auto textureTarget = std::sin (twoPi * std::fmod ((voice.auxPhase * 0.31f) + (voice.phase * 0.17f), 1.0f))
                                       * (rosinBank ? 0.018f : 0.011f);
            voice.colourState = smoothTowards (textureTarget,
                                               rosinBank ? 0.025f : 0.02f,
                                               voice.colourState);
            const auto bodyBlend = body * (sectionBank ? 0.012f : 0.009f);
            const auto bowTexture = voice.colourState * (0.55f + voice.velocity * 0.08f);
            s = smoothTowards ((s * 0.992f)
                                   + (singing * 0.008f)
                                   + bodyBlend
                                   + bowTexture
                                   + releaseSigh,
                               sectionBank ? 0.014f : 0.012f,
                               voice.toneState);
            s = softSaturate (s * (1.0f + (expressiveBank ? 0.01f : 0.0f))) * 0.992f * attackBlend;
        }
        else
        {
            voice.colourState = smoothTowards ((random.nextFloat() * 2.0f - 1.0f) * (rosinBank ? 0.16f : 0.11f),
                                               rosinBank ? 0.08f : 0.05f,
                                               voice.colourState);
            const auto bowNoise = voice.colourState * (0.1f + (rosinBank ? 0.07f : 0.0f)) * std::exp (-voice.noteAge * (rosinBank ? 20.0f : 10.0f));
            const auto scrape = (random.nextFloat() * 2.0f - 1.0f)
                                * (0.08f + voice.velocity * 0.06f + (rosinBank ? 0.05f : 0.0f))
                                * std::exp (-voice.noteAge * 42.0f);
            s = smoothTowards ((s * 0.8f) + singing + body + bowNoise + scrape + releaseSigh,
                               sectionBank ? 0.035f : 0.03f,
                               voice.toneState);
            s = softSaturate (s * (1.05f + (expressiveBank ? 0.04f : 0.0f))) * 0.93f * attackBlend;
        }
    }
    else if constexpr (buildFlavor() == InstrumentFlavor::flute)
    {
        const auto breathyBank = params.sampleBank == 1;
        const auto airyBank = params.sampleBank == 2;
        const auto warmBank = params.sampleBank == 3;
        const auto attackBlend = juce::jlimit (0.0f, 1.0f, voice.noteAge / (breathyBank ? 0.07f : 0.05f));
        const auto vibratoRamp = std::pow (juce::jlimit (0.0f,
                                                         1.0f,
                                                         (voice.noteAge - (airyBank ? 0.05f : 0.09f))
                                                             / (breathyBank ? 0.32f : 0.24f)),
                                           1.4f);
        voice.auxPhase = std::fmod (voice.auxPhase + ((airyBank ? 5.7f : (warmBank ? 4.8f : 5.2f)) / static_cast<float> (currentSampleRate)),
                                    1.0f);
        const auto vibrato = std::sin (twoPi * voice.auxPhase) * (0.0022f + voice.velocity * 0.0022f + (airyBank ? 0.0012f : 0.0f)) * vibratoRamp;
        voice.colourState = smoothTowards ((random.nextFloat() * 2.0f - 1.0f) * (airyBank ? 0.1f : 0.08f),
                                           warmBank ? 0.02f : 0.03f,
                                           voice.colourState);
        const auto air = voice.colourState * (breathyBank ? 0.22f : (airyBank ? 0.2f : 0.14f));
        const auto column = std::sin (twoPi * std::fmod ((voice.phase * 2.0f) + (vibrato * 0.5f), 1.0f)) * (warmBank ? 0.034f : 0.045f);
        const auto chiff = (random.nextFloat() * 2.0f - 1.0f)
                           * (airyBank ? 0.24f : (breathyBank ? 0.14f : 0.1f))
                           * std::exp (-voice.noteAge * (airyBank ? 52.0f : 38.0f));
        const auto warmth = std::sin (twoPi * std::fmod (voice.subPhase + 0.17f, 1.0f)) * (warmBank ? 0.08f : 0.04f);
        const auto releaseBreath = releaseHint * (breathyBank ? 0.05f : 0.035f);
        if (useInstrumentMultisample)
        {
            s = smoothTowards ((s * 0.99f)
                                   + (column * 0.02f)
                                   + (warmth * 0.025f)
                                   + air
                                   + chiff
                                   + releaseBreath,
                               0.018f,
                               voice.toneState);
            s = softSaturate (s * (warmBank ? 1.0f : 1.01f)) * 0.99f * attackBlend;
        }
        else
        {
            s = smoothTowards ((s * (warmBank ? 0.92f : 0.89f)) + column + warmth + air + chiff + releaseBreath,
                               warmBank ? 0.035f : 0.025f,
                               voice.toneState);
            s = softSaturate (s * (warmBank ? 1.0f : 1.03f)) * 0.96f * attackBlend;
        }
    }
    else if constexpr (buildFlavor() == InstrumentFlavor::saxophone)
    {
        const auto tenorBank = params.sampleBank == 1;
        const auto bariBank = params.sampleBank == 2;
        const auto jazzBank = params.sampleBank == 3;
        const auto toneMacro = normalizedLogValue (params.cutoff, 280.0f, 14000.0f);
        const auto focusMacro = juce::jlimit (0.0f, 1.0f, params.resonance * 1.8f);
        const auto biteMacro = juce::jlimit (0.0f, 1.0f, params.filterEnvAmount);
        const auto vibratoMacro = std::sqrt (juce::jlimit (0.0f, 1.0f, params.lfo1Pitch / 24.0f));
        const auto colorMacro = juce::jlimit (0.0f, 1.0f, params.fxMix);
        const auto attackBlend = juce::jlimit (0.0f, 1.0f, voice.noteAge / 0.025f);
        const auto vibratoRamp = std::pow (juce::jlimit (0.0f,
                                                         1.0f,
                                                         (voice.noteAge - (jazzBank ? 0.04f : 0.08f))
                                                             / (tenorBank ? 0.34f : 0.26f)),
                                           1.4f);
        const auto vibratoPhase = std::fmod (voice.auxPhase + (voice.noteAge * (jazzBank ? 5.6f : (bariBank ? 4.5f : (tenorBank ? 4.9f : 5.2f)))), 1.0f);
        const auto vibrato = std::sin (twoPi * vibratoPhase)
                             * (0.0012f + voice.velocity * (jazzBank ? 0.0024f : 0.0018f))
                             * (0.55f + vibratoMacro * 2.5f)
                             * vibratoRamp;
        voice.colourState = smoothTowards ((random.nextFloat() * 2.0f - 1.0f) * (jazzBank ? 0.14f : 0.11f),
                                           jazzBank ? 0.07f : 0.05f,
                                           voice.colourState);
        const auto growl = std::sin ((twoPi * std::fmod (voice.phase + vibrato, 1.0f))
                                     + (std::sin (twoPi * vibratoPhase) * (jazzBank ? 1.9f : 1.4f)));
        const auto body = std::sin (twoPi * std::fmod ((voice.phase * (bariBank ? 0.5f : 1.0f)) + 0.09f, 1.0f)) * (bariBank ? 0.12f : 0.07f);
        const auto reed = voice.colourState * (tenorBank ? 0.1f : (bariBank ? 0.14f : 0.16f));
        const auto slap = (random.nextFloat() * 2.0f - 1.0f)
                          * (0.1f + voice.velocity * 0.08f + (jazzBank ? 0.08f : 0.0f))
                          * std::exp (-voice.noteAge * (jazzBank ? 34.0f : 42.0f));
        const auto scoop = std::exp (-voice.noteAge * (jazzBank ? 10.0f : 14.0f)) * (0.03f + voice.velocity * 0.03f);
        const auto overtone = std::sin (twoPi * std::fmod ((voice.phase * 2.0f) + vibrato - scoop, 1.0f)) * (jazzBank ? 0.08f : 0.06f);
        const auto releaseAir = releaseHint * reed * (0.14f + colorMacro * 0.14f);
        const auto bodyTrack = smoothTowards (s, 0.004f + ((1.0f - toneMacro) * 0.09f), voice.toneState);
        const auto edge = s - bodyTrack;
        const auto toneTilt = ((bodyTrack * juce::jmap (toneMacro, 1.42f, 0.56f))
                               + (edge * juce::jmap (toneMacro, 0.025f, 5.4f)))
                              * (0.92f + focusMacro * 0.18f);
        const auto nasalTrack = smoothTowards (edge, 0.012f + (focusMacro * 0.17f), voice.articulationState);
        const auto formant = nasalTrack * (0.08f + focusMacro * (jazzBank ? 1.75f : 1.48f))
                             + (std::sin (twoPi * std::fmod ((voice.phase * (1.65f + focusMacro * (bariBank ? 0.45f : 0.72f)))
                                                             + 0.11f
                                                             + (vibrato * 0.5f),
                                                            1.0f))
                                * (0.02f + focusMacro * (jazzBank ? 0.09f : 0.072f)));
        const auto biteAccent = (slap * (0.22f + biteMacro * 2.4f))
                                + (overtone * (0.12f + biteMacro * 1.9f))
                                + (edge * biteMacro * (0.14f + toneMacro * 0.75f));
        const auto reedBody = reed * (0.72f + focusMacro * 1.2f + colorMacro * 0.85f + biteMacro * 0.45f);
        const auto saxCore = toneTilt
                             + (growl * (0.016f + focusMacro * 0.026f + (jazzBank ? 0.012f : 0.0f)))
                             + (body * (0.022f + focusMacro * 0.05f))
                             + reedBody
                             + biteAccent
                             + formant
                             + releaseAir;
        if (useInstrumentMultisample)
        {
            s = softSaturate (saxCore * (1.02f
                                         + colorMacro * (jazzBank ? 0.46f : 0.34f)
                                         + biteMacro * 0.52f
                                         + focusMacro * 0.18f))
                * (0.965f + toneMacro * 0.03f)
                * attackBlend;
        }
        else
        {
            s = softSaturate (((saxCore * 0.92f)
                               + (growl * (0.028f + focusMacro * 0.04f))
                               + (body * 0.08f))
                              * (1.08f + colorMacro * 0.34f + focusMacro * 0.12f + biteMacro * 0.16f))
                * 0.94f
                * attackBlend;
        }
    }
    else if constexpr (buildFlavor() == InstrumentFlavor::bassGuitar)
    {
        const auto pickBank = params.sampleBank == 1;
        const auto mutedBank = params.sampleBank == 2;
        const auto roundBank = params.sampleBank == 3;
        voice.auxPhase = std::fmod (voice.auxPhase + ((baseHz * 0.35f) / static_cast<float> (currentSampleRate)), 1.0f);
        voice.colourState = smoothTowards ((random.nextFloat() * 2.0f - 1.0f) * (pickBank ? 0.12f : 0.08f),
                                           pickBank ? 0.18f : 0.1f,
                                           voice.colourState);
        const auto stringNoise = voice.colourState * std::exp (-voice.noteAge * (pickBank ? 44.0f : 58.0f));
        const auto sub = std::sin (twoPi * std::fmod (voice.subPhase + (roundBank ? voice.auxPhase * 0.02f : 0.0f), 1.0f))
                         * (roundBank ? 0.18f : 0.14f);
        const auto thump = std::sin (twoPi * std::fmod ((voice.phase * 0.25f) + 0.07f, 1.0f))
                           * (roundBank ? 0.11f : 0.08f)
                           * std::exp (-voice.noteAge * (mutedBank ? 4.6f : 2.8f));
        const auto pickClick = (random.nextFloat() * 2.0f - 1.0f)
                               * (pickBank ? 0.14f : (mutedBank ? 0.05f : 0.08f))
                               * std::exp (-voice.noteAge * (pickBank ? 86.0f : 68.0f));
        const auto fingerBloom = roundBank ? std::sin (twoPi * std::fmod ((voice.phase * 1.5f) + 0.13f, 1.0f)) * 0.05f : 0.0f;
        if (useInstrumentMultisample)
        {
            s = smoothTowards ((s * 0.985f) + (sub * 0.04f) + (thump * 0.14f) + stringNoise + pickClick + fingerBloom,
                               mutedBank ? 0.08f : 0.05f,
                               voice.toneState);
            s = softSaturate (s * (pickBank ? 1.06f : (roundBank ? 1.03f : 1.04f))) * 0.975f;
        }
        else
        {
            // Keep the octave under the string on muted and upper-register
            // notes. Its old constant amplitude outlived the fundamental.
            const auto seconds = params.oscType == OscType::sample
                               ? voice.samplePos / static_cast<float> (currentSampleRate) : voice.noteAge;
            const auto bodyEnvelope = std::exp (-seconds * (mutedBank ? 2.0f : 1.15f));
            const auto body = sub * 0.47f + fingerBloom + thump * 0.36f;
            s = smoothTowards ((s * (roundBank ? 0.8f : 0.82f)) + body * bodyEnvelope + stringNoise + pickClick,
                               mutedBank ? 0.13f : 0.1f,
                               voice.toneState);
            s = softSaturate (s * (pickBank ? 1.18f : (roundBank ? 1.08f : 1.14f))) * 0.9f;
        }
    }
    else if constexpr (buildFlavor() == InstrumentFlavor::organ)
    {
        const auto jazzBank = params.sampleBank == 1;
        const auto cathedralBank = params.sampleBank == 2;
        const auto gospelBank = params.sampleBank == 3;
        const auto toneMacro = normalizedLogValue (params.cutoff, 700.0f, 18000.0f);
        const auto chorusMacro = juce::jlimit (0.0f, 1.0f, params.fxMix);
        const auto depthMacro = juce::jlimit (0.0f, 1.0f, params.fxIntensity);
        const auto releaseMacro = normalizedLogValue (params.ampEnv.release, 0.01f, 3.0f);
        const auto rotorRate = (cathedralBank ? 0.34f : (gospelBank ? 0.82f : 0.68f))
                               + (chorusMacro * 0.72f)
                               + (depthMacro * (gospelBank ? 1.55f : 1.12f));
        voice.auxPhase = std::fmod (voice.auxPhase + (rotorRate / static_cast<float> (currentSampleRate)),
                                    1.0f);
        const auto rotor = std::sin (twoPi * voice.auxPhase);
        const auto rotorQuad = std::sin (twoPi * std::fmod (voice.auxPhase + 0.25f, 1.0f));
        const auto drift = rotor * (0.01f + depthMacro * 0.05f) * (cathedralBank ? 0.65f : 1.0f);
        const auto drawbar2 = std::sin (twoPi * std::fmod ((voice.phase * 2.0f) + drift, 1.0f)) * (jazzBank ? 0.1f : 0.12f);
        const auto drawbar3 = std::sin (twoPi * std::fmod ((voice.phase * 3.0f) - (drift * 0.7f), 1.0f)) * (cathedralBank ? 0.05f : 0.08f);
        const auto percussion = std::sin (twoPi * std::fmod ((voice.phase * 4.0f) + 0.17f, 1.0f))
                                * (jazzBank ? 0.08f : (gospelBank ? 0.06f : 0.04f))
                                * std::exp (-voice.noteAge * (jazzBank ? 18.0f : 10.0f));
        voice.colourState = smoothTowards ((random.nextFloat() * 2.0f - 1.0f) * (gospelBank ? 0.03f : 0.02f), 0.02f, voice.colourState);
        const auto leakage = voice.colourState * (gospelBank ? 0.03f : 0.02f);
        const auto keyClick = (random.nextFloat() * 2.0f - 1.0f) * (cathedralBank ? 0.03f : 0.05f) * std::exp (-voice.noteAge * (cathedralBank ? 70.0f : 95.0f));
        const auto pipeBody = cathedralBank ? std::sin (twoPi * std::fmod (voice.subPhase + 0.29f, 1.0f)) * 0.08f : 0.0f;
        const auto chorusVoice = std::sin (twoPi * std::fmod ((voice.phase * 1.98f)
                                                              + (rotorQuad * (0.015f + chorusMacro * 0.065f)),
                                                             1.0f))
                                 * (0.008f + chorusMacro * 0.05f + depthMacro * 0.04f);
        const auto harmonicBody = smoothTowards (s, 0.008f + ((1.0f - toneMacro) * 0.03f), voice.toneState);
        const auto harmonicEdge = s - harmonicBody;
        const auto harmonicTilt = (harmonicBody * juce::jmap (toneMacro, 1.04f, 0.98f))
                                  + (harmonicEdge * juce::jmap (toneMacro, 0.2f, 2.45f));
        const auto percussionAccent = percussion * (0.28f + toneMacro * 0.72f + depthMacro * 0.7f);
        const auto releaseLeak = releaseHint * (0.015f + releaseMacro * 0.085f) * (0.8f + chorusMacro * 0.5f);
        const auto rotorAmp = 1.0f + (rotor * (0.035f + chorusMacro * 0.05f + depthMacro * (gospelBank ? 0.16f : 0.12f)));
        const auto organCore = ((harmonicTilt * (0.98f + toneMacro * 0.04f))
                                + (drawbar2 * (0.012f + toneMacro * 0.018f + chorusMacro * 0.018f))
                                + (drawbar3 * (0.01f + toneMacro * 0.024f + depthMacro * 0.014f))
                                + chorusVoice
                                + percussionAccent
                                + (leakage * (0.8f + chorusMacro * 0.95f))
                                + (keyClick * (0.72f + toneMacro * 0.8f))
                                + (pipeBody * (0.18f + toneMacro * 0.26f))
                                + releaseLeak)
                               * rotorAmp;
        if (useInstrumentMultisample)
        {
            s = softSaturate (organCore * (1.0f + chorusMacro * 0.12f + depthMacro * 0.16f))
                * (cathedralBank ? 0.99f : 0.985f);
        }
        else
        {
            s = softSaturate (((organCore * 0.92f)
                               + (drawbar2 * 0.06f)
                               + (drawbar3 * 0.05f))
                              * (1.02f + chorusMacro * 0.18f + depthMacro * 0.2f))
                * 0.96f;
        }
    }
    else if constexpr (buildFlavor() == InstrumentFlavor::acid303)
    {
        const auto squelch = std::sin (twoPi * voice.phase * 2.0f);
        const auto accent = juce::jlimit (0.75f, 1.35f, 0.75f + (voice.velocity * 0.85f));
        const auto notePush = std::exp (-voice.noteAge * 7.2f);
        const auto grip = juce::jmap (juce::jlimit (0.0f, 1.0f, params.fmAmount / 1000.0f), 0.14f, 0.62f);
        s = (s * 0.86f) + (squelch * grip * notePush);
        s += std::sin (twoPi * voice.subPhase) * 0.05f;
        s = smoothTowards (s, params.oscTone, voice.toneState);
        s = softSaturate (s * (1.45f + (params.resonance * 0.42f))) * 0.92f * accent;
    }
    else if constexpr (buildFlavor() == InstrumentFlavor::advanced)
    {
        const auto osc2Shape = juce::jlimit (0.05f, 0.95f, params.osc2PulseWidth + voiceMod.pulseWidth + voiceMod.shape);
        const auto osc3Shape = juce::jlimit (0.05f, 0.95f, params.osc3PulseWidth + (voiceMod.shape * 0.75f));
        // An OSC 1-only pitch route must not move OSC 2 and the sub.
        const float secondaries = voiceMod.osc23Pitch == 0.0f ? voice.pitchHz
            : voice.pitchHz * std::exp2 (voiceMod.osc23Pitch / 12.0f);
        const auto osc2Hz = juce::jlimit (1.0f, 18000.0f, secondaries * params.osc2Ratio);
        const auto osc3Hz = juce::jlimit (1.0f, 12000.0f, secondaries * params.osc3Ratio);
        const auto osc2 = basicOscSample (voice.osc2Phase, osc2Hz, static_cast<OscType> (params.osc2Type), osc2Shape, voice.sawBeatPhase[maxUnisonOscillators]);
        const auto sub = basicOscSample (voice.subPhase, osc3Hz, static_cast<OscType> (params.osc3Type), osc3Shape, voice.sawBeatPhase[maxUnisonOscillators + 1]);
        const auto ring = (s * osc2) * juce::jlimit (0.0f, 1.0f, params.ringModAmount + voiceMod.ringModAmount);
        const auto noiseBed = (random.nextFloat() * 2.0f - 1.0f) * juce::jlimit (0.0f, 1.2f, params.noiseLevel + voiceMod.noiseVolume);
        const auto oscBlend = juce::jlimit (0.0f, 1.0f, params.osc2Mix + voiceMod.osc2Mix);
        const auto oscDrive = juce::jlimit (0.0f, 2.0f, 1.0f + voiceMod.oscVolume);
        const auto filterGain = juce::jlimit (0.2f, 2.2f, 1.0f + voiceMod.filterGain);
        const auto subLevel = juce::jlimit (0.0f, 1.2f, params.subOscLevel + voiceMod.subOscVolume);

        s = (s * (1.0f - oscBlend * 0.75f)) + (osc2 * oscBlend);
        s *= oscDrive;
        s += (sub * (params.osc3Enabled ? subLevel : 0.0f)) + noiseBed + ring;
        s *= filterGain;
        s = smoothTowards (s, params.oscTone, voice.toneState);
        const auto driven = s * (1.2f + (params.fxIntensity * 0.3f));
        switch (juce::jlimit (0, 3, params.saturationType))
        {
            case 1:
                s = std::tanh (driven * 0.92f) * 0.94f;
                break;
            case 2:
                s = std::atan (driven * 1.35f) * 0.78f;
                break;
            case 3:
            {
                const auto folded = std::abs (std::fmod (driven + 1.0f, 4.0f) - 2.0f) - 1.0f;
                s = softSaturate (folded * 1.05f) * 0.9f;
                break;
            }
            default:
                s = softSaturate (driven) * 0.94f;
                break;
        }
    }
    else
    {
        s = softSaturate (s * 1.12f) * 0.94f;
    }

   #if defined(MUTAGEN_RECORDED_VOICES)
    s = voice.recording.render (s, baseHz, params.recordedMix);
   #endif
   #if AIMS_STRIKE_FM
    s = voice.fmStrike.apply (s, params.fmStrike, baseHz, 1.f / static_cast<float> (currentSampleRate),
                              voice.noteAge, voice.velocity);
   #endif
    if constexpr (! isDrumFlavor())
    {
       #if AIMS_ADAGIO
        s = voice.desk.play (s, params.adagio, matching, bowAnalysis, voice.matchVoice, voice.noteAge, baseHz, voice.velocity);
       #else
        s = voice.matchVoice.apply (matching, s, baseHz, voice.velocity);
       #endif
        s = voice.harmonicEQ.apply (harmonics, s, baseHz);
       #if AIMS_LEAD_TEXTURE
        s = voice.textureVoice.render (texture, voice.matchVoice, s, baseHz);
       #endif
    }
    sampleModSums.filterEnvPeak = juce::jmax (sampleModSums.filterEnvPeak, filtEnv);
    sampleModSums.ampEnvPeak = juce::jmax (sampleModSums.ampEnvPeak, ampEnv);
    sampleModSums.notePitch += (soundingMidiNote - 60.0f) / 12.0f;
    ++sampleModSums.activeVoices;

    voice.noteAge += 1.0f / static_cast<float> (currentSampleRate);
    auto gatePass = 1.0f;
    if constexpr (! isAcousticFlavor())
        if (! params.fullNote)
            gatePass = voice.noteAge < juce::jlimit (0.01f, 8.0f, params.gateLength + voiceMod.gateLength) ? 1.0f : 0.0f;

    float rhythmGate = 1.0f;
    if (params.rhythmGateDepth != 0.0f)
    {
        const auto gatePhase = params.lfo3EnvMode ? std::fmod (params.rhythmGateRate * voice.noteAge, 1.0f) : lfo3Phase;
        const auto rg = 0.5f * (1.0f + lfoValue (params.lfo3Shape, gatePhase));
        rhythmGate = 1.0f - params.rhythmGateDepth + params.rhythmGateDepth * rg;
    }

    if (! voice.ampEnv.isActive())
    {
        voice.active = false;
        voice.arpControlled = false;
    }

    const auto velocityGain = useInstrumentMultisample ? juce::jlimit (0.74f, 1.12f, 0.74f + (voice.velocity * 0.38f))
                                                       : voice.velocity;
    const auto clickGuard = (useInstrumentMultisample || (isAcousticFlavor() && params.oscType == OscType::sample))
                                ? juce::jlimit (0.0f, 1.0f, voice.noteAge / 0.008f)
                                : 1.0f;
   #if AIMS_LEAD_TEXTURE
    voice.textureVoice.side *= ampEnv * juce::jlimit (0.0f, 2.0f, 1.0f + voiceMod.ampLevel) * gatePass * rhythmGate * velocityGain * clickGuard;
   #endif
   #if AIMS_ADAGIO
    voice.desk.side *= ampEnv * juce::jlimit (0.0f, 2.0f, 1.0f + voiceMod.ampLevel) * gatePass * rhythmGate * velocityGain * clickGuard;
   #endif
    return s * ampEnv * juce::jlimit (0.0f, 2.0f, 1.0f + voiceMod.ampLevel) * gatePass * rhythmGate * velocityGain * clickGuard;
}

void AdvancedVSTiAudioProcessor::updateRenderParameters()
{
   #if defined(MUTAGEN_RECORDED_VOICES)
    renderParams.recording = paramIndex (apvts, "RECVOICE");
   #if AIMS_INSTRUMENT_FLAVOR == 12
    // The first four recorded strings retain their original menu indices.
    // Bowing is a separate override so normalised voice automation from
    // existing projects cannot be remapped to the wrong section.
    const int bow = paramIndex (apvts, "SECBOW");
    if (bow > 0) renderParams.recording = 4 + bow;
   #endif
   #if AIMS_ADAGIO
    for (size_t i = 0; i < renderParams.adagio.size(); ++i)
    {
        const auto& dial = mutagen::adagio::controls[i];
        renderParams.adagio[i] = paramValue (apvts, dial.id) * (i == 1 ? .001f : .01f);
    }
   #endif
    renderParams.recordedMix = .01f * paramValue (apvts, "RECMIX");
   #endif
    renderParams.oscType = static_cast<OscType> (paramIndex (apvts, "OSCTYPE"));
    if constexpr (buildFlavor() == InstrumentFlavor::stringSynth
                  || buildFlavor() == InstrumentFlavor::stringEnsemble)
        renderParams.polyphony = juce::jlimit (1, voiceLimitForFlavor(), paramIndex (apvts, "POLYPHONY"));
    else
        renderParams.polyphony = voiceLimitForFlavor();
    if constexpr (maxUnisonForFlavor() > 1)
        renderParams.unisonVoices = juce::jlimit (1, maxUnisonForFlavor(), paramIndex (apvts, "UNISON"));
    else
        renderParams.unisonVoices = 1;
    if constexpr (supportsStack())
    {
        const auto stack = paramIndex (apvts, "STACKVOICES");
        if (stack > 0)
            renderParams.unisonVoices = juce::jmin (maxUnisonOscillators, stack);
        renderParams.stackPhase = stack > 1 ? paramValue (apvts, "STACKPHASE") : 0.0f;
    }
    renderParams.lfo1Shape = paramIndex (apvts, "LFO1SHAPE");
    renderParams.lfo2Shape = paramIndex (apvts, "LFO2SHAPE");
    renderParams.lfo3Shape = 0;
    if constexpr (buildFlavor() == InstrumentFlavor::advanced)
        renderParams.lfo3Shape = paramIndex (apvts, "LFO3SHAPE");
    renderParams.arpMode = paramIndex (apvts, "ARPMODE");
    renderParams.arpEnabled = false;
    renderParams.lfo1Enabled = true;
    renderParams.lfo2Enabled = true;
    renderParams.lfo3Enabled = true;
    renderParams.lfo1EnvMode = false;
    renderParams.lfo2EnvMode = false;
    renderParams.lfo3EnvMode = true;
    renderParams.filter1Enabled = true;
    renderParams.filter2Enabled = buildFlavor() == InstrumentFlavor::advanced;
    renderParams.filterSlope = juce::jlimit (0, 2, paramIndex (apvts, "FILTERSLOPE"));
    renderParams.osc2Type = paramIndex (apvts, "OSC2TYPE");
    renderParams.filter2Type = paramIndex (apvts, "FILTER2TYPE");
    renderParams.filter2Slope = juce::jlimit (0, 2, paramIndex (apvts, "FILTER2SLOPE"));
    renderParams.fxType = paramIndex (apvts, "FXTYPE");
    renderParams.osc3Type = static_cast<int> (OscType::square);
    renderParams.masterLevel = 1.0f;
    if constexpr (! supportsOffFilterChoice())
        renderParams.filterBypassed = paramValue (apvts, "FILTERBYPASS") >= 0.5f;
    if constexpr (buildFlavor() == InstrumentFlavor::padSynth)
    {
        renderParams.padGain = juce::Decibels::decibelsToGain (paramValue (apvts, "PADGAIN"));
        renderParams.padMotion = paramValue (apvts, "PADMOTION");
        renderParams.padBody = paramValue (apvts, "PADBODY");
        renderParams.padAir = paramValue (apvts, "PADAIR");
    }
    if constexpr (supportsOffFilterChoice())
        renderParams.filterType = juce::jlimit (0, 4, paramIndex (apvts, "FILTERTYPE"));
    else
        renderParams.filterType = juce::jlimit (0, 3, paramIndex (apvts, "FILTERTYPE"));

    if constexpr (buildFlavor() == InstrumentFlavor::advanced)
        renderParams.masterLevel = paramValue (apvts, "MASTERLEVEL");

    renderParams.detune = paramValue (apvts, "DETUNE");
    if constexpr (! isDrumFlavor())
    {
        renderParams.portamentoTime = paramValue (apvts, "PORTAMENTO");
        renderParams.glideMode = paramIndex (apvts, "GLIDEMODE");
        renderParams.glideSamples = juce::roundToInt (currentSampleRate * renderParams.portamentoTime);
        renderParams.vintageGlideCoefficient = renderParams.glideMode == 3 && renderParams.glideSamples > 0
            ? 1.0f - std::exp (-1.0f / static_cast<float> (renderParams.glideSamples)) : 0.0f;
        renderParams.vibratoStep = paramValue (apvts, "VIBRATE") / static_cast<float> (currentSampleRate);
        renderParams.vibratoDepth = paramValue (apvts, "VIBDEPTH") * 0.01f;
        renderParams.wheelDepth = paramValue (apvts, "WHEELDEPTH") * 0.01f;
        renderParams.vibratoDelay = paramValue (apvts, "VIBDELAY");
        const auto fade = paramValue (apvts, "VIBFADE");
        renderParams.vibratoFadeRate = fade > 0.0f ? 1.0f / fade : 0.0f;
        renderParams.pitchOffset = paramValue (apvts, "PITCHOFFSET");
        renderParams.bendRange = paramValue (apvts, "BENDRANGE");
    }
    if constexpr (buildFlavor() == InstrumentFlavor::advanced)
    {
        renderParams.fmEnabled = paramValue (apvts, "FMENABLE") >= 0.5f;
        renderParams.syncEnabled = paramValue (apvts, "SYNCENABLE") >= 0.5f;
        const auto ringModEnabled = paramValue (apvts, "RINGMODENABLE") >= 0.5f;
        renderParams.fmAmount = renderParams.fmEnabled ? paramValue (apvts, "FMAMOUNT") : 0.0f;
        renderParams.syncAmount = renderParams.syncEnabled ? paramValue (apvts, "SYNC") : 0.0f;
        renderParams.ringModAmount = ringModEnabled ? paramValue (apvts, "RINGMOD") : 0.0f;
    }
    else
    {
        renderParams.fmAmount = paramValue (apvts, "FMAMOUNT");
        renderParams.syncAmount = paramValue (apvts, "SYNC");
        renderParams.ringModAmount = paramValue (apvts, "RINGMOD");
    }
    renderParams.gateLength = paramValue (apvts, "OSCGATE");
    if constexpr (buildFlavor() == InstrumentFlavor::advanced)
    {
        renderParams.fullNote = paramValue (apvts, "OSCFULLNOTE") >= 0.5f;
        renderParams.vx[0] = paramValue (apvts, "VXON");
        renderParams.vx[1] = paramValue (apvts, "VXMIX");
        renderParams.vx[2] = paramValue (apvts, "VXMODE");
        renderParams.vx[3] = paramValue (apvts, "VXVOWEL");
        renderParams.vx[4] = paramValue (apvts, "VXSHIFT");
        renderParams.vx[5] = paramValue (apvts, "VXQ");
        renderParams.vx[6] = paramValue (apvts, "VXAIR");
        renderParams.vx[7] = paramValue (apvts, "VXGRIT");
        renderParams.vx[8] = paramValue (apvts, "VXF1");
        renderParams.vx[9] = paramValue (apvts, "VXG1");
        renderParams.vx[10] = paramValue (apvts, "VXF2");
        renderParams.vx[11] = paramValue (apvts, "VXG2");
        renderParams.vx[12] = paramValue (apvts, "VXF3");
        renderParams.vx[13] = paramValue (apvts, "VXG3");
        renderParams.vx[14] = paramValue (apvts, "VXF4");
        renderParams.vx[15] = paramValue (apvts, "VXG4");
        renderParams.vx[16] = paramValue (apvts, "VXNF");
        renderParams.vx[17] = paramValue (apvts, "VXNQ");
        renderParams.vx[18] = paramValue (apvts, "VXND");
        renderParams.vx[19] = paramValue (apvts, "VXPF");
        renderParams.vx[20] = paramValue (apvts, "VXPG");
        renderParams.vx[21] = paramValue (apvts, "VXT");
        renderParams.vx[22] = paramValue (apvts, "VXSHAPE");
        renderParams.vx[23] = paramValue (apvts, "VXMOD");
        renderParams.vx[24] = paramValue (apvts, "VXPUSH");
    }
    renderParams.osc1Semitone = 0.0f;
    renderParams.osc1Detune = 0.0f;
    renderParams.osc1PulseWidth = 0.5f;
    renderParams.osc2Semitone = paramValue (apvts, "OSC2SEMITONE");
    renderParams.osc2Detune = paramValue (apvts, "OSC2DETUNE");
    renderParams.osc2PulseWidth = 0.5f;
    renderParams.osc3Semitone = -12.0f;
    renderParams.osc3Detune = 0.0f;
    renderParams.osc3PulseWidth = 0.5f;
    renderParams.osc2Mix = paramValue (apvts, "OSC2MIX");
    renderParams.subOscLevel = paramValue (apvts, "SUBOSCLEVEL");
    renderParams.osc3Enabled = true;
    if constexpr (! isDrumFlavor() && voiceLimitForFlavor() > 1)
        renderParams.monoEnabled = paramValue (apvts, "MONOENABLE") >= 0.5f;
    if constexpr (buildFlavor() == InstrumentFlavor::advanced)
    {
        renderParams.arpEnabled = paramValue (apvts, "ARPENABLE") >= 0.5f;
        renderParams.lfo1Enabled = paramValue (apvts, "LFO1ENABLE") >= 0.5f;
        renderParams.lfo2Enabled = paramValue (apvts, "LFO2ENABLE") >= 0.5f;
        renderParams.lfo3Enabled = paramValue (apvts, "LFO3ENABLE") >= 0.5f;
        renderParams.lfo1EnvMode = paramValue (apvts, "LFO1ENVMODE") >= 0.5f;
        renderParams.lfo2EnvMode = paramValue (apvts, "LFO2ENVMODE") >= 0.5f;
        renderParams.lfo3EnvMode = paramValue (apvts, "LFO3ENVMODE") >= 0.5f;
        renderParams.filter1Enabled = paramValue (apvts, "FILTER1ENABLE") >= 0.5f;
        renderParams.filter2Enabled = paramValue (apvts, "FILTER2ENABLE") >= 0.5f;
        renderParams.osc3Type = paramIndex (apvts, "OSC3TYPE");
        renderParams.osc3Enabled = paramValue (apvts, "OSC3ENABLE") >= 0.5f;
        renderParams.osc1Semitone = paramValue (apvts, "OSC1SEMITONE");
        renderParams.osc1Detune = paramValue (apvts, "OSC1DETUNE");
        renderParams.osc1PulseWidth = paramValue (apvts, "OSC1PW");
        renderParams.osc2PulseWidth = paramValue (apvts, "OSC2PW");
        renderParams.osc3Semitone = paramValue (apvts, "OSC3SEMITONE");
        renderParams.osc3Detune = paramValue (apvts, "OSC3DETUNE");
        renderParams.osc2Ratio = std::exp2 ((renderParams.osc2Semitone + renderParams.osc2Detune) / 12.0f);
        renderParams.osc3Ratio = std::exp2 ((renderParams.osc3Semitone + renderParams.osc3Detune) / 12.0f);
        renderParams.osc3PulseWidth = paramValue (apvts, "OSC3PW");
    }
    renderParams.noiseLevel = paramValue (apvts, "NOISELEVEL");
    if constexpr (hasOscTone())
    {
        constexpr float original = buildFlavor() == InstrumentFlavor::stringSynth ? 0.04f
            : buildFlavor() == InstrumentFlavor::bassSynth ? 0.11f
            : buildFlavor() == InstrumentFlavor::pluckSynth ? 0.12f
            : buildFlavor() == InstrumentFlavor::acid303 ? 0.14f : 0.08f;
        const auto brightness = paramValue (apvts, "OSCTONE");
        const auto a = original + brightness * (1.0f - original);
        renderParams.oscTone = brightness == 0.0f || currentSampleRate <= 0.0
            ? original : 1.0f - std::pow (1.0f - a, static_cast<float> (48000.0 / currentSampleRate));
    }
    renderParams.envCurve = paramValue (apvts, "ENVCURVE");
    if constexpr (! isSynthDrumFlavor())
    {
        renderParams.logEnv = paramValue (apvts, "LOGENV") >= 0.5f;
        renderParams.contour.set (renderParams.envCurve);
    }
    renderParams.cutoff = paramValue (apvts, "CUTOFF");
    renderParams.cutoff2 = paramValue (apvts, "CUTOFF2");
    renderParams.resonance = paramValue (apvts, "RESONANCE");
    renderParams.resonance2 = buildFlavor() == InstrumentFlavor::advanced ? paramValue (apvts, "RESONANCE2") : renderParams.resonance;
    renderParams.filterEnvAmount = paramValue (apvts, "FILTERENVAMOUNT");
    renderParams.filterBalance = paramValue (apvts, "FILTERBALANCE");
    renderParams.panorama = buildFlavor() == InstrumentFlavor::advanced ? paramValue (apvts, "PANORAMA") : 0.0f;
    renderParams.keyFollow = buildFlavor() == InstrumentFlavor::advanced ? paramValue (apvts, "KEYFOLLOW") : 0.0f;
    if constexpr (buildFlavor() != InstrumentFlavor::vec1DrumPad)
    {
        renderParams.sampleBank = paramIndex (apvts, "SAMPLEBANK");
       #if AIMS_MODELLED_INSTRUMENT
        renderParams.excite = paramValue (apvts, "ACEXCITE") * .01f;
        renderParams.shape = paramValue (apvts, "ACSHAPE") * .01f;
        renderParams.motion = paramValue (apvts, "ACMOTION") * .01f;
       #if AIMS_STRIKE_FM
        for (size_t i = 0; i < renderParams.fmStrike.size(); ++i)
            renderParams.fmStrike[i] = paramValue (apvts, mutagen::strike::controls[i].id);
       #endif
       #if AIMS_INSTRUMENT_FLAVOR == 20
        renderParams.sectionDepth = paramValue (apvts, "ACDEPTH") * .01f;
       #endif
       #endif
        renderParams.sampleStart = paramValue (apvts, "SAMPLESTART");
        renderParams.sampleEnd = juce::jlimit (0.02f, 1.0f, paramValue (apvts, "SAMPLEEND"));
        if (renderParams.sampleEnd <= renderParams.sampleStart)
            renderParams.sampleEnd = juce::jlimit (0.02f, 1.0f, renderParams.sampleStart + 0.02f);
    }
    else
    {
        renderParams.sampleBank = 0;
        renderParams.sampleStart = 0.0f;
        renderParams.sampleEnd = 1.0f;
    }
    renderParams.lfo1Rate = paramValue (apvts, "LFO1RATE");
    renderParams.lfo1Amount = renderParams.lfo1Enabled
                                  ? (buildFlavor() == InstrumentFlavor::advanced ? paramValue (apvts, "LFO1AMOUNT")
                                                                                : juce::jlimit (-1.0f, 1.0f, paramValue (apvts, "LFO1PITCH") / 24.0f))
                                  : 0.0f;
    renderParams.lfo1Destination = buildFlavor() == InstrumentFlavor::advanced ? paramIndex (apvts, "LFO1DEST") : 0;
    renderParams.lfo1AssignDestination = buildFlavor() == InstrumentFlavor::advanced ? paramIndex (apvts, "LFO1ASSIGNDEST")
                                                                                     : static_cast<int> (MatrixDestination::off);
    renderParams.lfo1Pitch = renderParams.lfo1Enabled ? paramValue (apvts, "LFO1PITCH") : 0.0f;
    renderParams.lfo2Rate = paramValue (apvts, "LFO2RATE");
    renderParams.lfo2Amount = renderParams.lfo2Enabled
                                  ? (buildFlavor() == InstrumentFlavor::advanced ? paramValue (apvts, "LFO2AMOUNT")
                                                                                : juce::jlimit (-1.0f, 1.0f, paramValue (apvts, "LFO2FILTER")))
                                  : 0.0f;
    renderParams.lfo2Destination = buildFlavor() == InstrumentFlavor::advanced ? paramIndex (apvts, "LFO2DEST") : 5;
    renderParams.lfo2AssignDestination = buildFlavor() == InstrumentFlavor::advanced ? paramIndex (apvts, "LFO2ASSIGNDEST")
                                                                                     : static_cast<int> (MatrixDestination::off);
    renderParams.lfo2Filter = renderParams.lfo2Enabled ? paramValue (apvts, "LFO2FILTER") : 0.0f;
    renderParams.arpPattern = buildFlavor() == InstrumentFlavor::advanced ? paramIndex (apvts, "ARPPATTERN") : 0;
    renderParams.arpOctaves = buildFlavor() == InstrumentFlavor::advanced ? 1 + paramIndex (apvts, "ARPOCTAVES") : 1;
    renderParams.arpRate = paramValue (apvts, "ARPRATE");
    renderParams.arpSwing = buildFlavor() == InstrumentFlavor::advanced ? paramValue (apvts, "ARPSWING") : 0.0f;
    renderParams.arpGate = buildFlavor() == InstrumentFlavor::advanced ? paramValue (apvts, "ARPGATE") : 0.85f;
    renderParams.rhythmGateRate = paramValue (apvts, "RHYTHMGATE_RATE");
    renderParams.lfo3Amount = renderParams.lfo3Enabled
                                  ? (buildFlavor() == InstrumentFlavor::advanced ? paramValue (apvts, "LFO3AMOUNT")
                                                                                : paramValue (apvts, "RHYTHMGATE_DEPTH"))
                                  : 0.0f;
    renderParams.lfo3Destination = buildFlavor() == InstrumentFlavor::advanced ? paramIndex (apvts, "LFO3DEST") : 10;
    renderParams.lfo3AssignDestination = buildFlavor() == InstrumentFlavor::advanced ? paramIndex (apvts, "LFO3ASSIGNDEST")
                                                                                     : static_cast<int> (MatrixDestination::ampLevel);
    renderParams.rhythmGateDepth = renderParams.lfo3Enabled ? paramValue (apvts, "RHYTHMGATE_DEPTH") : 0.0f;
    renderParams.fxMix = paramValue (apvts, "FXMIX");
    renderParams.fxIntensity = paramValue (apvts, "FXINTENSITY");
    renderParams.fxRate = buildFlavor() == InstrumentFlavor::advanced ? paramValue (apvts, "FXRATE") : 0.65f;
    renderParams.fxColour = buildFlavor() == InstrumentFlavor::advanced ? paramValue (apvts, "FXCOLOUR") : 0.5f;
    renderParams.fxSpread = buildFlavor() == InstrumentFlavor::advanced ? paramValue (apvts, "FXSPREAD") : 0.4f;
    renderParams.delaySend = paramValue (apvts, "DELAYSEND");
    renderParams.delayTimeSec = paramValue (apvts, "DELAYTIME");
    renderParams.delayFeedback = paramValue (apvts, "DELAYFEEDBACK");
    renderParams.reverbMix = paramValue (apvts, "REVERBMIX");
    renderParams.reverbTime = buildFlavor() == InstrumentFlavor::advanced ? paramValue (apvts, "REVERBTIME") : 0.45f;
    renderParams.reverbDamping = buildFlavor() == InstrumentFlavor::advanced ? paramValue (apvts, "REVERBDAMP") : 0.45f;
    renderParams.lowEqGainDb = buildFlavor() == InstrumentFlavor::advanced ? paramValue (apvts, "LOWEQGAIN") : 0.0f;
    renderParams.lowEqFreq = buildFlavor() == InstrumentFlavor::advanced ? paramValue (apvts, "LOWEQFREQ") : 220.0f;
    renderParams.lowEqQ = buildFlavor() == InstrumentFlavor::advanced ? paramValue (apvts, "LOWEQQ") : 0.8f;
    renderParams.midEqGainDb = buildFlavor() == InstrumentFlavor::advanced ? paramValue (apvts, "MIDEQGAIN") : 0.0f;
    renderParams.midEqFreq = buildFlavor() == InstrumentFlavor::advanced ? paramValue (apvts, "MIDEQFREQ") : 1400.0f;
    renderParams.midEqQ = buildFlavor() == InstrumentFlavor::advanced ? paramValue (apvts, "MIDEQQ") : 1.1f;
    renderParams.highEqGainDb = buildFlavor() == InstrumentFlavor::advanced ? paramValue (apvts, "HIGHEQGAIN") : 0.0f;
    renderParams.highEqFreq = buildFlavor() == InstrumentFlavor::advanced ? paramValue (apvts, "HIGHEQFREQ") : 5000.0f;
    renderParams.highEqQ = buildFlavor() == InstrumentFlavor::advanced ? paramValue (apvts, "HIGHEQQ") : 0.8f;
    renderParams.saturationType = buildFlavor() == InstrumentFlavor::advanced ? paramIndex (apvts, "SATURATIONTYPE") : 0;

    for (auto& slot : renderParams.modulationMatrix)
    {
        slot.source = static_cast<int> (MatrixSource::off);
        for (auto& target : slot.targets)
        {
            target.destination = static_cast<int> (MatrixDestination::off);
            target.amount = 0.0f;
        }
    }

    if constexpr (buildFlavor() == InstrumentFlavor::advanced)
    {
        for (int slotIndex = 0; slotIndex < 6; ++slotIndex)
        {
            auto& slot = renderParams.modulationMatrix[static_cast<size_t> (slotIndex)];
            const auto& row = matrixControls[(size_t) slotIndex];
            slot.source = juce::roundToInt (row[0]->load());
            for (int targetIndex = 0; targetIndex < 3; ++targetIndex)
            {
                auto& target = slot.targets[static_cast<size_t> (targetIndex)];
                target.amount = row[1 + 2*targetIndex]->load();
                target.destination = juce::roundToInt (row[2 + 2*targetIndex]->load());
            }
        }
    }

    if constexpr (isSynthDrumFlavor())
    {
        renderParams.drumMasterLevel = paramValue (apvts, "DRUMMASTERLEVEL");
        renderParams.drumKickAttack = paramValue (apvts, "DRUM_KICK_ATTACK");
        renderParams.drumSnareTone = paramValue (apvts, "DRUM_SNARE_TONE");
        renderParams.drumSnareSnappy = paramValue (apvts, "DRUM_SNARE_SNAPPY");
        renderParams.drumVoiceTunes.fill (0.0f);
        renderParams.drumVoiceDecays.fill (0.5f);
        renderParams.externalPadLevels.fill (1.0f);
        renderParams.externalPadSustainTimes.fill (120.0f);
        renderParams.externalPadReleaseTimes.fill (0.2f);

        for (size_t index = 0; index < drumVoiceTuneParamIds.size(); ++index)
            renderParams.drumVoiceTunes[drumVoiceIndex (drumVoiceTuneKinds[index])] = paramValue (apvts, drumVoiceTuneParamIds[index]);

        for (size_t index = 0; index < drumVoiceDecayParamIds.size(); ++index)
            renderParams.drumVoiceDecays[drumVoiceIndex (drumVoiceDecayKinds[index])] = paramValue (apvts, drumVoiceDecayParamIds[index]);

        for (size_t index = 0; index < drumVoiceLevelParamIds.size(); ++index)
            renderParams.drumVoiceLevels[index] = paramValue (apvts, drumVoiceLevelParamIds[index]);
    }
    else if constexpr (buildFlavor() == InstrumentFlavor::vec1DrumPad)
    {
        renderParams.drumMasterLevel = paramValue (apvts, "DRUMMASTERLEVEL");
        renderParams.drumKickAttack = 0.5f;
        renderParams.drumSnareTone = 0.5f;
        renderParams.drumSnareSnappy = 0.5f;
        renderParams.drumVoiceTunes.fill (0.0f);
        renderParams.drumVoiceDecays.fill (0.5f);
        renderParams.drumVoiceLevels.fill (1.0f);
        renderParams.externalPadSustainTimes.fill (120.0f);
        renderParams.externalPadReleaseTimes.fill (0.2f);

        for (int padIndex = 0; padIndex < vecPadCount; ++padIndex)
        {
            renderParams.externalPadLevels[static_cast<size_t> (padIndex)] = padControls[(size_t) padIndex][0]->load();
            renderParams.externalPadSustainTimes[static_cast<size_t> (padIndex)] = padControls[(size_t) padIndex][1]->load();
            renderParams.externalPadReleaseTimes[static_cast<size_t> (padIndex)] = padControls[(size_t) padIndex][2]->load();
            padPosition[(size_t) padIndex] = padControls[(size_t) padIndex][6]->load (std::memory_order_relaxed);
            padCentre[(size_t) padIndex] = 1.0f / std::sqrt (1.0f + juce::square (padPosition[(size_t) padIndex]));
        }
    }
    else
    {
        renderParams.drumMasterLevel = 1.0f;
        renderParams.drumKickAttack = 0.5f;
        renderParams.drumSnareTone = 0.5f;
        renderParams.drumSnareSnappy = 0.5f;
        renderParams.drumVoiceTunes.fill (0.0f);
        renderParams.drumVoiceDecays.fill (0.5f);
        renderParams.drumVoiceLevels.fill (1.0f);
        renderParams.externalPadLevels.fill (1.0f);
        renderParams.externalPadSustainTimes.fill (120.0f);
        renderParams.externalPadReleaseTimes.fill (0.2f);
    }

    for (int i = 0; i < renderParams.unisonVoices; ++i)
    {
        const float spread = (i - (renderParams.unisonVoices - 1) * 0.5f)
                             * juce::jlimit (0.0f, 0.25f, renderParams.detune);
        renderParams.ratios[(size_t) i] = std::pow (2.0f, (renderParams.osc1Semitone + renderParams.osc1Detune + spread) / 12.0f);
    }
    renderParams.ampEnv.attack = paramValue (apvts, "AMPATTACK");
    renderParams.ampEnv.decay = paramValue (apvts, "AMPDECAY");
    renderParams.ampEnv.sustain = paramValue (apvts, "AMPSUSTAIN");
    renderParams.ampEnv.release = paramValue (apvts, "AMPRELEASE");

    renderParams.filterEnv.attack = paramValue (apvts, "FILTATTACK");
    renderParams.filterEnv.decay = paramValue (apvts, "FILTDECAY");
    renderParams.filterEnv.sustain = paramValue (apvts, "FILTSUSTAIN");
    renderParams.filterEnv.release = paramValue (apvts, "FILTRELEASE");

}

void AdvancedVSTiAudioProcessor::processBlock (juce::AudioBuffer<float>& buffer, juce::MidiBuffer& midiMessages)
{
    juce::ScopedNoDenormals noDenormals;
    buffer.clear();

    // VST3 hosts can first declare offline processing on the first
    // block. Keep noise, attacks and random arpeggiation repeatable
    // between independent offline auditions of the same phrase.
    if (! offlineSeeded && isNonRealtime())
    {
        random.setSeed (0x53d3b2005LL + 9973LL * AIMS_INSTRUMENT_FLAVOR);
        offlineSeeded = true;
    }

    // Read a complete patch, or keep the previous one for this block.
    // Only the render thread touches envelopes and active oscillator buffers.
    const auto epoch = parameterEpoch.load();
    if constexpr (! isDrumFlavor())
        if ((epoch & 1u) == 0)
        {
            matching.read();
           #if AIMS_LEAD_TEXTURE
            texture.read();
           #endif
            harmonics.read();
        }
    if ((epoch & 1u) == 0 && paramsDirty.exchange (false))
    {
        updateRenderParameters();
        if (epoch == parameterEpoch.load())
        {
            baseParams = renderParams;
            applyEnvelopeSettings();
            for (int i = activeVoiceLimit(); i < static_cast<int> (voices.size()); ++i)
                voices[static_cast<size_t> (i)].active = false;
        }
        else
            paramsDirty.store (true);
    }
    if (cutoffControl && !(epoch & 1u) && cutoffDirty.exchange (false))
    {
        const float cutoff = cutoffControl->load();
        if (epoch == parameterEpoch.load()) baseParams.cutoff = cutoff;
        else cutoffDirty.store (true);
    }
    if (auto* head = getPlayHead())
        if (auto position = head->getPosition())
        {
            // Retire only voices already running when Stop arrives. Editor
            // strikes in this same block must start at full gain.
            if (wasPlaying && !position->getIsPlaying())
            {
                resetExpression();
                heldNotes.clearQuick();
                resetArpState();
                for (auto& voice : voices)
                    if (voice.active) voice.stopFade = fadeSamples;
            }
            wasPlaying = position->getIsPlaying();
        }
    renderParams = baseParams; // FX modulation is relative, never cumulative.

    {
        const juce::SpinLock::ScopedTryLockType lock (pendingPreviewMidiLock);
        if (lock.isLocked())
        {
            midiMessages.addEvents (pendingPreviewMidi, 0, -1, 0);
            pendingPreviewMidi.clear();
        }
    }

    applyPendingUiActions (midiMessages, buffer.getNumSamples());
    keyboardState.processNextMidiBuffer (midiMessages, 0, buffer.getNumSamples(), true);

    const int mode1 = renderParams.filterType - (supportsOffFilterChoice() ? 1 : 0);
    const int mode2 = renderParams.filter2Type;
    const bool bypassFilter = mode1 < 0;
    const float maxCutoff = juce::jmin (20000.0f, static_cast<float> (currentSampleRate) * 0.475f);
    // JUCE's TPT filter has LP, BP and HP outputs. A fourth enum value
    // silently falls back to LP. Derive notch from the BP output below.
    const auto tptType = [] (int mode)
    {
        using T = juce::dsp::StateVariableTPTFilterType;
        return mode == 1 || mode == 3 ? T::bandpass : mode == 2 ? T::highpass : T::lowpass;
    };
    leftFilter.setType (tptType (mode1));
    leftFilterCascade.setType (tptType (mode1));
    if constexpr (buildFlavor() == InstrumentFlavor::vec1DrumPad)
    {
        rightFilter.setType (tptType (mode1));
        rightFilterCascade.setType (tptType (mode1));
    }
   #if AIMS_ADAGIO || AIMS_LEAD_TEXTURE
    rightFilter.setType (tptType (mode1));
    rightFilterCascade.setType (tptType (mode1));
    rightFilter2.setType (tptType (mode2));
    rightFilter2Cascade.setType (tptType (mode2));
   #endif
    leftFilter2.setType (tptType (mode2));
    leftFilter2Cascade.setType (tptType (mode2));

    float lastAmpLevel=0.f, lastFilterLevel=0.f;
    if (arpWasEnabled && ! renderParams.arpEnabled)
    {
        releaseArpVoices (false);
        resetArpState();
    }
    else if (! arpWasEnabled && renderParams.arpEnabled)
    {
        for (auto& voice : voices)
        {
            if (! voice.active)
                continue;

            voice.ampEnv.noteOff();
            voice.filterEnv.noteOff();
        }

        arpSamplesUntilNextStep = 0;
        arpGateSamplesRemaining = 0;
    }

    arpWasEnabled = renderParams.arpEnabled;

    float blockFxMixMod = 0.0f;
    float blockFxIntensityMod = 0.0f;
    float blockDelaySendMod = 0.0f;
    float blockDelayTimeMod = 0.0f;
    float blockDelayFeedbackMod = 0.0f;
    float blockReverbMixMod = 0.0f;
    float blockReverbTimeMod = 0.0f;
    float blockReverbDampingMod = 0.0f;
    float blockLowEqGainMod = 0.0f;
    float blockLowEqFreqMod = 0.0f;
    float blockLowEqQMod = 0.0f;
    float blockMidEqGainMod = 0.0f;
    float blockMidEqFreqMod = 0.0f;
    float blockMidEqQMod = 0.0f;
    float blockHighEqGainMod = 0.0f;
    float blockHighEqFreqMod = 0.0f;
    float blockHighEqQMod = 0.0f;
    float blockMasterLevelMod = 0.0f;
    juce::MidiBuffer::Iterator midiIterator (midiMessages);
    juce::MidiMessage nextMidiMessage;
    int nextMidiSample = 0;
    auto hasMidi = midiIterator.getNextEvent (nextMidiMessage, nextMidiSample);

    for (int sample = 0; sample < buffer.getNumSamples(); ++sample)
    {
        noteStartedAtThisSample = false;
        while (hasMidi && nextMidiSample <= sample)
        {
            handleMidiMessage (nextMidiMessage);
            hasMidi = midiIterator.getNextEvent (nextMidiMessage, nextMidiSample);
        }

        if (renderParams.arpEnabled)
        {
            if (arpSamplesUntilNextStep <= 0)
                triggerArpStep();

            if (arpGateSamplesRemaining > 0)
            {
                --arpGateSamplesRemaining;
                if (arpGateSamplesRemaining == 0)
                    releaseArpVoices (false);
            }

            --arpSamplesUntilNextStep;
        }

        if constexpr (! isDrumFlavor())
        {
            pitchNow = expressionPitch.getNextValue();
            depthNow = expressionVibrato.getNextValue();
        }
        SampleModulationSums sampleModSums;
        float youngest = 1000.0f;
        float sum = 0.0f;
        [[maybe_unused]] float padSide = 0.0f;
        const auto voiceLimit = activeVoiceLimit();
        for (int voiceIndex = 0; voiceIndex < voiceLimit; ++voiceIndex)
        {
            auto& voice = voices[(size_t) voiceIndex];
            if (!voice.active) continue;
            if constexpr (buildFlavor() == InstrumentFlavor::advanced) youngest = juce::jmin (youngest, voice.noteAge);
           #if AIMS_LEAD_TEXTURE
            voice.textureVoice.side = 0.f;
           #endif
           #if AIMS_ADAGIO
            voice.desk.side = 0.f;
           #endif
            auto value = renderVoiceSample (voice, sampleModSums);
           #if AIMS_LEAD_TEXTURE
            padSide += voice.textureVoice.side * (voice.stopFade > 0 ? float (voice.stopFade) / fadeSamples : 1.f);
           #endif
           #if AIMS_ADAGIO
            padSide += voice.desk.side * (voice.stopFade > 0 ? float (voice.stopFade) / fadeSamples : 1.f);
           #endif
            if (voice.stopFade > 0)
            {
                value *= (float) voice.stopFade / fadeSamples;
                if (--voice.stopFade == 0) voice.active = false;
            }
            if constexpr (buildFlavor() == InstrumentFlavor::vec1DrumPad)
            {
                // Pan each sound before the kit filter. Zero keeps the
                // legacy mono sum and zero side energy, sample for sample.
                if (juce::isPositiveAndBelow (voice.externalPadIndex, vecPadCount))
                {
                    const float position = padPosition[(size_t) voice.externalPadIndex];
                    value *= padCentre[(size_t) voice.externalPadIndex];
                    padSide += position * value;
                }
            }
            sum += value;
        }

        const auto activeVoicesThisSample = juce::jmax (1, sampleModSums.activeVoices);
        currentFilterEnvPeak = sampleModSums.filterEnvPeak;
        lastAmpLevel = sampleModSums.ampEnvPeak;
        lastFilterLevel = sampleModSums.filterEnvPeak;

        const auto resonanceMod = sampleModSums.resonance / static_cast<float> (activeVoicesThisSample);
        const auto dynamicResonance = juce::jlimit (0.1f, 12.0f, renderParams.resonance + resonanceMod);
        const auto dynamicResonance2 = juce::jlimit (0.1f, 12.0f, renderParams.resonance2 + resonanceMod);

        const auto dynamicFilterEnvAmount = juce::jlimit (0.0f,
                                                          1.5f,
                                                          renderParams.filterEnvAmount
                                                              + (sampleModSums.filterEnvAmount / static_cast<float> (activeVoicesThisSample)));

        const auto averageNotePitch = sampleModSums.notePitch / static_cast<float> (activeVoicesThisSample);
        const auto keyFollowRatio = renderParams.keyFollow == 0.0f ? 1.0f : std::pow (2.0f, averageNotePitch * renderParams.keyFollow);

        auto cutoff = renderParams.cutoff;
        cutoff += currentFilterEnvPeak * dynamicFilterEnvAmount * 10000.0f;
        cutoff += sampleModSums.cutoff1 / static_cast<float> (activeVoicesThisSample);
        cutoff *= keyFollowRatio;
        cutoff = juce::jlimit (20.0f, maxCutoff, cutoff);

        auto cutoff2 = renderParams.cutoff2;
        cutoff2 += currentFilterEnvPeak * dynamicFilterEnvAmount * 6500.0f;
        cutoff2 += sampleModSums.cutoff2 / static_cast<float> (activeVoicesThisSample);
        cutoff2 *= keyFollowRatio;
        cutoff2 = juce::jlimit (20.0f, maxCutoff, cutoff2);

        if (! bypassFilter && renderParams.filter1Enabled)
        {
            if (leftFilter.getResonance() != dynamicResonance) leftFilter.setResonance (dynamicResonance);
            if (leftFilter.getCutoffFrequency() != cutoff) leftFilter.setCutoffFrequency (cutoff);
            if (renderParams.filterSlope > 0)
            {
                if (leftFilterCascade.getResonance() != dynamicResonance) leftFilterCascade.setResonance (dynamicResonance);
                if (leftFilterCascade.getCutoffFrequency() != cutoff) leftFilterCascade.setCutoffFrequency (cutoff);
            }
        }
        if (renderParams.filter2Enabled)
        {
            if (leftFilter2.getResonance() != dynamicResonance2) leftFilter2.setResonance (dynamicResonance2);
            if (leftFilter2.getCutoffFrequency() != cutoff2) leftFilter2.setCutoffFrequency (cutoff2);
            if (renderParams.filter2Slope > 0)
            {
                if (leftFilter2Cascade.getResonance() != dynamicResonance2) leftFilter2Cascade.setResonance (dynamicResonance2);
                if (leftFilter2Cascade.getCutoffFrequency() != cutoff2) leftFilter2Cascade.setCutoffFrequency (cutoff2);
            }
        }

        auto processSlope = [] (auto& firstStage, auto& secondStage, float input, int slopeIndex, int mode, float q) -> float
        {
            const float first = firstStage.processSample (0, input);
            const float stage1 = mode == 3 ? input - first / q : first;
            if (slopeIndex <= 0) return stage1;
            const float second = secondStage.processSample (0, stage1);
            const float stage2 = mode == 3 ? stage1 - second / q : second;
            return juce::jmap (filterCascadeBlendForSlope (slopeIndex), stage1, stage2);
        };

       #if AIMS_ADAGIO || AIMS_LEAD_TEXTURE
        // Apply both filters and their balance to the side component.
        // The default state keeps the original mono processing intact.
       #if AIMS_LEAD_TEXTURE
        const bool stereo = texture.amount > 0.f || texture.phase != 0.f;
       #else
        const bool stereo = renderParams.adagio[0] > 0.f;
       #endif
        if (stereo || padSide != 0.f)
        {
            auto filterSide = [&](auto& first, auto& cascade, int slope, int mode, float q, float hz)
            {
                if (first.getResonance() != q) first.setResonance (q);
                if (first.getCutoffFrequency() != hz) first.setCutoffFrequency (hz);
                if (slope > 0)
                {
                    if (cascade.getResonance() != q) cascade.setResonance (q);
                    if (cascade.getCutoffFrequency() != hz) cascade.setCutoffFrequency (hz);
                }
                return processSlope (first, cascade, padSide, slope, mode, q);
            };
            const auto first = (bypassFilter || ! renderParams.filter1Enabled) ? padSide :
                filterSide (rightFilter, rightFilterCascade, renderParams.filterSlope, mode1, dynamicResonance, cutoff);
            const auto second = renderParams.filter2Enabled ?
                filterSide (rightFilter2, rightFilter2Cascade, renderParams.filter2Slope, mode2, dynamicResonance2, cutoff2) : padSide;
            const auto balance = juce::jlimit (0.f, 1.f, renderParams.filterBalance +
                sampleModSums.filterBalance / float (activeVoicesThisSample));
            auto wet = renderParams.filter2Enabled ? (renderParams.filter1Enabled ?
                juce::jmap (balance, first, second) : second) : first;
            if constexpr (! supportsOffFilterChoice())
                wet += (padSide - wet) * juce::jmax (0.f, bypassBlend);
            padSide = wet;
        }
       #endif
        const auto filteredL = (bypassFilter || ! renderParams.filter1Enabled) ? sum
            : processSlope (leftFilter, leftFilterCascade, sum, renderParams.filterSlope, mode1, dynamicResonance);
        const auto filteredR = filteredL;
        auto mixedL = filteredL;
        auto mixedR = filteredR;
        if constexpr (! isDrumFlavor())
        {
            const auto filtered2L = renderParams.filter2Enabled
                ? processSlope (leftFilter2, leftFilter2Cascade, sum, renderParams.filter2Slope, mode2, dynamicResonance2) : sum;
            const auto filtered2R = filtered2L;

            if (renderParams.filter1Enabled && renderParams.filter2Enabled)
            {
                const auto balance = juce::jlimit (0.0f,
                                                   1.0f,
                                                   renderParams.filterBalance
                                                       + (sampleModSums.filterBalance / static_cast<float> (activeVoicesThisSample)));
                mixedL = juce::jmap (balance, filteredL, filtered2L);
                mixedR = juce::jmap (balance, filteredR, filtered2R);
            }
            else if (renderParams.filter2Enabled)
            {
                mixedL = filtered2L;
                mixedR = filtered2R;
            }
            else if (! renderParams.filter1Enabled)
            {
                mixedL = sum;
                mixedR = sum;
            }
        }

        if constexpr (! supportsOffFilterChoice())
        {
            // Keep the filter state warm so toggling back does not pop.
            const float target = renderParams.filterBypassed ? 1.0f : 0.0f;
            if (bypassBlend < 0.0f) bypassBlend = target;
            bypassBlend += juce::jlimit (-0.015625f, 0.015625f, target - bypassBlend);
            if (bypassBlend > 0.0f)
            {
                mixedL += (sum - mixedL) * bypassBlend;
                mixedR += (sum - mixedR) * bypassBlend;
            }
        }

        if constexpr (buildFlavor() == InstrumentFlavor::vec1DrumPad)
        {
            if (! bypassFilter && renderParams.filter1Enabled)
            {
                const auto follow = [&] (auto& filter) {
                    if (filter.getResonance() != dynamicResonance) filter.setResonance (dynamicResonance);
                    if (filter.getCutoffFrequency() != cutoff) filter.setCutoffFrequency (cutoff);
                };
                follow (rightFilter);
                if (renderParams.filterSlope > 0) follow (rightFilterCascade);
                const float side = processSlope (rightFilter, rightFilterCascade, padSide, renderParams.filterSlope, mode1, dynamicResonance);
                if constexpr (! supportsOffFilterChoice())
                    padSide = side + (padSide - side) * bypassBlend;
                else padSide = side;
            }
            mixedL -= padSide;
            mixedR += padSide;
        }
       #if AIMS_ADAGIO || AIMS_LEAD_TEXTURE
        mixedL -= padSide;
        mixedR += padSide;
       #endif
        if constexpr (buildFlavor() == InstrumentFlavor::advanced)
            mixedL = mixedR = tract.process (mixedL, renderParams.vx, youngest, static_cast<float> (currentSampleRate));

        const auto panorama = juce::jlimit (-1.0f,
                                            1.0f,
                                            renderParams.panorama
                                                + (sampleModSums.panorama / static_cast<float> (activeVoicesThisSample)));
        const auto panLeftGain = juce::jlimit (0.0f, 1.0f, panorama <= 0.0f ? 1.0f : 1.0f - panorama);
        const auto panRightGain = juce::jlimit (0.0f, 1.0f, panorama >= 0.0f ? 1.0f : 1.0f + panorama);
        mixedL *= panLeftGain;
        mixedR *= panRightGain;
       #if AIMS_LEAD_TEXTURE
        texture.balance (mixedL, mixedR);
       #endif

        buffer.setSample (0, sample, mixedL);
        buffer.setSample (1, sample, mixedR);

        blockFxMixMod += sampleModSums.fxMix / static_cast<float> (activeVoicesThisSample);
        blockFxIntensityMod += sampleModSums.fxIntensity / static_cast<float> (activeVoicesThisSample);
        blockDelaySendMod += sampleModSums.delaySend / static_cast<float> (activeVoicesThisSample);
        blockDelayTimeMod += sampleModSums.delayTime / static_cast<float> (activeVoicesThisSample);
        blockDelayFeedbackMod += sampleModSums.delayFeedback / static_cast<float> (activeVoicesThisSample);
        blockReverbMixMod += sampleModSums.reverbMix / static_cast<float> (activeVoicesThisSample);
        blockReverbTimeMod += sampleModSums.reverbTime / static_cast<float> (activeVoicesThisSample);
        blockReverbDampingMod += sampleModSums.reverbDamping / static_cast<float> (activeVoicesThisSample);
        blockLowEqGainMod += sampleModSums.lowEqGain / static_cast<float> (activeVoicesThisSample);
        blockLowEqFreqMod += sampleModSums.lowEqFreq / static_cast<float> (activeVoicesThisSample);
        blockLowEqQMod += sampleModSums.lowEqQ / static_cast<float> (activeVoicesThisSample);
        blockMidEqGainMod += sampleModSums.midEqGain / static_cast<float> (activeVoicesThisSample);
        blockMidEqFreqMod += sampleModSums.midEqFreq / static_cast<float> (activeVoicesThisSample);
        blockMidEqQMod += sampleModSums.midEqQ / static_cast<float> (activeVoicesThisSample);
        blockHighEqGainMod += sampleModSums.highEqGain / static_cast<float> (activeVoicesThisSample);
        blockHighEqFreqMod += sampleModSums.highEqFreq / static_cast<float> (activeVoicesThisSample);
        blockHighEqQMod += sampleModSums.highEqQ / static_cast<float> (activeVoicesThisSample);
        blockMasterLevelMod += sampleModSums.masterLevel / static_cast<float> (activeVoicesThisSample);

        lfo1Phase = wrapCycle (lfo1Phase + renderParams.lfo1Rate / static_cast<float> (currentSampleRate));
        lfo2Phase = wrapCycle (lfo2Phase + renderParams.lfo2Rate / static_cast<float> (currentSampleRate));
        lfo3Phase = wrapCycle (lfo3Phase + renderParams.rhythmGateRate / static_cast<float> (currentSampleRate));
    }

    while (hasMidi)
    {
        handleMidiMessage (nextMidiMessage);
        hasMidi = midiIterator.getNextEvent (nextMidiMessage, nextMidiSample);
    }

    if constexpr (!isDrumFlavor())
    {
        if constexpr (buildFlavor() == InstrumentFlavor::advanced)
        {
            const auto invSamples = buffer.getNumSamples() > 0 ? 1.0f / static_cast<float> (buffer.getNumSamples()) : 0.0f;
            renderParams.fxMix = juce::jlimit (0.0f, 1.0f, renderParams.fxMix + blockFxMixMod * invSamples);
            renderParams.fxIntensity = juce::jlimit (0.0f, 1.0f, renderParams.fxIntensity + blockFxIntensityMod * invSamples);
            renderParams.delaySend = juce::jlimit (0.0f, 1.0f, renderParams.delaySend + blockDelaySendMod * invSamples);
            renderParams.delayTimeSec = juce::jlimit (0.05f, 1.2f, renderParams.delayTimeSec + blockDelayTimeMod * invSamples);
            renderParams.delayFeedback = juce::jlimit (0.0f, 0.92f, renderParams.delayFeedback + blockDelayFeedbackMod * invSamples);
            renderParams.reverbMix = juce::jlimit (0.0f, 1.0f, renderParams.reverbMix + blockReverbMixMod * invSamples);
            renderParams.reverbTime = juce::jlimit (0.1f, 1.0f, renderParams.reverbTime + blockReverbTimeMod * invSamples);
            renderParams.reverbDamping = juce::jlimit (0.0f, 1.0f, renderParams.reverbDamping + blockReverbDampingMod * invSamples);
            renderParams.lowEqGainDb = juce::jlimit (-16.0f, 16.0f, renderParams.lowEqGainDb + blockLowEqGainMod * invSamples);
            renderParams.lowEqFreq = juce::jlimit (40.0f, 1200.0f, renderParams.lowEqFreq + blockLowEqFreqMod * invSamples);
            renderParams.lowEqQ = juce::jlimit (0.3f, 2.5f, renderParams.lowEqQ + blockLowEqQMod * invSamples);
            renderParams.midEqGainDb = juce::jlimit (-16.0f, 16.0f, renderParams.midEqGainDb + blockMidEqGainMod * invSamples);
            renderParams.midEqFreq = juce::jlimit (120.0f, 8000.0f, renderParams.midEqFreq + blockMidEqFreqMod * invSamples);
            renderParams.midEqQ = juce::jlimit (0.3f, 8.0f, renderParams.midEqQ + blockMidEqQMod * invSamples);
            renderParams.highEqGainDb = juce::jlimit (-16.0f, 16.0f, renderParams.highEqGainDb + blockHighEqGainMod * invSamples);
            renderParams.highEqFreq = juce::jlimit (1200.0f, 16000.0f, renderParams.highEqFreq + blockHighEqFreqMod * invSamples);
            renderParams.highEqQ = juce::jlimit (0.3f, 2.5f, renderParams.highEqQ + blockHighEqQMod * invSamples);
            renderParams.masterLevel = juce::jlimit (0.0f, 1.5f, renderParams.masterLevel + blockMasterLevelMod * invSamples);
        }

        applyAdvancedEffects (buffer);
        if constexpr (buildFlavor() == InstrumentFlavor::padSynth)
        {
            if (padOutputGain < 0.0f) padOutputGain = renderParams.padGain;
            if (padOutputGain != 1.0f || renderParams.padGain != 1.0f)
                buffer.applyGainRamp (0, buffer.getNumSamples(), padOutputGain, renderParams.padGain);
            padOutputGain = renderParams.padGain;
        }
        if constexpr (buildFlavor() == InstrumentFlavor::advanced)
            buffer.applyGain (juce::jlimit (0.0f, 1.5f, renderParams.masterLevel));
        if constexpr (buildFlavor() == InstrumentFlavor::saxophone)
            buffer.applyGain (0.65f); // Headroom for the normalized tenor multisamples.
    }
    // Metering must never wait on a painter or wake the message thread.
    if (editorMeterActive.load (std::memory_order_relaxed))
    {
        editorEnvelope[0].store (lastAmpLevel,std::memory_order_relaxed);
        editorEnvelope[1].store (lastFilterLevel,std::memory_order_relaxed);
        editorFeed.push (buffer,juce::roundToInt (currentSampleRate));
        for (int ch = 0; ch < juce::jmin (2, buffer.getNumChannels()); ++ch)
        {
            auto& peak = editorPeaks[static_cast<size_t> (ch)];
            const float value = buffer.getMagnitude (ch, 0, buffer.getNumSamples());
            if (value > peak.load (std::memory_order_relaxed))
                peak.store (value, std::memory_order_relaxed);
        }
    }

}

void AdvancedVSTiAudioProcessor::applyAdvancedEffects (juce::AudioBuffer<float>& buffer)
{
    auto* left = buffer.getWritePointer (0);
    auto* right = buffer.getWritePointer (1);
    const auto numSamples = buffer.getNumSamples();
    const auto fxMix = juce::jlimit (0.0f, 1.0f, renderParams.fxMix);
    const auto fxRate = juce::jlimit (0.02f, 12.0f, renderParams.fxRate);
    const auto fxColour = juce::jlimit (0.0f, 1.0f, renderParams.fxColour);
    const auto fxSpread = juce::jlimit (0.0f, 1.0f, renderParams.fxSpread);
    const auto delaySend = juce::jlimit (0.0f, 1.0f, renderParams.delaySend);
    const auto reverbMix = juce::jlimit (0.0f, 1.0f, renderParams.reverbMix);
    const auto feedback = juce::jlimit (0.0f, 0.95f, renderParams.delayFeedback);
    if constexpr (buildFlavor() != InstrumentFlavor::advanced)
        if (fxMix <= 0.0001f && reverbMix <= 0.0001f && delaySend <= 0.0001f) return;
    // A biased nonlinearity must return zero for zero input.
    const float driveOffset = std::tanh ((fxSpread * 0.6f - 0.3f) * (1.2f + renderParams.fxIntensity * 10.0f));
    const float colourOffset = std::tanh ((fxSpread * 0.9f - 0.45f) * (1.2f + renderParams.fxIntensity * 4.8f));

    if (fxMix > 0.0001f && renderParams.fxType == 3)
    {
        const auto chorusRate = juce::jlimit (0.05f, 6.0f, fxRate);
        const auto chorusDepth = juce::jlimit (0.05f, 0.95f, 0.18f + renderParams.fxIntensity * 0.65f + fxSpread * 0.08f);
        const auto chorusDelay = 5.0f + fxColour * 11.0f;
        const auto chorusFeedback = juce::jlimit (-0.25f, 0.6f, -0.05f + fxSpread * 0.55f);
        chorusLeft.setRate (chorusRate);
        chorusRight.setRate (chorusRate * (1.02f + fxSpread * 0.05f));
        chorusLeft.setDepth (chorusDepth);
        chorusRight.setDepth (juce::jlimit (0.05f, 0.95f, chorusDepth * (0.96f + fxSpread * 0.06f)));
        chorusLeft.setCentreDelay (chorusDelay);
        chorusRight.setCentreDelay (chorusDelay + 0.8f + fxSpread * 2.2f);
        chorusLeft.setFeedback (chorusFeedback);
        chorusRight.setFeedback (chorusFeedback * 0.92f);
    }

    if (fxMix > 0.0001f && renderParams.fxType == 5)
    {
        const auto flangerRate = juce::jlimit (0.03f, 3.0f, fxRate * 0.55f);
        const auto flangerDepth = juce::jlimit (0.08f, 0.98f, 0.22f + renderParams.fxIntensity * 0.72f);
        const auto flangerDelay = 0.7f + fxColour * 4.6f;
        const auto flangerFeedback = juce::jlimit (-0.85f, 0.85f, fxSpread * 1.4f - 0.7f);
        flangerLeft.setRate (flangerRate);
        flangerRight.setRate (flangerRate * (1.04f + fxSpread * 0.08f));
        flangerLeft.setDepth (flangerDepth);
        flangerRight.setDepth (juce::jlimit (0.08f, 0.98f, flangerDepth * (0.94f + fxSpread * 0.08f)));
        flangerLeft.setCentreDelay (flangerDelay);
        flangerRight.setCentreDelay (flangerDelay + 0.35f + fxSpread * 1.2f);
        flangerLeft.setFeedback (flangerFeedback);
        flangerRight.setFeedback (flangerFeedback * 0.95f);
    }

    if (fxMix > 0.0001f && renderParams.fxType == 4)
    {
        const auto phaserRate = juce::jlimit (0.03f, 5.0f, fxRate * 0.7f);
        const auto phaserDepth = juce::jlimit (0.05f, 0.95f, 0.18f + renderParams.fxIntensity * 0.68f);
        const auto phaserCentre = 180.0f + fxColour * 2600.0f;
        const auto phaserFeedback = juce::jlimit (-0.6f, 0.78f, fxSpread * 1.05f - 0.18f);
        phaserLeft.setRate (phaserRate);
        phaserRight.setRate (phaserRate * (1.03f + fxSpread * 0.04f));
        phaserLeft.setDepth (phaserDepth);
        phaserRight.setDepth (juce::jlimit (0.05f, 0.95f, phaserDepth * (0.97f + fxSpread * 0.05f)));
        phaserLeft.setCentreFrequency (phaserCentre);
        phaserRight.setCentreFrequency (phaserCentre * (1.08f + fxSpread * 0.08f));
        phaserLeft.setFeedback (phaserFeedback);
        phaserRight.setFeedback (phaserFeedback * 0.94f);
    }

    juce::Reverb::Parameters reverbParams;
    reverbParams.roomSize = juce::jlimit (0.05f, 1.0f, renderParams.reverbTime);
    reverbParams.damping = juce::jlimit (0.0f, 1.0f, renderParams.reverbDamping);
    reverbParams.wetLevel = 1.0f;
    reverbParams.dryLevel = 0.0f;
    reverbParams.width = 0.8f;
    reverbParams.freezeMode = 0.0f;
    reverb.setParameters (reverbParams);

    if constexpr (buildFlavor() == InstrumentFlavor::advanced)
        refreshEqFiltersIfNeeded();

    if (fxMix > 0.0001f)
    {
        if (renderParams.fxType == 3 || renderParams.fxType == 4 || renderParams.fxType == 5)
        {
            ensureWetScratchBufferSize (2, numSamples);
            wetScratchBuffer.copyFrom (0, 0, buffer, 0, 0, numSamples);
            wetScratchBuffer.copyFrom (1, 0, buffer, 1, 0, numSamples);
            auto wetBlock = juce::dsp::AudioBlock<float> (wetScratchBuffer).getSubBlock (0, (size_t) numSamples);
            auto leftBlock = wetBlock.getSingleChannelBlock (0);
            auto rightBlock = wetBlock.getSingleChannelBlock (1);
            juce::dsp::ProcessContextReplacing<float> leftContext (leftBlock);
            juce::dsp::ProcessContextReplacing<float> rightContext (rightBlock);

            if (renderParams.fxType == 4)
            {
                phaserLeft.process (leftContext);
                phaserRight.process (rightContext);
            }
            else if (renderParams.fxType == 3)
            {
                chorusLeft.process (leftContext);
                chorusRight.process (rightContext);
            }
            else
            {
                flangerLeft.process (leftContext);
                flangerRight.process (rightContext);
            }

            const auto* wetLeft = wetScratchBuffer.getReadPointer (0);
            const auto* wetRight = wetScratchBuffer.getReadPointer (1);
            for (int sample = 0; sample < numSamples; ++sample)
            {
                left[sample] = juce::jmap (fxMix, left[sample], wetLeft[sample]);
                right[sample] = juce::jmap (fxMix, right[sample], wetRight[sample]);
            }
        }
        else
        {
            for (int sample = 0; sample < numSamples; ++sample)
            {
                const auto dryL = left[sample];
                const auto dryR = right[sample];
                float wetL = dryL;
                float wetR = dryR;

                switch (renderParams.fxType)
                {
                    case 1:
                    {
                        const auto drive = 1.2f + renderParams.fxIntensity * 10.0f;
                        const auto bias = fxSpread * 0.6f - 0.3f;
                        const auto shape = 0.35f + fxColour * 0.65f;
                        const auto drivenL = std::tanh ((dryL + bias) * drive) - driveOffset;
                        const auto drivenR = std::tanh ((dryR + bias) * drive) - driveOffset;
                        wetL = juce::jlimit (-1.2f, 1.2f, drivenL * (0.7f + shape * 0.45f) + dryL * (0.4f - shape * 0.2f));
                        wetR = juce::jlimit (-1.2f, 1.2f, drivenR * (0.7f + shape * 0.45f) + dryR * (0.4f - shape * 0.2f));
                        break;
                    }
                    case 2:
                    {
                        const auto color = fxColour * 2.0f - 1.0f;
                        const auto bias = fxSpread * 0.9f - 0.45f;
                        const auto shapeDrive = 1.2f + renderParams.fxIntensity * 4.8f;
                        const auto charL = std::tanh ((dryL + bias) * shapeDrive) - colourOffset + color * dryL * std::abs (dryL) * 0.6f;
                        const auto charR = std::tanh ((dryR + bias) * shapeDrive) - colourOffset + color * dryR * std::abs (dryR) * 0.6f;
                        wetL = juce::jlimit (-1.2f, 1.2f, charL);
                        wetR = juce::jlimit (-1.2f, 1.2f, charR);
                        break;
                    }
                    case 6:
                    {
                        const auto modFreq = 8.0f + fxRate * 180.0f + fxColour * 520.0f;
                        const auto stereoPhase = 0.15f + fxSpread * 1.8f;
                        const float phase = twoPi * static_cast<float> (fxPhase);
                        fxPhase += modFreq / currentSampleRate;
                        fxPhase -= std::floor (fxPhase);
                        const auto mod = std::sin (phase);
                        wetL = dryL * mod;
                        wetR = dryR * std::cos (phase + stereoPhase);
                        break;
                    }
                    case 7:
                    {
                        const auto shiftHz = 10.0f + fxRate * 120.0f + fxColour * 1800.0f;
                        const auto stereoOffset = 1.0f + fxSpread * 0.18f;
                        // Maintain the carrier across arbitrary block splits. The previous
                        // asin/phase expression generated a tone even with no active notes.
                        wetL = dryL * std::cos (twoPi * static_cast<float> (fxPhase));
                        wetR = dryR * std::cos (twoPi * static_cast<float> (fxPhaseRight));
                        fxPhase += shiftHz / currentSampleRate;
                        fxPhaseRight += (shiftHz * stereoOffset) / currentSampleRate;
                        fxPhase -= std::floor (fxPhase);
                        fxPhaseRight -= std::floor (fxPhaseRight);
                        break;
                    }
                    default:
                        break;
                }

                left[sample] = juce::jmap (fxMix, dryL, wetL);
                right[sample] = juce::jmap (fxMix, dryR, wetR);
            }
        }
    }

    if constexpr (buildFlavor() == InstrumentFlavor::advanced)
    {
        for (int sample = 0; sample < numSamples; ++sample)
        {
            left[sample] = lowEqLeft.processSample (left[sample]);
            right[sample] = lowEqRight.processSample (right[sample]);
            left[sample] = midEqLeft.processSample (left[sample]);
            right[sample] = midEqRight.processSample (right[sample]);
            left[sample] = highEqLeft.processSample (left[sample]);
            right[sample] = highEqRight.processSample (right[sample]);
        }
    }

    if (delaySend > 0.0001f && delayBuffer.getNumSamples() > 0)
    {
        const auto delaySamples = juce::jlimit (1, delayBuffer.getNumSamples() - 1,
                                                juce::roundToInt (renderParams.delayTimeSec * static_cast<float> (currentSampleRate)));
        const auto bufferSize = delayBuffer.getNumSamples();
        auto* delayLeft = delayBuffer.getWritePointer (0);
        auto* delayRight = delayBuffer.getWritePointer (1);

        for (int sample = 0; sample < numSamples; ++sample)
        {
            const auto readPosition = (delayWritePosition + bufferSize - delaySamples) % bufferSize;
            const auto wetL = delayLeft[readPosition];
            const auto wetR = delayRight[readPosition];
            const auto inputL = left[sample];
            const auto inputR = right[sample];

            delayLeft[delayWritePosition] = inputL * delaySend + wetL * feedback;
            delayRight[delayWritePosition] = inputR * delaySend + wetR * feedback;

            left[sample] = inputL + wetL;
            right[sample] = inputR + wetR;
            delayWritePosition = (delayWritePosition + 1) % bufferSize;
        }
    }

    if (reverbMix > 0.0001f)
    {
        ensureWetScratchBufferSize (2, numSamples);
        wetScratchBuffer.copyFrom (0, 0, buffer, 0, 0, numSamples);
        wetScratchBuffer.copyFrom (1, 0, buffer, 1, 0, numSamples);
        reverb.processStereo (wetScratchBuffer.getWritePointer (0), wetScratchBuffer.getWritePointer (1), numSamples);

        buffer.applyGain (1.0f - reverbMix);
        buffer.addFrom (0, 0, wetScratchBuffer, 0, 0, numSamples, reverbMix);
        buffer.addFrom (1, 0, wetScratchBuffer, 1, 0, numSamples, reverbMix);
    }
}

void AdvancedVSTiAudioProcessor::ensureWetScratchBufferSize (int numChannels, int numSamples)
{
    if (wetScratchBuffer.getNumChannels() >= numChannels && wetScratchBuffer.getNumSamples() >= numSamples)
        return;

    wetScratchBuffer.setSize (numChannels, numSamples, false, false, true);
}

void AdvancedVSTiAudioProcessor::refreshEqFiltersIfNeeded()
{
    const auto lowEqFreq = juce::jlimit (40.0f, 1200.0f, renderParams.lowEqFreq);
    const auto lowEqQ = juce::jlimit (0.3f, 2.5f, renderParams.lowEqQ);
    const auto midEqFreq = juce::jlimit (120.0f, 8000.0f, renderParams.midEqFreq);
    const auto midEqQ = juce::jlimit (0.3f, 8.0f, renderParams.midEqQ);
    const auto highEqFreq = juce::jlimit (1200.0f, 16000.0f, renderParams.highEqFreq);
    const auto highEqQ = juce::jlimit (0.3f, 2.5f, renderParams.highEqQ);

    if (cachedEqSettings.valid
        && std::abs (cachedEqSettings.sampleRate - currentSampleRate) <= 0.5
        && nearlyEqual (cachedEqSettings.lowEqGainDb, renderParams.lowEqGainDb)
        && nearlyEqual (cachedEqSettings.lowEqFreq, lowEqFreq)
        && nearlyEqual (cachedEqSettings.lowEqQ, lowEqQ)
        && nearlyEqual (cachedEqSettings.midEqGainDb, renderParams.midEqGainDb)
        && nearlyEqual (cachedEqSettings.midEqFreq, midEqFreq)
        && nearlyEqual (cachedEqSettings.midEqQ, midEqQ)
        && nearlyEqual (cachedEqSettings.highEqGainDb, renderParams.highEqGainDb)
        && nearlyEqual (cachedEqSettings.highEqFreq, highEqFreq)
        && nearlyEqual (cachedEqSettings.highEqQ, highEqQ))
    {
        return;
    }

    auto lowCoefficients = juce::dsp::IIR::ArrayCoefficients<float>::makeLowShelf (currentSampleRate,
                                                                              lowEqFreq,
                                                                              lowEqQ,
                                                                              juce::Decibels::decibelsToGain (renderParams.lowEqGainDb));
    auto midCoefficients = juce::dsp::IIR::ArrayCoefficients<float>::makePeakFilter (currentSampleRate,
                                                                                midEqFreq,
                                                                                midEqQ,
                                                                                juce::Decibels::decibelsToGain (renderParams.midEqGainDb));
    auto highCoefficients = juce::dsp::IIR::ArrayCoefficients<float>::makeHighShelf (currentSampleRate,
                                                                                highEqFreq,
                                                                                highEqQ,
                                                                                juce::Decibels::decibelsToGain (renderParams.highEqGainDb));

    *lowEqLeft.coefficients = lowCoefficients;
    *lowEqRight.coefficients = lowCoefficients;
    *midEqLeft.coefficients = midCoefficients;
    *midEqRight.coefficients = midCoefficients;
    *highEqLeft.coefficients = highCoefficients;
    *highEqRight.coefficients = highCoefficients;

    cachedEqSettings.valid = true;
    cachedEqSettings.sampleRate = currentSampleRate;
    cachedEqSettings.lowEqGainDb = renderParams.lowEqGainDb;
    cachedEqSettings.lowEqFreq = lowEqFreq;
    cachedEqSettings.lowEqQ = lowEqQ;
    cachedEqSettings.midEqGainDb = renderParams.midEqGainDb;
    cachedEqSettings.midEqFreq = midEqFreq;
    cachedEqSettings.midEqQ = midEqQ;
    cachedEqSettings.highEqGainDb = renderParams.highEqGainDb;
    cachedEqSettings.highEqFreq = highEqFreq;
    cachedEqSettings.highEqQ = highEqQ;
}

void AdvancedVSTiAudioProcessor::applyEnvelopeSettings()
{
    for (auto& voice : voices)
    {
        voice.ampEnv.setParameters (renderParams.ampEnv, renderParams.logEnv, renderParams.contour);
        voice.filterEnv.setParameters (renderParams.filterEnv, renderParams.logEnv, renderParams.contour);
    }
    setExpressionTargets();
}

juce::AudioProcessorEditor* AdvancedVSTiAudioProcessor::createEditor()
{
    return new AdvancedVSTiAudioProcessorEditor (*this);
}

void AdvancedVSTiAudioProcessor::getStateInformation (juce::MemoryBlock& destData)
{
    if (juce::MessageManager::getInstance()->isThisTheMessageThread())
        handleUpdateNowIfNeeded();
    auto state = apvts.copyState();
    state.setProperty ("STATE_VERSION", pluginStateVersion, nullptr);
    if constexpr (buildFlavor() == InstrumentFlavor::vec1DrumPad)
        state.setProperty ("KIT_REVISION", 3, nullptr);
    std::unique_ptr<juce::XmlElement> xml (state.createXml());
    copyXmlToBinary (*xml, destData);
}

void AdvancedVSTiAudioProcessor::setStateInformation (const void* data, int sizeInBytes)
{
    std::unique_ptr<juce::XmlElement> xmlState (getXmlFromBinary (data, sizeInBytes));
    if (xmlState != nullptr && xmlState->hasTagName (apvts.state.getType()))
    {
        auto restoredState = juce::ValueTree::fromXml (*xmlState);
       #if AIMS_LEAD_TEXTURE
        for (const auto& spec : mutagen::texture::controls)
            if (! restoredState.getChildWithProperty ("id", spec.id).isValid())
            {
                juce::ValueTree param ("PARAM");
                param.setProperty ("id", spec.id, nullptr);
                param.setProperty ("value", spec.initial, nullptr);
                restoredState.addChild (param, -1, nullptr);
            }
       #endif
       #if AIMS_STRIKE_FM
        for (const auto& spec : mutagen::strike::controls)
            if (! restoredState.getChildWithProperty ("id", spec.id).isValid())
            {
                juce::ValueTree param ("PARAM");
                param.setProperty ("id", spec.id, nullptr);
                param.setProperty ("value", spec.initial, nullptr);
                restoredState.addChild (param, -1, nullptr);
            }
       #endif
       #if AIMS_ADAGIO
        for (const auto& spec : mutagen::adagio::controls)
            if (! restoredState.getChildWithProperty ("id", spec.id).isValid())
            {
                juce::ValueTree param ("PARAM");
                param.setProperty ("id", spec.id, nullptr);
                param.setProperty ("value", spec.initial, nullptr);
                restoredState.addChild (param, -1, nullptr);
            }
       #endif
       #if AIMS_INSTRUMENT_FLAVOR == 12
        if (! restoredState.getChildWithProperty ("id", "SECBOW").isValid())
        {
            juce::ValueTree bow ("PARAM");
            bow.setProperty ("id", "SECBOW", nullptr);
            bow.setProperty ("value", 0.f, nullptr);
            restoredState.addChild (bow, -1, nullptr);
        }
       #endif
       #if AIMS_INSTRUMENT_FLAVOR == 20
        // Loading a legacy project into a previously edited instance
        // must restore the original two-voice sound.
        if (! restoredState.getChildWithProperty ("id", "ACDEPTH").isValid())
        {
            juce::ValueTree depth ("PARAM");
            depth.setProperty ("id", "ACDEPTH", nullptr);
            depth.setProperty ("value", 0.f, nullptr);
            restoredState.addChild (depth, -1, nullptr);
        }
       #endif
        if constexpr (! isDrumFlavor())
        {
            mutagen::tone::migrate (restoredState);
            mutagen::harmonic::migrate (restoredState);
        }
       #if defined(MUTAGEN_RECORDED_VOICES)
        mutagen::recital::migrate (restoredState);
       #endif
        if constexpr (isDrumFlavor())
        {
            const auto savedStateVersion = static_cast<int> (restoredState.getProperty ("STATE_VERSION", 1));
            if (savedStateVersion < pluginStateVersion)
                migrateLegacyDrumFilterChoice (restoredState);
        }

        parameterEpoch.fetch_add (1);
        suppressPresetCallback.store (true);
        pendingPresetIndex.store (-1);
        // Older sessions used fixed pad coloration and no output boost.
        // A new parameter missing in old XML must not inherit the last preset.
        for (const auto* id : { "AUTOMATIONBYPASS", "FILTERBYPASS", "PADGAIN", "PADMOTION", "PADBODY", "PADAIR",
                                "LOGENV", "OSCTONE", "GLIDEMODE", "MONOENABLE", "PORTAMENTO", "BENDRANGE", "PITCHOFFSET",
                                "VIBRATE", "VIBDEPTH", "VIBDELAY", "VIBFADE", "WHEELDEPTH", "STACKVOICES", "STACKPHASE",
                                "SESSIONVOICE", "OSCFULLNOTE",
                                "VXON", "VXMIX", "VXMODE", "VXVOWEL", "VXSHIFT", "VXQ", "VXAIR", "VXGRIT", "VXF1", "VXG1", "VXF2", "VXG2", "VXF3", "VXG3", "VXF4", "VXG4", "VXNF", "VXNQ", "VXND", "VXPF", "VXPG", "VXT", "VXSHAPE", "VXMOD", "VXPUSH" })
            if (auto* param = apvts.getParameter (id))
                if (! restoredState.getChildWithProperty ("id", id).isValid())
                {
                    juce::ValueTree node ("PARAM");
                    node.setProperty ("id", id, nullptr);
                    auto initial = param->convertFrom0to1 (param->getDefaultValue());
                    if (juce::String (id) == "LOGENV" || juce::String (id) == "OSCTONE") initial = 0.0f;
                    if (buildFlavor() == InstrumentFlavor::advanced && juce::String (id) == "GLIDEMODE")
                        initial = 3.0f; // Preserve the original asymptotic mono glide.
                    node.setProperty ("value", initial, nullptr);
                    restoredState.addChild (node, -1, nullptr);
                }
        if constexpr (buildFlavor() == InstrumentFlavor::vec1DrumPad)
        {
            const auto restoreZero = [&restoredState] (const juce::String& id)
            {
                if (restoredState.getChildWithProperty ("id", id).isValid()) return;
                juce::ValueTree node ("PARAM");
                node.setProperty ("id", id, nullptr);
                node.setProperty ("value", 0.0f, nullptr);
                restoredState.addChild (node, -1, nullptr);
            };
            restoreZero ("VECKIT");
            restoreZero ("VECCONSOLE");
            restoreZero ("VECROOM");
            restoreZero ("VECCONCERT");
            for (const auto& control : mutagen::kick::controls)
                if (! restoredState.getChildWithProperty ("id", control.id).isValid())
                {
                    juce::ValueTree node ("PARAM");
                    node.setProperty ("id", control.id, nullptr);
                    node.setProperty ("value", control.initial, nullptr);
                    restoredState.addChild (node, -1, nullptr);
                }
            for (int pad=mutagen::percussion::first; pad<=mutagen::percussion::last; ++pad)
                for (size_t i=0; i<std::size(mutagen::percussion::controls); ++i)
                {
                    const juce::String id (mutagen::percussion::id (pad,i));
                    if (restoredState.getChildWithProperty ("id",id).isValid()) continue;
                    juce::ValueTree node ("PARAM");
                    node.setProperty ("id",id,nullptr);
                    node.setProperty ("value",mutagen::percussion::controls[i].initial,nullptr);
                    restoredState.addChild (node,-1,nullptr);
                }
            // A legacy kit has no modal layer. Restore every coefficient
            // as well as disconnecting its pads when opening older states.
            for (int pad=0;pad<vecPadCount;++pad)
                restoreZero (juce::String(mutagen::modes::assignment(pad)));
            for (int bank=0;bank<mutagen::modes::banks;++bank)
                for (int i=0;i<mutagen::modes::size;++i)
                {
                    const juce::String id (mutagen::modes::id(bank,i));
                    if (restoredState.getChildWithProperty ("id",id).isValid()) continue;
                    juce::ValueTree node ("PARAM");
                    node.setProperty ("id",id,nullptr);
                    node.setProperty ("value",mutagen::modes::control(bank,i).initial,nullptr);
                    restoredState.addChild (node,-1,nullptr);
                }
            // APVTS stores an integer choice. Preserve both the original local
            // switch and the positions of the four early machine models.
            const auto revision = static_cast<int> (restoredState.getProperty ("KIT_REVISION", 1));
            if (revision < 3)
            {
                auto oldKit = restoredState.getChildWithProperty ("id", "VECKIT");
                auto value = (float) oldKit.getProperty ("value", 0);
                if (value > .5f)
                    oldKit.setProperty ("value", revision < 2 ? (float) localKit : value * 2.f, nullptr);
            }
            for (int pad = 0; pad < vecPadCount; ++pad)
            {
                restoreZero (linnVariantId (pad));
                restoreZero (padTuningId (pad));
                restoreZero (padAttackId (pad));
                restoreZero (padPanId (pad));
                restoreZero (personalPadId (pad));
            }
        }
        apvts.replaceState (restoredState);
        if constexpr (buildFlavor() != InstrumentFlavor::vec1DrumPad)
            currentProgramIndex.store (paramIndex (apvts, "PRESET"));
        suppressPresetCallback.store (false);
        parameterEpoch.fetch_add (1);
        paramsDirty.store (true);
    }
}

juce::AudioProcessorValueTreeState::ParameterLayout AdvancedVSTiAudioProcessor::createParameterLayout()
{
    std::vector<std::unique_ptr<juce::RangedAudioParameter>> params;

    int oscDefault = 0;
    int polyphonyDefault = voiceLimitForFlavor();
    int unisonDefault = 1;
    float detuneDefault = 0.1f;
    float fmDefault = 0.0f;
    float syncDefault = 0.0f;
    float gateDefault = 8.0f;
    float portamentoDefault = 0.0f;
    float osc1SemitoneDefault = 0.0f;
    float osc1DetuneDefault = 0.0f;
    float osc1PulseWidthDefault = 0.5f;
    int osc2TypeDefault = 1;
    float osc2SemitoneDefault = 0.0f;
    float osc2DetuneDefault = 0.02f;
    float osc2PulseWidthDefault = 0.5f;
    int osc3TypeDefault = static_cast<int> (OscType::square);
    float osc3SemitoneDefault = -12.0f;
    float osc3DetuneDefault = 0.0f;
    float osc3PulseWidthDefault = 0.5f;
    float osc2MixDefault = 0.35f;
    float subOscLevelDefault = 0.0f;
    float noiseLevelDefault = 0.0f;
    float ringModDefault = 0.0f;

    float ampAttackDefault = 0.01f;
    float ampDecayDefault = 0.2f;
    float ampSustainDefault = 0.8f;
    float ampReleaseDefault = 0.4f;

    float filtAttackDefault = 0.02f;
    float filtDecayDefault = 0.3f;
    float filtSustainDefault = 0.6f;
    float filtReleaseDefault = 0.4f;
    float envCurveDefault = 0.0f;

    int filterTypeDefault = 0;
    int filterSlopeDefault = 0;
    int filter2TypeDefault = 0;
    int filter2SlopeDefault = 0;
    float masterLevelDefault = 1.0f;
    float cutoffDefault = 1200.0f;
    float cutoff2Default = 2400.0f;
    float resonanceDefault = 0.4f;
    float resonance2Default = 0.4f;
    float resonanceMax = 10.0f;
    float filterEnvAmountDefault = 0.5f;
    float filterBalanceDefault = 0.0f;
    float panoramaDefault = 0.0f;
    float keyFollowDefault = 0.0f;
    int sampleBankDefault = 0;
    float sampleStartDefault = 0.0f;
    float sampleEndDefault = 1.0f;

    float lfo1RateDefault = 2.0f;
    int lfo1ShapeDefault = 0;
    bool lfo1EnvModeDefault = false;
    float lfo1AmountDefault = 0.0f;
    int lfo1DestinationDefault = 0;
    int lfo1AssignDestinationDefault = static_cast<int> (AdvancedVSTiAudioProcessor::MatrixDestination::off);
    float lfo1PitchDefault = 0.0f;

    float lfo2RateDefault = 3.0f;
    int lfo2ShapeDefault = 0;
    bool lfo2EnvModeDefault = false;
    float lfo2AmountDefault = 0.0f;
    int lfo2DestinationDefault = 5;
    int lfo2AssignDestinationDefault = static_cast<int> (AdvancedVSTiAudioProcessor::MatrixDestination::off);
    int lfo3ShapeDefault = 0;
    bool lfo3EnvModeDefault = true;
    float lfo3AmountDefault = 0.0f;
    int lfo3DestinationDefault = 10;
    int lfo3AssignDestinationDefault = static_cast<int> (AdvancedVSTiAudioProcessor::MatrixDestination::ampLevel);
    float lfo2FilterDefault = 0.0f;
    int fxTypeDefault = 0;
    float fxMixDefault = 0.0f;
    float fxIntensityDefault = 0.0f;
    float fxRateDefault = 0.65f;
    float fxColourDefault = 0.5f;
    float fxSpreadDefault = 0.4f;
    float delaySendDefault = 0.0f;
    float delayTimeDefault = 0.34f;
    float delayFeedbackDefault = 0.25f;
    float reverbMixDefault = 0.0f;
    float reverbTimeDefault = 0.45f;
    float reverbDampingDefault = 0.45f;
    float lowEqGainDefault = 0.0f;
    float lowEqFreqDefault = 220.0f;
    float lowEqQDefault = 0.8f;
    float midEqGainDefault = 0.0f;
    float midEqFreqDefault = 1400.0f;
    float midEqQDefault = 1.1f;
    float highEqGainDefault = 0.0f;
    float highEqFreqDefault = 5000.0f;
    float highEqQDefault = 0.8f;
    int saturationTypeDefault = 0;
    float drumMasterLevelDefault = 1.0f;
    float drumKickAttackDefault = 0.5f;
    float drumSnareToneDefault = 0.5f;
    float drumSnareSnappyDefault = 0.5f;

    int presetDefault = 0;
    int arpModeDefault = 0;
    int arpPatternDefault = 0;
    int arpOctavesDefault = 0;
    float arpRateDefault = 4.0f;
    float arpSwingDefault = 0.0f;
    float arpGateDefault = 0.85f;
    float rhythmRateDefault = 8.0f;
    float rhythmDepthDefault = 0.0f;
    std::array<float, 7> drumVoiceTuneDefaults {
        0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f
    };
    std::array<float, 6> drumVoiceDecayDefaults {
        0.5f, 0.5f, 0.5f, 0.5f, 0.5f, 0.5f
    };
    std::array<float, 15> drumVoiceLevelDefaults {
        1.0f, 1.0f, 1.0f, 1.0f, 1.0f,
        1.0f, 1.0f, 1.0f, 1.0f, 1.0f,
        1.0f, 1.0f, 1.0f, 1.0f, 1.0f
    };

    if constexpr (buildFlavor() == InstrumentFlavor::drumMachine)
    {
        oscDefault = 3;
        detuneDefault = 0.0f;
        filterTypeDefault = 1;
        gateDefault = 0.42f;
        ampAttackDefault = 0.001f;
        ampDecayDefault = 0.18f;
        ampSustainDefault = 0.0f;
        ampReleaseDefault = 0.08f;
        filtAttackDefault = 0.001f;
        filtDecayDefault = 0.09f;
        filtSustainDefault = 0.0f;
        filtReleaseDefault = 0.08f;
        fmDefault = 150.0f;
        syncDefault = 0.28f;
        cutoffDefault = 14000.0f;
        resonanceDefault = 0.24f;
        filterEnvAmountDefault = 0.12f;
        rhythmRateDefault = 16.0f;
        rhythmDepthDefault = 0.0f;
        drumMasterLevelDefault = 1.0f;
        drumKickAttackDefault = 0.72f;
        drumSnareToneDefault = 0.56f;
        drumSnareSnappyDefault = 0.62f;
        drumVoiceTuneDefaults = drumMachineVoiceTuneDefaults;
        drumVoiceDecayDefaults = drumMachineVoiceDecayDefaults;
        drumVoiceLevelDefaults = drumMachineVoiceLevelDefaults;
    }
    else if constexpr (buildFlavor() == InstrumentFlavor::drum808)
    {
        oscDefault = 0;
        detuneDefault = 0.0f;
        filterTypeDefault = 1;
        gateDefault = 0.95f;
        ampAttackDefault = 0.001f;
        ampDecayDefault = 0.34f;
        ampSustainDefault = 0.0f;
        ampReleaseDefault = 0.12f;
        filtAttackDefault = 0.001f;
        filtDecayDefault = 0.16f;
        filtSustainDefault = 0.0f;
        filtReleaseDefault = 0.1f;
        fmDefault = 90.0f;
        syncDefault = 0.08f;
        cutoffDefault = 9200.0f;
        resonanceDefault = 0.16f;
        filterEnvAmountDefault = 0.05f;
        rhythmRateDefault = 16.0f;
        rhythmDepthDefault = 0.0f;
        drumMasterLevelDefault = 1.0f;
        drumKickAttackDefault = 0.34f;
        drumSnareToneDefault = 0.48f;
        drumSnareSnappyDefault = 0.54f;
        drumVoiceTuneDefaults = drum808VoiceTuneDefaults;
        drumVoiceDecayDefaults = drum808VoiceDecayDefaults;
        drumVoiceLevelDefaults = drum808VoiceLevelDefaults;
    }
    else if constexpr (buildFlavor() == InstrumentFlavor::vec1DrumPad)
    {
        oscDefault = 4;
        detuneDefault = 0.0f;
        filterTypeDefault = 0;
        gateDefault = 1.0f;
        ampAttackDefault = 0.001f;
        ampDecayDefault = 0.2f;
        ampSustainDefault = 0.0f;
        ampReleaseDefault = 0.05f;
        filtAttackDefault = 0.001f;
        filtDecayDefault = 0.1f;
        filtSustainDefault = 0.0f;
        filtReleaseDefault = 0.05f;
        fmDefault = 0.0f;
        syncDefault = 0.0f;
        cutoffDefault = 20000.0f;
        resonanceDefault = 0.1f;
        filterEnvAmountDefault = 0.0f;
        rhythmRateDefault = 16.0f;
        rhythmDepthDefault = 0.0f;
        drumMasterLevelDefault = 1.0f;
    }
    else if constexpr (buildFlavor() == InstrumentFlavor::bassSynth)
    {
        oscDefault = 1;
        unisonDefault = 1;
        detuneDefault = 0.0f;
        fmDefault = 0.0f;
        ampAttackDefault = 0.005f;
        ampDecayDefault = 0.16f;
        ampSustainDefault = 0.72f;
        ampReleaseDefault = 0.12f;
        filtAttackDefault = 0.001f;
        filtDecayDefault = 0.18f;
        filtSustainDefault = 0.22f;
        filtReleaseDefault = 0.12f;
        envCurveDefault = 0.06f;
        cutoffDefault = 240.0f;
        resonanceDefault = 0.18f;
        filterEnvAmountDefault = 0.36f;
        lfo1RateDefault = 0.1f;
        lfo2RateDefault = 0.2f;
        lfo2FilterDefault = 0.0f;
    }
    else if constexpr (buildFlavor() == InstrumentFlavor::stringSynth)
    {
        oscDefault = 1;
        polyphonyDefault = 16;
        unisonDefault = 2;
        detuneDefault = 0.035f;
        gateDefault = 8.0f;
        ampAttackDefault = 0.3f;
        ampDecayDefault = 0.7f;
        ampSustainDefault = 0.88f;
        ampReleaseDefault = 1.1f;
        filtAttackDefault = 0.12f;
        filtDecayDefault = 0.52f;
        filtSustainDefault = 0.72f;
        filtReleaseDefault = 0.9f;
        envCurveDefault = -0.08f;
        cutoffDefault = 3200.0f;
        resonanceDefault = 0.12f;
        filterEnvAmountDefault = 0.08f;
        lfo1RateDefault = 0.08f;
        lfo1PitchDefault = 0.0f;
        lfo2RateDefault = 0.08f;
        lfo2FilterDefault = 0.0f;
        rhythmDepthDefault = 0.0f;
        fxTypeDefault = 3;
        fxMixDefault = 0.16f;
        fxIntensityDefault = 0.24f;
        fxRateDefault = 0.42f;
        fxColourDefault = 0.54f;
        fxSpreadDefault = 0.48f;
        delaySendDefault = 0.08f;
        delayTimeDefault = 0.34f;
        delayFeedbackDefault = 0.22f;
        reverbMixDefault = 0.14f;
    }
    else if constexpr (buildFlavor() == InstrumentFlavor::leadSynth)
    {
        oscDefault = 1;
        unisonDefault = 1;
        detuneDefault = 0.01f;
        fmDefault = 0.0f;
        syncDefault = 0.0f;
        ampAttackDefault = 0.002f;
        ampDecayDefault = 0.12f;
        ampSustainDefault = 0.7f;
        ampReleaseDefault = 0.1f;
        filtAttackDefault = 0.001f;
        filtDecayDefault = 0.1f;
        filtSustainDefault = 0.34f;
        filtReleaseDefault = 0.08f;
        envCurveDefault = 0.12f;
        cutoffDefault = 2200.0f;
        resonanceDefault = 0.22f;
        filterEnvAmountDefault = 0.28f;
        lfo1RateDefault = 3.2f;
        lfo1PitchDefault = 0.0f;
        lfo2RateDefault = 0.25f;
        lfo2FilterDefault = 0.0f;
    }
    else if constexpr (buildFlavor() == InstrumentFlavor::padSynth)
    {
        oscDefault = 1;
        unisonDefault = 2;
        detuneDefault = 0.04f;
        gateDefault = 8.0f;
        ampAttackDefault = 0.5f;
        ampDecayDefault = 0.95f;
        ampSustainDefault = 0.9f;
        ampReleaseDefault = 1.5f;
        filtAttackDefault = 0.18f;
        filtDecayDefault = 0.72f;
        filtSustainDefault = 0.8f;
        filtReleaseDefault = 1.0f;
        envCurveDefault = -0.16f;
        cutoffDefault = 4200.0f;
        resonanceDefault = 0.12f;
        filterEnvAmountDefault = 0.08f;
        lfo1RateDefault = 0.08f;
        lfo1PitchDefault = 0.0f;
        lfo2RateDefault = 0.08f;
        lfo2FilterDefault = 0.0f;
        rhythmDepthDefault = 0.0f;
    }
    else if constexpr (buildFlavor() == InstrumentFlavor::pluckSynth)
    {
        oscDefault = 2;
        unisonDefault = 1;
        detuneDefault = 0.0f;
        fmDefault = 0.0f;
        syncDefault = 0.0f;
        gateDefault = 0.5f;
        ampAttackDefault = 0.001f;
        ampDecayDefault = 0.16f;
        ampSustainDefault = 0.12f;
        ampReleaseDefault = 0.12f;
        filtAttackDefault = 0.001f;
        filtDecayDefault = 0.14f;
        filtSustainDefault = 0.12f;
        filtReleaseDefault = 0.12f;
        envCurveDefault = 0.18f;
        cutoffDefault = 1800.0f;
        resonanceDefault = 0.18f;
        filterEnvAmountDefault = 0.44f;
        lfo1RateDefault = 0.1f;
        lfo2RateDefault = 0.14f;
        lfo2FilterDefault = 0.0f;
    }
    else if constexpr (buildFlavor() == InstrumentFlavor::sampler)
    {
        oscDefault = 4;
        unisonDefault = 1;
        detuneDefault = 0.0f;
        fmDefault = 0.0f;
        syncDefault = 0.0f;
        gateDefault = 8.0f;
        ampAttackDefault = 0.001f;
        ampDecayDefault = 0.55f;
        ampSustainDefault = 0.86f;
        ampReleaseDefault = 0.42f;
        filtAttackDefault = 0.001f;
        filtDecayDefault = 0.3f;
        filtSustainDefault = 0.76f;
        filtReleaseDefault = 0.32f;
        envCurveDefault = 0.04f;
        cutoffDefault = 6200.0f;
        resonanceDefault = 0.18f;
        filterEnvAmountDefault = 0.1f;
        sampleBankDefault = 0;
        sampleStartDefault = 0.0f;
        sampleEndDefault = 0.92f;
        lfo1RateDefault = 0.12f;
        lfo2RateDefault = 0.1f;
        lfo2FilterDefault = 0.0f;
    }
    else if constexpr (buildFlavor() == InstrumentFlavor::piano)
    {
        oscDefault = 4;
        unisonDefault = 1;
        detuneDefault = 0.0f;
        fmDefault = 0.0f;
        syncDefault = 0.0f;
        gateDefault = 8.0f;
        ampAttackDefault = 0.001f;
        ampDecayDefault = 0.04f;
        ampSustainDefault = 1.0f;
        ampReleaseDefault = 0.12f;
        filtAttackDefault = 0.001f;
        filtDecayDefault = 0.08f;
        filtSustainDefault = 1.0f;
        filtReleaseDefault = 0.12f;
        envCurveDefault = 0.02f;
        cutoffDefault = 14800.0f;
        resonanceDefault = 0.04f;
        filterEnvAmountDefault = 0.02f;
        sampleEndDefault = 0.98f;
        fxTypeDefault = 2;
        fxMixDefault = 0.02f;
        fxIntensityDefault = 0.08f;
        reverbMixDefault = 0.06f;
        delaySendDefault = 0.0f;
        lfo1RateDefault = 0.08f;
        lfo2RateDefault = 0.05f;
    }
    else if constexpr (buildFlavor() == InstrumentFlavor::stringEnsemble)
    {
        oscDefault = 4;
        polyphonyDefault = 8;
        unisonDefault = 1;
        detuneDefault = 0.0f;
        gateDefault = 8.0f;
        ampAttackDefault = 0.06f;
        ampDecayDefault = 0.48f;
        ampSustainDefault = 0.9f;
        ampReleaseDefault = 0.9f;
        filtAttackDefault = 0.05f;
        filtDecayDefault = 0.42f;
        filtSustainDefault = 0.78f;
        filtReleaseDefault = 0.74f;
        envCurveDefault = 0.02f;
        cutoffDefault = 4200.0f;
        resonanceDefault = 0.12f;
        filterEnvAmountDefault = 0.08f;
        sampleEndDefault = 0.98f;
        fxTypeDefault = 3;
        fxMixDefault = 0.12f;
        fxIntensityDefault = 0.18f;
        reverbMixDefault = 0.18f;
        delaySendDefault = 0.05f;
        lfo1RateDefault = 0.11f;
        lfo2RateDefault = 0.06f;
    }
    else if constexpr (buildFlavor() == InstrumentFlavor::violin)
    {
        oscDefault = 4;
        unisonDefault = 1;
        detuneDefault = 0.0f;
        gateDefault = 8.0f;
        ampAttackDefault = 0.05f;
        ampDecayDefault = 0.52f;
        ampSustainDefault = 0.86f;
        ampReleaseDefault = 0.96f;
        filtAttackDefault = 0.04f;
        filtDecayDefault = 0.48f;
        filtSustainDefault = 0.74f;
        filtReleaseDefault = 0.82f;
        envCurveDefault = 0.04f;
        cutoffDefault = 3600.0f;
        resonanceDefault = 0.18f;
        filterEnvAmountDefault = 0.1f;
        sampleEndDefault = 0.98f;
        fxTypeDefault = 3;
        fxMixDefault = 0.14f;
        fxIntensityDefault = 0.22f;
        reverbMixDefault = 0.18f;
        delaySendDefault = 0.06f;
        lfo1RateDefault = 0.12f;
        lfo2RateDefault = 0.08f;
    }
    else if constexpr (buildFlavor() == InstrumentFlavor::flute)
    {
        oscDefault = 4;
        unisonDefault = 1;
        detuneDefault = 0.0f;
        gateDefault = 8.0f;
        ampAttackDefault = 0.03f;
        ampDecayDefault = 0.24f;
        ampSustainDefault = 0.9f;
        ampReleaseDefault = 0.34f;
        filtAttackDefault = 0.02f;
        filtDecayDefault = 0.18f;
        filtSustainDefault = 0.88f;
        filtReleaseDefault = 0.26f;
        envCurveDefault = 0.02f;
        cutoffDefault = 5200.0f;
        resonanceDefault = 0.08f;
        filterEnvAmountDefault = 0.08f;
        sampleEndDefault = 0.98f;
        fxTypeDefault = 3;
        fxMixDefault = 0.06f;
        fxIntensityDefault = 0.12f;
        reverbMixDefault = 0.18f;
        delaySendDefault = 0.04f;
        lfo1RateDefault = 0.1f;
        lfo2RateDefault = 0.06f;
    }
    else if constexpr (buildFlavor() == InstrumentFlavor::saxophone)
    {
        oscDefault = 4;
        unisonDefault = 1;
        detuneDefault = 0.0f;
        gateDefault = 8.0f;
        ampAttackDefault = 0.018f;
        ampDecayDefault = 0.3f;
        ampSustainDefault = 0.82f;
        ampReleaseDefault = 0.3f;
        filtAttackDefault = 0.012f;
        filtDecayDefault = 0.22f;
        filtSustainDefault = 0.72f;
        filtReleaseDefault = 0.22f;
        envCurveDefault = 0.08f;
        filterTypeDefault = 1;
        cutoffDefault = 3400.0f;
        resonanceDefault = 0.22f;
        filterEnvAmountDefault = 0.24f;
        sampleEndDefault = 0.98f;
        fxTypeDefault = 2;
        fxMixDefault = 0.1f;
        fxIntensityDefault = 0.18f;
        reverbMixDefault = 0.12f;
        delaySendDefault = 0.02f;
        lfo1RateDefault = 0.1f;
        lfo2RateDefault = 0.08f;
    }
    else if constexpr (buildFlavor() == InstrumentFlavor::bassGuitar)
    {
        oscDefault = 4;
        unisonDefault = 1;
        detuneDefault = 0.0f;
        gateDefault = 5.0f;
        ampAttackDefault = 0.001f;
        ampDecayDefault = 0.28f;
        ampSustainDefault = 0.72f;
        ampReleaseDefault = 0.18f;
        filtAttackDefault = 0.001f;
        filtDecayDefault = 0.2f;
        filtSustainDefault = 0.56f;
        filtReleaseDefault = 0.18f;
        envCurveDefault = 0.1f;
        cutoffDefault = 1500.0f;
        resonanceDefault = 0.18f;
        filterEnvAmountDefault = 0.22f;
        sampleEndDefault = 0.96f;
        fxTypeDefault = 1;
        fxMixDefault = 0.04f;
        fxIntensityDefault = 0.08f;
        reverbMixDefault = 0.03f;
        lfo1RateDefault = 0.05f;
        lfo2RateDefault = 0.04f;
    }
   #if AIMS_MODELLED_INSTRUMENT
    else if constexpr (isModelledFlavor())
    {
        const auto& patch = mutagen::acoustic::patches[0];
        oscDefault = 0;
        polyphonyDefault = 12;
        unisonDefault = 1;
        detuneDefault = 0.f;
        gateDefault = 8.f;
        ampAttackDefault = patch.attack;
        ampDecayDefault = patch.decay;
        ampSustainDefault = patch.hold;
        ampReleaseDefault = patch.release;
        filtAttackDefault = .01f;
        filtDecayDefault = .12f;
        filtSustainDefault = .84f;
        filtReleaseDefault = .12f;
        cutoffDefault = patch.cutoff;
        filterTypeDefault = 1;
        resonanceDefault = .12f;
        filterEnvAmountDefault = .035f;
        fxTypeDefault = 3;
        fxMixDefault = patch.width;
        fxIntensityDefault = .17f;
        reverbMixDefault = patch.room;
        delaySendDefault = 0.f;
    }
   #endif
    else if constexpr (buildFlavor() == InstrumentFlavor::organ)
    {
        oscDefault = 4;
        unisonDefault = 1;
        detuneDefault = 0.0f;
        gateDefault = 8.0f;
        ampAttackDefault = 0.001f;
        ampDecayDefault = 0.08f;
        ampSustainDefault = 1.0f;
        ampReleaseDefault = 0.14f;
        filtAttackDefault = 0.001f;
        filtDecayDefault = 0.08f;
        filtSustainDefault = 1.0f;
        filtReleaseDefault = 0.08f;
        envCurveDefault = 0.0f;
        filterTypeDefault = 1;
        cutoffDefault = 7600.0f;
        resonanceDefault = 0.04f;
        filterEnvAmountDefault = 0.02f;
        sampleEndDefault = 1.0f;
        fxTypeDefault = 3;
        fxMixDefault = 0.12f;
        fxIntensityDefault = 0.18f;
        reverbMixDefault = 0.14f;
        lfo1RateDefault = 0.04f;
        lfo2RateDefault = 0.03f;
    }
    else if constexpr (buildFlavor() == InstrumentFlavor::acid303)
    {
        oscDefault = 1;
        unisonDefault = 1;
        detuneDefault = 0.0f;
        fmDefault = 460.0f;
        syncDefault = 0.08f;
        gateDefault = 0.55f;
        ampAttackDefault = 0.001f;
        ampDecayDefault = 0.32f;
        ampSustainDefault = 0.0f;
        ampReleaseDefault = 0.14f;
        filtAttackDefault = 0.001f;
        filtDecayDefault = 0.36f;
        filtSustainDefault = 0.0f;
        filtReleaseDefault = 0.12f;
        envCurveDefault = 0.45f;
        cutoffDefault = 540.0f;
        resonanceDefault = 0.82f;
        resonanceMax = 10.0f;
        filterEnvAmountDefault = 0.94f;
        lfo1RateDefault = 0.14f;
        lfo2RateDefault = 0.22f;
        lfo2FilterDefault = 0.06f;
    }
    else if constexpr (buildFlavor() == InstrumentFlavor::advanced)
    {
        oscDefault = 1;
        osc2TypeDefault = 2;
        unisonDefault = 2;
        masterLevelDefault = 1.0f;
        detuneDefault = 0.045f;
        osc2SemitoneDefault = 0.0f;
        osc2DetuneDefault = 0.08f;
        osc2MixDefault = 0.42f;
        subOscLevelDefault = 0.18f;
        noiseLevelDefault = 0.04f;
        ringModDefault = 0.08f;
        fmDefault = 120.0f;
        syncDefault = 0.24f;
        gateDefault = 3.2f;
        portamentoDefault = 0.0f;
        ampAttackDefault = 0.004f;
        ampDecayDefault = 0.28f;
        ampSustainDefault = 0.74f;
        ampReleaseDefault = 0.36f;
        filtAttackDefault = 0.001f;
        filtDecayDefault = 0.24f;
        filtSustainDefault = 0.42f;
        filtReleaseDefault = 0.24f;
        envCurveDefault = 0.08f;
        filterTypeDefault = 0;
        filter2TypeDefault = 2;
        cutoffDefault = 2200.0f;
        cutoff2Default = 5400.0f;
        resonanceDefault = 0.36f;
        resonance2Default = 0.24f;
        filterEnvAmountDefault = 0.42f;
        filterBalanceDefault = 0.28f;
        panoramaDefault = 0.0f;
        keyFollowDefault = 0.22f;
        lfo1RateDefault = 0.18f;
        lfo1PitchDefault = 0.0f;
        lfo1AmountDefault = 0.0f;
        lfo1DestinationDefault = 0;
        lfo2RateDefault = 0.22f;
        lfo2FilterDefault = 0.12f;
        lfo2AmountDefault = 0.12f;
        lfo2DestinationDefault = 5;
        lfo3AmountDefault = rhythmDepthDefault;
        lfo3DestinationDefault = 10;
        lfo3AssignDestinationDefault = static_cast<int> (AdvancedVSTiAudioProcessor::MatrixDestination::ampLevel);
        fxTypeDefault = 3;
        fxMixDefault = 0.18f;
        fxIntensityDefault = 0.32f;
        delaySendDefault = 0.16f;
        delayTimeDefault = 0.36f;
        delayFeedbackDefault = 0.28f;
        reverbMixDefault = 0.12f;
        reverbTimeDefault = 0.48f;
        reverbDampingDefault = 0.4f;
        lowEqGainDefault = 0.0f;
        midEqGainDefault = 0.0f;
        highEqGainDefault = 0.0f;
        saturationTypeDefault = 0;
    }

    const auto oscChoices = buildFlavor() == InstrumentFlavor::advanced ? advancedOscillatorChoices() : classicOscillatorChoices();

    // Never normalise a zero-width range. A single fixed choice and a
    // [1, 1] integer both reported NaN to VST3 hosts on every state capture.
    if constexpr (buildFlavor() != InstrumentFlavor::vec1DrumPad)
        params.push_back (std::make_unique<juce::AudioParameterChoice> ("PRESET", "Preset", presetChoicesForFlavor(), presetDefault));
    params.push_back (std::make_unique<juce::AudioParameterChoice> ("OSCTYPE", "Osc Type", oscChoices, oscDefault));
    params.push_back (std::make_unique<juce::AudioParameterChoice> ("OSC2TYPE", "Osc 2 Type", oscChoices, osc2TypeDefault));
    if constexpr (buildFlavor() == InstrumentFlavor::advanced)
        params.push_back (std::make_unique<juce::AudioParameterChoice> ("OSC3TYPE", "Osc 3 Type", oscChoices, osc3TypeDefault));
    params.push_back (std::make_unique<juce::AudioParameterChoice> ("SAMPLEBANK", "Sample Bank", sampleBankChoices(), sampleBankDefault));
   #if AIMS_MODELLED_INSTRUMENT
    const auto& initial = mutagen::acoustic::patches[0];
    const auto& labels = mutagen::acoustic::macros;
    params.push_back (std::make_unique<juce::AudioParameterFloat> ("ACEXCITE", labels[0], 0.f, 100.f, initial.force));
    params.push_back (std::make_unique<juce::AudioParameterFloat> ("ACSHAPE", labels[1], 0.f, 100.f, initial.colour));
    params.push_back (std::make_unique<juce::AudioParameterFloat> ("ACMOTION", labels[2], 0.f, 100.f, initial.motion));
   #endif
    params.push_back (std::make_unique<juce::AudioParameterFloat> ("SAMPLESTART", "Sample Start", 0.0f, 0.95f, sampleStartDefault));
    params.push_back (std::make_unique<juce::AudioParameterFloat> ("SAMPLEEND", "Sample End", 0.05f, 1.0f, sampleEndDefault));
    if constexpr (buildFlavor() == InstrumentFlavor::advanced)
        params.push_back (std::make_unique<juce::AudioParameterFloat> ("MASTERLEVEL", "Master Level", 0.0f, 1.5f, masterLevelDefault));
    if constexpr (buildFlavor() == InstrumentFlavor::stringSynth
                  || buildFlavor() == InstrumentFlavor::stringEnsemble)
        params.push_back (std::make_unique<juce::AudioParameterInt> ("POLYPHONY", "Polyphony", 1, voiceLimitForFlavor(), polyphonyDefault));
    if constexpr (buildFlavor() == InstrumentFlavor::advanced)
        params.push_back (std::make_unique<juce::AudioParameterBool> ("MONOENABLE", "Mono Enabled", false));
    if constexpr (maxUnisonForFlavor() > 1)
        params.push_back (std::make_unique<juce::AudioParameterInt> ("UNISON", "Unison", 1, maxUnisonForFlavor(), unisonDefault));
    if constexpr (isSynthDrumFlavor())
    {
        params.push_back (std::make_unique<juce::AudioParameterFloat> ("DETUNE", "Detune", -6.0f, 6.0f, detuneDefault));
        params.push_back (std::make_unique<juce::AudioParameterFloat> ("FMAMOUNT", "FM Amount", 0.0f, 200.0f, fmDefault));
        params.push_back (std::make_unique<juce::AudioParameterFloat> ("SYNC", "Sync", 0.0f, 1.0f, syncDefault));
        params.push_back (std::make_unique<juce::AudioParameterFloat> ("OSCGATE", "Osc Note Length Gate", 0.1f, 2.4f, gateDefault));
        params.push_back (std::make_unique<juce::AudioParameterFloat> ("DRUMMASTERLEVEL", "Drum Master Level", 0.0f, 1.5f, drumMasterLevelDefault));
        params.push_back (std::make_unique<juce::AudioParameterFloat> ("DRUM_KICK_ATTACK", "Bass Drum Attack", 0.0f, 1.0f, drumKickAttackDefault));
        params.push_back (std::make_unique<juce::AudioParameterFloat> ("DRUM_SNARE_TONE", "Snare Tone", 0.0f, 1.0f, drumSnareToneDefault));
        params.push_back (std::make_unique<juce::AudioParameterFloat> ("DRUM_SNARE_SNAPPY", "Snare Snappy", 0.0f, 1.0f, drumSnareSnappyDefault));

        for (size_t index = 0; index < drumVoiceTuneParamIds.size(); ++index)
        {
            params.push_back (std::make_unique<juce::AudioParameterFloat> (drumVoiceTuneParamIds[index],
                                                                            drumVoiceTuneNames[index],
                                                                            -12.0f, 12.0f,
                                                                            drumVoiceTuneDefaults[index]));
        }

        for (size_t index = 0; index < drumVoiceDecayParamIds.size(); ++index)
        {
            params.push_back (std::make_unique<juce::AudioParameterFloat> (drumVoiceDecayParamIds[index],
                                                                            drumVoiceDecayNames[index],
                                                                            0.0f, 1.0f,
                                                                            drumVoiceDecayDefaults[index]));
        }
    }
    else if constexpr (buildFlavor() == InstrumentFlavor::vec1DrumPad)
    {
        params.push_back (std::make_unique<juce::AudioParameterFloat> ("DETUNE", "Detune", 0.0f, 1.0f, 0.0f));
        params.push_back (std::make_unique<juce::AudioParameterFloat> ("FMAMOUNT", "FM Amount", 0.0f, 1.0f, 0.0f));
        params.push_back (std::make_unique<juce::AudioParameterFloat> ("SYNC", "Sync", 0.0f, 1.0f, 0.0f));
        params.push_back (std::make_unique<juce::AudioParameterFloat> ("OSCGATE", "Osc Note Length Gate", 0.1f, 2.4f, gateDefault));
        params.push_back (std::make_unique<juce::AudioParameterFloat> ("DRUMMASTERLEVEL", "Drum Master Level", 0.0f, 1.5f, drumMasterLevelDefault));
    }
    else
    {
        params.push_back (std::make_unique<juce::AudioParameterFloat> ("DETUNE", "Detune", 0.0f, 1.0f, detuneDefault));
        params.push_back (std::make_unique<juce::AudioParameterFloat> ("FMAMOUNT", "FM Amount", 0.0f, 1000.0f, fmDefault));
        params.push_back (std::make_unique<juce::AudioParameterFloat> ("SYNC", "Sync", 0.0f, 4.0f, syncDefault));
        params.push_back (std::make_unique<juce::AudioParameterFloat> ("OSCGATE", "Osc Note Length Gate", 0.01f, 8.0f, gateDefault));
        if constexpr (buildFlavor() == InstrumentFlavor::advanced)
            params.push_back (std::make_unique<juce::AudioParameterFloat> ("PORTAMENTO", "Portamento", 0.0f, 1.5f, portamentoDefault));
    }
    if constexpr (buildFlavor() == InstrumentFlavor::advanced)
    {
        params.push_back (std::make_unique<juce::AudioParameterFloat> ("OSC1SEMITONE", "Osc 1 Semitone", -24.0f, 24.0f, osc1SemitoneDefault));
        params.push_back (std::make_unique<juce::AudioParameterFloat> ("OSC1DETUNE", "Osc 1 Detune", -1.0f, 1.0f, osc1DetuneDefault));
        params.push_back (std::make_unique<juce::AudioParameterFloat> ("OSC1PW", "Osc 1 Pulse Width", 0.05f, 0.95f, osc1PulseWidthDefault));
        params.push_back (std::make_unique<juce::AudioParameterFloat> ("OSC2PW", "Osc 2 Pulse Width", 0.05f, 0.95f, osc2PulseWidthDefault));
        params.push_back (std::make_unique<juce::AudioParameterFloat> ("OSC3SEMITONE", "Osc 3 Semitone", -24.0f, 24.0f, osc3SemitoneDefault));
        params.push_back (std::make_unique<juce::AudioParameterFloat> ("OSC3DETUNE", "Osc 3 Detune", -1.0f, 1.0f, osc3DetuneDefault));
        params.push_back (std::make_unique<juce::AudioParameterFloat> ("OSC3PW", "Osc 3 Pulse Width", 0.05f, 0.95f, osc3PulseWidthDefault));
    }
    params.push_back (std::make_unique<juce::AudioParameterFloat> ("OSC2SEMITONE", "Osc 2 Semitone", -24.0f, 24.0f, osc2SemitoneDefault));
    params.push_back (std::make_unique<juce::AudioParameterFloat> ("OSC2DETUNE", "Osc 2 Detune", -1.0f, 1.0f, osc2DetuneDefault));
    params.push_back (std::make_unique<juce::AudioParameterFloat> ("OSC2MIX", "Osc 2 Mix", 0.0f, 1.0f, osc2MixDefault));
    params.push_back (std::make_unique<juce::AudioParameterFloat> ("SUBOSCLEVEL", "Sub Osc Level", 0.0f, 1.0f, subOscLevelDefault));
    if constexpr (buildFlavor() == InstrumentFlavor::advanced)
        params.push_back (std::make_unique<juce::AudioParameterBool> ("OSC3ENABLE", "Osc 3 Enabled", subOscLevelDefault > 0.0001f));
    params.push_back (std::make_unique<juce::AudioParameterFloat> ("NOISELEVEL", "Noise Level", 0.0f, 1.0f, noiseLevelDefault));
    params.push_back (std::make_unique<juce::AudioParameterFloat> ("RINGMOD", "Ring Mod", 0.0f, 1.0f, ringModDefault));
    if constexpr (buildFlavor() == InstrumentFlavor::advanced)
    {
        params.push_back (std::make_unique<juce::AudioParameterBool> ("RINGMODENABLE", "Ring Mod Enabled", true));
        params.push_back (std::make_unique<juce::AudioParameterBool> ("FMENABLE", "FM Enabled", true));
        params.push_back (std::make_unique<juce::AudioParameterBool> ("SYNCENABLE", "Sync Enabled", true));
    }

    params.push_back (std::make_unique<juce::AudioParameterFloat> ("AMPATTACK", "Amp Attack", 0.001f, 10.0f, ampAttackDefault));
    params.push_back (std::make_unique<juce::AudioParameterFloat> ("AMPDECAY", "Amp Decay", 0.001f, 10.0f, ampDecayDefault));
    params.push_back (std::make_unique<juce::AudioParameterFloat> ("AMPSUSTAIN", "Amp Sustain", 0.0f, 1.0f, ampSustainDefault));
    params.push_back (std::make_unique<juce::AudioParameterFloat> ("AMPRELEASE", "Amp Release", 0.001f, 10.0f, ampReleaseDefault));

    params.push_back (std::make_unique<juce::AudioParameterFloat> ("FILTATTACK", "Filter Attack", 0.001f, 10.0f, filtAttackDefault));
    params.push_back (std::make_unique<juce::AudioParameterFloat> ("FILTDECAY", "Filter Decay", 0.001f, 10.0f, filtDecayDefault));
    params.push_back (std::make_unique<juce::AudioParameterFloat> ("FILTSUSTAIN", "Filter Sustain", 0.0f, 1.0f, filtSustainDefault));
    params.push_back (std::make_unique<juce::AudioParameterFloat> ("FILTRELEASE", "Filter Release", 0.001f, 10.0f, filtReleaseDefault));
    params.push_back (std::make_unique<juce::AudioParameterFloat> ("ENVCURVE", "Envelope Curve", -1.0f, 1.0f, envCurveDefault));

    if constexpr (supportsOffFilterChoice())
        params.push_back (std::make_unique<juce::AudioParameterChoice> ("FILTERTYPE", "Filter Type", juce::StringArray { "Off", "LP", "BP", "HP", "Notch" }, filterTypeDefault));
    else
        params.push_back (std::make_unique<juce::AudioParameterChoice> ("FILTERTYPE", "Filter Type", juce::StringArray { "LP", "BP", "HP", "Notch" }, filterTypeDefault));
    params.push_back (std::make_unique<juce::AudioParameterChoice> ("FILTER2TYPE", "Filter 2 Type", juce::StringArray { "LP", "BP", "HP", "Notch" }, filter2TypeDefault));
    if constexpr (buildFlavor() == InstrumentFlavor::advanced)
    {
        params.push_back (std::make_unique<juce::AudioParameterBool> ("FILTER1ENABLE", "Filter 1 Enabled", true));
        params.push_back (std::make_unique<juce::AudioParameterBool> ("FILTER2ENABLE", "Filter 2 Enabled", true));
    }
    params.push_back (std::make_unique<juce::AudioParameterFloat> ("CUTOFF", "Cutoff", 20.0f, 20000.0f, cutoffDefault));
    params.push_back (std::make_unique<juce::AudioParameterFloat> ("CUTOFF2", "Cutoff 2", 20.0f, 20000.0f, cutoff2Default));
    params.push_back (std::make_unique<juce::AudioParameterFloat> ("RESONANCE", "Resonance", 0.1f, resonanceMax, resonanceDefault));
    if constexpr (buildFlavor() == InstrumentFlavor::advanced)
        params.push_back (std::make_unique<juce::AudioParameterFloat> ("RESONANCE2", "Resonance 2", 0.1f, resonanceMax, resonance2Default));
    params.push_back (std::make_unique<juce::AudioParameterFloat> ("FILTERENVAMOUNT", "Filter Env Amount", 0.0f, 1.0f, filterEnvAmountDefault));
    params.push_back (std::make_unique<juce::AudioParameterFloat> ("FILTERBALANCE", "Filter Balance", 0.0f, 1.0f, filterBalanceDefault));
    if constexpr (buildFlavor() == InstrumentFlavor::advanced)
    {
        params.push_back (std::make_unique<juce::AudioParameterFloat> ("PANORAMA", "Panorama", -1.0f, 1.0f, panoramaDefault));
        params.push_back (std::make_unique<juce::AudioParameterFloat> ("KEYFOLLOW", "Keyfollow", 0.0f, 1.0f, keyFollowDefault));
    }

    params.push_back (std::make_unique<juce::AudioParameterFloat> ("LFO1RATE", "LFO1 Rate", 0.05f, 40.0f, lfo1RateDefault));
    params.push_back (std::make_unique<juce::AudioParameterChoice> ("LFO1SHAPE", "LFO1 Shape", juce::StringArray { "Sine", "Triangle", "Saw", "Noise", "Square" }, lfo1ShapeDefault));
    if constexpr (buildFlavor() == InstrumentFlavor::advanced)
        params.push_back (std::make_unique<juce::AudioParameterBool> ("LFO1ENABLE", "LFO1 Enabled", true));
    if constexpr (buildFlavor() == InstrumentFlavor::advanced)
        params.push_back (std::make_unique<juce::AudioParameterBool> ("LFO1ENVMODE", "LFO1 Env Mode", lfo1EnvModeDefault));
    if constexpr (buildFlavor() == InstrumentFlavor::advanced)
        params.push_back (std::make_unique<juce::AudioParameterFloat> ("LFO1AMOUNT", "LFO1 Amount", -1.0f, 1.0f, lfo1AmountDefault));
    if constexpr (buildFlavor() == InstrumentFlavor::advanced)
        params.push_back (std::make_unique<juce::AudioParameterChoice> ("LFO1DEST", "LFO1 Destination", virusLfoDestinationChoices(), lfo1DestinationDefault));
    if constexpr (buildFlavor() == InstrumentFlavor::advanced)
        params.push_back (std::make_unique<juce::AudioParameterChoice> ("LFO1ASSIGNDEST", "LFO1 Assign Destination", matrixDestinationChoices(), lfo1AssignDestinationDefault));
    params.push_back (std::make_unique<juce::AudioParameterFloat> ("LFO1PITCH", "LFO1 -> Pitch", 0.0f, 24.0f, lfo1PitchDefault));

    params.push_back (std::make_unique<juce::AudioParameterFloat> ("LFO2RATE", "LFO2 Rate", 0.05f, 40.0f, lfo2RateDefault));
    params.push_back (std::make_unique<juce::AudioParameterChoice> ("LFO2SHAPE", "LFO2 Shape", juce::StringArray { "Sine", "Triangle", "Saw", "Noise", "Square" }, lfo2ShapeDefault));
    if constexpr (buildFlavor() == InstrumentFlavor::advanced)
        params.push_back (std::make_unique<juce::AudioParameterBool> ("LFO2ENABLE", "LFO2 Enabled", true));
    if constexpr (buildFlavor() == InstrumentFlavor::advanced)
        params.push_back (std::make_unique<juce::AudioParameterBool> ("LFO2ENVMODE", "LFO2 Env Mode", lfo2EnvModeDefault));
    if constexpr (buildFlavor() == InstrumentFlavor::advanced)
        params.push_back (std::make_unique<juce::AudioParameterFloat> ("LFO2AMOUNT", "LFO2 Amount", -1.0f, 1.0f, lfo2AmountDefault));
    if constexpr (buildFlavor() == InstrumentFlavor::advanced)
        params.push_back (std::make_unique<juce::AudioParameterChoice> ("LFO2DEST", "LFO2 Destination", virusLfoDestinationChoices(), lfo2DestinationDefault));
    if constexpr (buildFlavor() == InstrumentFlavor::advanced)
        params.push_back (std::make_unique<juce::AudioParameterChoice> ("LFO2ASSIGNDEST", "LFO2 Assign Destination", matrixDestinationChoices(), lfo2AssignDestinationDefault));
    params.push_back (std::make_unique<juce::AudioParameterFloat> ("LFO2FILTER", "LFO2 -> Filter", 0.0f, 1.0f, lfo2FilterDefault));

    params.push_back (std::make_unique<juce::AudioParameterChoice> ("ARPMODE", "Arp Mode", virusArpModeChoices(), arpModeDefault));
    if constexpr (buildFlavor() == InstrumentFlavor::advanced)
        params.push_back (std::make_unique<juce::AudioParameterBool> ("ARPENABLE", "Arp Enabled", false));
    if constexpr (buildFlavor() == InstrumentFlavor::advanced)
        params.push_back (std::make_unique<juce::AudioParameterChoice> ("ARPPATTERN", "Arp Pattern", virusArpPatternChoices(), arpPatternDefault));
    if constexpr (buildFlavor() == InstrumentFlavor::advanced)
        params.push_back (std::make_unique<juce::AudioParameterChoice> ("ARPOCTAVES", "Arp Octaves", juce::StringArray { "1", "2", "3", "4" }, arpOctavesDefault));
    params.push_back (std::make_unique<juce::AudioParameterFloat> ("ARPRATE", "Arp Rate", 0.25f, 16.0f, arpRateDefault));
    if constexpr (buildFlavor() == InstrumentFlavor::advanced)
        params.push_back (std::make_unique<juce::AudioParameterFloat> ("ARPSWING", "Arp Swing", 0.0f, 0.75f, arpSwingDefault));
    if constexpr (buildFlavor() == InstrumentFlavor::advanced)
        params.push_back (std::make_unique<juce::AudioParameterFloat> ("ARPGATE", "Arp Gate", 0.08f, 1.5f, arpGateDefault));

    params.push_back (std::make_unique<juce::AudioParameterFloat> ("RHYTHMGATE_RATE", "Rhythm Gate Rate", 0.25f, 32.0f, rhythmRateDefault));
    if constexpr (buildFlavor() == InstrumentFlavor::advanced)
        params.push_back (std::make_unique<juce::AudioParameterBool> ("LFO3ENABLE", "LFO3 Enabled", true));
    if constexpr (buildFlavor() == InstrumentFlavor::advanced)
        params.push_back (std::make_unique<juce::AudioParameterChoice> ("LFO3SHAPE", "LFO3 Shape", juce::StringArray { "Sine", "Triangle", "Saw", "Noise", "Square" }, lfo3ShapeDefault));
    if constexpr (buildFlavor() == InstrumentFlavor::advanced)
        params.push_back (std::make_unique<juce::AudioParameterBool> ("LFO3ENVMODE", "LFO3 Env Mode", lfo3EnvModeDefault));
    if constexpr (buildFlavor() == InstrumentFlavor::advanced)
        params.push_back (std::make_unique<juce::AudioParameterFloat> ("LFO3AMOUNT", "LFO3 Amount", 0.0f, 1.0f, lfo3AmountDefault));
    if constexpr (buildFlavor() == InstrumentFlavor::advanced)
        params.push_back (std::make_unique<juce::AudioParameterChoice> ("LFO3DEST", "LFO3 Destination", virusLfoDestinationChoices(), lfo3DestinationDefault));
    if constexpr (buildFlavor() == InstrumentFlavor::advanced)
        params.push_back (std::make_unique<juce::AudioParameterChoice> ("LFO3ASSIGNDEST", "LFO3 Assign Destination", matrixDestinationChoices(), lfo3AssignDestinationDefault));
    params.push_back (std::make_unique<juce::AudioParameterFloat> ("RHYTHMGATE_DEPTH", "Rhythm Gate Depth", 0.0f, 1.0f, rhythmDepthDefault));
    params.push_back (std::make_unique<juce::AudioParameterChoice> ("FXTYPE", "FX Type", juce::StringArray { "Off", "Distortion", "Character", "Chorus", "Phaser", "Flanger", "Ring Mod", "Freq Shift" }, fxTypeDefault));
    if constexpr (buildFlavor() == InstrumentFlavor::advanced)
        params.push_back (std::make_unique<juce::AudioParameterChoice> ("SATURATIONTYPE", "Saturation Type", juce::StringArray { "Soft", "Warm", "Drive", "Fold" }, saturationTypeDefault));
    params.push_back (std::make_unique<juce::AudioParameterFloat> ("FXMIX", "FX Mix", 0.0f, 1.0f, fxMixDefault));
    params.push_back (std::make_unique<juce::AudioParameterFloat> ("FXINTENSITY", "FX Intensity", 0.0f, 1.0f, fxIntensityDefault));
    if constexpr (buildFlavor() == InstrumentFlavor::advanced)
        params.push_back (std::make_unique<juce::AudioParameterFloat> ("FXRATE", "FX Rate", 0.02f, 12.0f, fxRateDefault));
    if constexpr (buildFlavor() == InstrumentFlavor::advanced)
        params.push_back (std::make_unique<juce::AudioParameterFloat> ("FXCOLOUR", "FX Colour", 0.0f, 1.0f, fxColourDefault));
    if constexpr (buildFlavor() == InstrumentFlavor::advanced)
        params.push_back (std::make_unique<juce::AudioParameterFloat> ("FXSPREAD", "FX Spread", 0.0f, 1.0f, fxSpreadDefault));
    params.push_back (std::make_unique<juce::AudioParameterFloat> ("DELAYSEND", "Delay Send", 0.0f, 1.0f, delaySendDefault));
    params.push_back (std::make_unique<juce::AudioParameterFloat> ("DELAYTIME", "Delay Time", 0.05f, 1.2f, delayTimeDefault));
    params.push_back (std::make_unique<juce::AudioParameterFloat> ("DELAYFEEDBACK", "Delay Feedback", 0.0f, 0.92f, delayFeedbackDefault));
    params.push_back (std::make_unique<juce::AudioParameterFloat> ("REVERBMIX", "Reverb Mix", 0.0f, 1.0f, reverbMixDefault));
    if constexpr (buildFlavor() == InstrumentFlavor::advanced)
    {
        params.push_back (std::make_unique<juce::AudioParameterFloat> ("REVERBTIME", "Reverb Time", 0.1f, 1.0f, reverbTimeDefault));
        params.push_back (std::make_unique<juce::AudioParameterFloat> ("REVERBDAMP", "Reverb Damping", 0.0f, 1.0f, reverbDampingDefault));
        params.push_back (std::make_unique<juce::AudioParameterFloat> ("LOWEQGAIN", "Low EQ Gain", -16.0f, 16.0f, lowEqGainDefault));
        params.push_back (std::make_unique<juce::AudioParameterFloat> ("LOWEQFREQ", "Low EQ Freq", 40.0f, 1200.0f, lowEqFreqDefault));
        params.push_back (std::make_unique<juce::AudioParameterFloat> ("LOWEQQ", "Low EQ Q", 0.3f, 2.5f, lowEqQDefault));
        params.push_back (std::make_unique<juce::AudioParameterFloat> ("MIDEQGAIN", "Mid EQ Gain", -16.0f, 16.0f, midEqGainDefault));
        params.push_back (std::make_unique<juce::AudioParameterFloat> ("MIDEQFREQ", "Mid EQ Freq", 120.0f, 8000.0f, midEqFreqDefault));
        params.push_back (std::make_unique<juce::AudioParameterFloat> ("MIDEQQ", "Mid EQ Q", 0.3f, 8.0f, midEqQDefault));
        params.push_back (std::make_unique<juce::AudioParameterFloat> ("HIGHEQGAIN", "High EQ Gain", -16.0f, 16.0f, highEqGainDefault));
        params.push_back (std::make_unique<juce::AudioParameterFloat> ("HIGHEQFREQ", "High EQ Freq", 1200.0f, 16000.0f, highEqFreqDefault));
        params.push_back (std::make_unique<juce::AudioParameterFloat> ("HIGHEQQ", "High EQ Q", 0.3f, 2.5f, highEqQDefault));

        for (int slotIndex = 0; slotIndex < 6; ++slotIndex)
        {
            const auto slotLabel = juce::String ("Matrix ") + juce::String (slotIndex + 1);
            params.push_back (std::make_unique<juce::AudioParameterChoice> ("MATRIX" + juce::String (slotIndex + 1) + "SOURCE",
                                                                            slotLabel + " Source",
                                                                            matrixSourceChoices(),
                                                                            0));
            for (int targetIndex = 0; targetIndex < 3; ++targetIndex)
            {
                const auto targetLabel = juce::String (" Target ") + juce::String (targetIndex + 1);
                params.push_back (std::make_unique<juce::AudioParameterFloat> ("MATRIX" + juce::String (slotIndex + 1) + "AMOUNT" + juce::String (targetIndex + 1),
                                                                                slotLabel + targetLabel + " Amount",
                                                                                -1.0f,
                                                                                1.0f,
                                                                                0.0f));
                params.push_back (std::make_unique<juce::AudioParameterChoice> ("MATRIX" + juce::String (slotIndex + 1) + "DEST" + juce::String (targetIndex + 1),
                                                                                slotLabel + targetLabel + " Destination",
                                                                                matrixDestinationChoices(),
                                                                                0));
            }
        }
    }

    if constexpr (isSynthDrumFlavor())
    {
        for (size_t index = 0; index < drumVoiceLevelParamIds.size(); ++index)
        {
            params.push_back (std::make_unique<juce::AudioParameterFloat> (drumVoiceLevelParamIds[index],
                                                                            drumVoiceLevelNames[index],
                                                                            0.0f, 1.5f,
                                                                            drumVoiceLevelDefaults[index]));
        }
    }
    else if constexpr (buildFlavor() == InstrumentFlavor::vec1DrumPad)
    {
        const auto sustainRange = juce::NormalisableRange<float> (0.0f, 120.0f, 0.01f, 0.35f);
        const auto releaseRange = juce::NormalisableRange<float> (0.0f, 12.0f, 0.01f, 0.4f);
        for (int padIndex = 0; padIndex < vecPadCount; ++padIndex)
        {
            const auto padTitle = juce::String (vecPadTitles[static_cast<size_t> (padIndex)]);
            params.push_back (std::make_unique<juce::AudioParameterFloat> (externalPadLevelParameterIdForIndex (padIndex),
                                                                            padTitle + " Level",
                                                                            0.0f, 1.5f,
                                                                            1.0f));
            params.push_back (std::make_unique<juce::AudioParameterFloat> (externalPadSustainParameterIdForIndex (padIndex),
                                                                            padTitle + " Sustain",
                                                                            sustainRange,
                                                                            120.0f));
            params.push_back (std::make_unique<juce::AudioParameterFloat> (externalPadReleaseParameterIdForIndex (padIndex),
                                                                            padTitle + " Release",
                                                                            releaseRange,
                                                                            0.2f));
            params.push_back (std::make_unique<juce::AudioParameterInt> (externalPadSampleParameterIdForIndex (padIndex),
                                                                          padTitle + " Sample",
                                                                          0,
                                                                          maxVecPadSampleChoices - 1,
                                                                          0));
        }
    }

    params.push_back (std::make_unique<juce::AudioParameterChoice> ("FILTERSLOPE", "Filter Slope",
                                                                    juce::StringArray { "12 dB", "16 dB", "24 dB" },
                                                                    filterSlopeDefault));
    params.push_back (std::make_unique<juce::AudioParameterChoice> ("FILTER2SLOPE", "Filter 2 Slope",
                                                                    juce::StringArray { "12 dB", "16 dB", "24 dB" },
                                                                    filter2SlopeDefault));

    // Append only. Preserve the published VST parameter order and filter enum values.
    if constexpr (! supportsOffFilterChoice())
        params.push_back (std::make_unique<juce::AudioParameterBool> ("FILTERBYPASS", "Filter Bypass", false));
    if constexpr (buildFlavor() == InstrumentFlavor::padSynth)
    {
        params.push_back (std::make_unique<juce::AudioParameterFloat> ("PADGAIN", "Pad Output", -24.0f, 12.0f, 0.0f));
        params.push_back (std::make_unique<juce::AudioParameterFloat> ("PADMOTION", "Drift Rate", 0.01f, 1.0f, 0.08f));
        params.push_back (std::make_unique<juce::AudioParameterFloat> ("PADBODY", "Sub Body", 0.0f, 0.5f, 0.10f));
        params.push_back (std::make_unique<juce::AudioParameterFloat> ("PADAIR", "Air", 0.01f, 0.35f, 0.03f));
    }
    // Mutagen resolves this per-instance read switch once when binding automation.
    params.push_back (std::make_unique<juce::AudioParameterBool> ("AUTOMATIONBYPASS", "Automation Bypass", false));
    // Keep all original parameter IDs, ordering and normalisation intact.
    if constexpr (! isSynthDrumFlavor())
        params.push_back (std::make_unique<juce::AudioParameterBool> ("LOGENV", "Log Envelope", true));
    if constexpr (! isDrumFlavor())
    {
        if constexpr (buildFlavor() != InstrumentFlavor::advanced)
        {
            if constexpr (voiceLimitForFlavor() > 1)
                params.push_back (std::make_unique<juce::AudioParameterBool> ("MONOENABLE", "Mono Enabled", false));
            params.push_back (std::make_unique<juce::AudioParameterFloat> ("PORTAMENTO", "Portamento", 0.0f, 1.5f, 0.0f));
        }
        juce::StringArray glide { "Off", "Legato", "Always" };
        if constexpr (buildFlavor() == InstrumentFlavor::advanced) glide.add ("Vintage");
        params.push_back (std::make_unique<juce::AudioParameterChoice> ("GLIDEMODE", "Glide Mode", glide, 2));
        params.push_back (std::make_unique<juce::AudioParameterFloat> ("PITCHOFFSET", "Pitch Offset", -12.0f, 12.0f, 0.0f));
        params.push_back (std::make_unique<juce::AudioParameterInt> ("BENDRANGE", "Pitch Bend Range", 0, 24, 2));
        params.push_back (std::make_unique<juce::AudioParameterFloat> ("VIBRATE", "Vibrato Rate", 0.1f, 12.0f, 5.25f));
        params.push_back (std::make_unique<juce::AudioParameterFloat> ("VIBDEPTH", "Vibrato Depth", 0.0f, 120.0f, 0.0f));
        params.push_back (std::make_unique<juce::AudioParameterFloat> ("VIBDELAY", "Vibrato Delay", 0.0f, 2.0f, 0.0f));
        params.push_back (std::make_unique<juce::AudioParameterFloat> ("VIBFADE", "Vibrato Fade", 0.0f, 2.0f, 0.12f));
        params.push_back (std::make_unique<juce::AudioParameterFloat> ("WHEELDEPTH", "Wheel Vibrato", 0.0f, 120.0f, 35.0f));
        if constexpr (supportsStack())
        {
            params.push_back (std::make_unique<juce::AudioParameterChoice> ("STACKVOICES", "Voice Stack",
                juce::StringArray { "Patch", "1", "2", "3", "4", "5", "6", "7", "8" }, 0));
            params.push_back (std::make_unique<juce::AudioParameterFloat> ("STACKPHASE", "Stack Phase", 0.0f, 1.0f, 0.34f));
            if constexpr (hasOscTone())
                params.push_back (std::make_unique<juce::AudioParameterFloat> ("OSCTONE", "Osc Brightness", 0.0f, 1.0f,
                    buildFlavor() == InstrumentFlavor::bassSynth ? 0.13f : 0.31f));
        }
    }
    if constexpr (buildFlavor() == InstrumentFlavor::vec1DrumPad)
    {
        params.push_back (std::make_unique<juce::AudioParameterChoice> ("VECKIT", "Drum Kit",
            drumKitNames(), 0));
        for (int i = 0; i < vecPadCount; ++i)
        {
            const auto title = juce::String (vecPadTitles[(size_t) i]);
            params.push_back (std::make_unique<juce::AudioParameterFloat> (padTuningId (i), title + " Tune",
                juce::NormalisableRange<float> (-12.0f, 12.0f, 0.01f), 0.0f));
            params.push_back (std::make_unique<juce::AudioParameterFloat> (padAttackId (i), title + " Attack",
                juce::NormalisableRange<float> (0.0f, .080f, .00001f, .4f), 0.0f));
            params.push_back (std::make_unique<juce::AudioParameterInt> (linnVariantId (i),
                "Linn " + juce::String (vecPadMidiStart + i) + " Variant", 0, 31, 0));
        }
        params.push_back (std::make_unique<juce::AudioParameterBool> ("VECCONSOLE", "Linn Mix", false));
        params.push_back (std::make_unique<juce::AudioParameterBool> ("VECROOM", "Live Room", false));
        // Appended after all existing IDs. Zero keeps the original pad on every kit.
        for (int i = 0; i < vecPadCount; ++i)
            params.push_back (std::make_unique<juce::AudioParameterInt> (personalPadId (i),
                juce::String (vecPadTitles[(size_t) i]) + " Library", 0, maxVecPadSampleChoices - 1, 0));
        params.push_back (std::make_unique<juce::AudioParameterBool> ("VECCONCERT", "Concert Percussion", false));
        for (int i = 0; i < vecPadCount; ++i)
            params.push_back (std::make_unique<juce::AudioParameterFloat> (padPanId (i),
                juce::String (vecPadTitles[(size_t) i]) + " Pan", -1.0f, 1.0f, 0.0f));
    }
    if constexpr (buildFlavor() == InstrumentFlavor::sampler)
        params.push_back (std::make_unique<juce::AudioParameterChoice> ("SESSIONVOICE", "Session Voice",
            juce::StringArray { "Original", "Finger DI", "Pick DI", "Motor Bass", "Phase Relay", "Muted Wire",
                                "Analog Horn", "Bow Ensemble", "Prism Lead", "Low Rev" }, 0));
    // Preserve every existing VST parameter index. When enabled the amplitude
    // envelope follows MIDI note-off, including its normal release stage.
    if constexpr (buildFlavor() == InstrumentFlavor::advanced)
    {
        params.push_back (std::make_unique<juce::AudioParameterBool> ("OSCFULLNOTE", "Osc Full Note", false));
        params.push_back (std::make_unique<juce::AudioParameterBool> ("VXON", "Vocal Enabled", false));
        params.push_back (std::make_unique<juce::AudioParameterFloat> ("VXMIX", "Vocal Mix", 0.0f, 100.0f, 100.0f));
        params.push_back (std::make_unique<juce::AudioParameterChoice> ("VXMODE", "Vocal Mode", juce::StringArray { "Vowels", "Manual" }, 0));
        params.push_back (std::make_unique<juce::AudioParameterFloat> ("VXVOWEL", "Vocal Vowel", 0.0f, 4.0f, 0.0f));
        params.push_back (std::make_unique<juce::AudioParameterFloat> ("VXSHIFT", "Vocal Shift", -12.0f, 12.0f, 0.0f));
        params.push_back (std::make_unique<juce::AudioParameterFloat> ("VXQ", "Vocal Focus", 0.6f, 16.0f, 5.0f));
        params.push_back (std::make_unique<juce::AudioParameterFloat> ("VXAIR", "Vocal Breath", 0.0f, 100.0f, 3.0f));
        params.push_back (std::make_unique<juce::AudioParameterFloat> ("VXGRIT", "Vocal Grit", 0.0f, 100.0f, 5.0f));
        params.push_back (std::make_unique<juce::AudioParameterFloat> ("VXF1", "Vocal F1", 100.0f, 1650.0f, 800.0f));
        params.push_back (std::make_unique<juce::AudioParameterFloat> ("VXG1", "Vocal Gain 1", -36.0f, 18.0f, 0.0f));
        params.push_back (std::make_unique<juce::AudioParameterFloat> ("VXF2", "Vocal F2", 300.0f, 2800.0f, 1170.0f));
        params.push_back (std::make_unique<juce::AudioParameterFloat> ("VXG2", "Vocal Gain 2", -36.0f, 18.0f, -2.0f));
        params.push_back (std::make_unique<juce::AudioParameterFloat> ("VXF3", "Vocal F3", 550.0f, 4800.0f, 2530.0f));
        params.push_back (std::make_unique<juce::AudioParameterFloat> ("VXG3", "Vocal Gain 3", -36.0f, 18.0f, -5.0f));
        params.push_back (std::make_unique<juce::AudioParameterFloat> ("VXF4", "Vocal F4", 850.0f, 8200.0f, 3530.0f));
        params.push_back (std::make_unique<juce::AudioParameterFloat> ("VXG4", "Vocal Gain 4", -36.0f, 18.0f, -9.0f));
        params.push_back (std::make_unique<juce::AudioParameterFloat> ("VXNF", "Vocal Notch", 110.0f, 8200.0f, 1350.0f));
        params.push_back (std::make_unique<juce::AudioParameterFloat> ("VXNQ", "Vocal Notch Q", 0.4f, 14.0f, 3.0f));
        params.push_back (std::make_unique<juce::AudioParameterFloat> ("VXND", "Vocal Notch Depth", 0.0f, 100.0f, 0.0f));
        params.push_back (std::make_unique<juce::AudioParameterFloat> ("VXPF", "Vocal Presence", 300.0f, 10500.0f, 3300.0f));
        params.push_back (std::make_unique<juce::AudioParameterFloat> ("VXPG", "Vocal Presence Gain", -15.0f, 15.0f, 0.0f));
        params.push_back (std::make_unique<juce::AudioParameterFloat> ("VXT", "Vocal Time", 5.0f, 1100.0f, 155.0f));
        params.push_back (std::make_unique<juce::AudioParameterChoice> ("VXSHAPE", "Vocal Shape", juce::StringArray { "Pluck", "Glide", "Swell", "Pulse", "Double" }, 0));
        params.push_back (std::make_unique<juce::AudioParameterFloat> ("VXMOD", "Vocal Motion", -100.0f, 100.0f, 0.0f));
        params.push_back (std::make_unique<juce::AudioParameterFloat> ("VXPUSH", "Vocal Accent", -18.0f, 12.0f, 0.0f));
    }
    if constexpr (! isDrumFlavor())
        for (const auto& spec : mutagen::tone::controls)
            params.push_back (mutagen::tone::makeParameter (spec));
    if constexpr (buildFlavor() == InstrumentFlavor::vec1DrumPad)
        for (const auto& spec : mutagen::kick::controls)
            params.push_back (std::make_unique<juce::AudioParameterFloat> (spec.id, spec.name,
                                spec.minimum, spec.maximum, spec.initial));
   #if defined(MUTAGEN_RECORDED_VOICES)
    auto addRecordedControls = [&]
    {
        auto names = mutagen::recital::Bank::shared().names;
       #if AIMS_INSTRUMENT_FLAVOR == 12
        if (names.size() > 5) names.removeRange (5, names.size() - 5);
       #endif
        params.push_back (std::make_unique<juce::AudioParameterChoice> ("RECVOICE", "Recorded Voice", names, 0));
        params.push_back (std::make_unique<juce::AudioParameterFloat> ("RECMIX", "Recorded Mix", 0.f, 100.f, 100.f));
    };
    // The choir gained recordings after its depth and harmonic controls.
    // Keep the exact order used by earlier hosts for every instrument.
   #if AIMS_INSTRUMENT_FLAVOR != 20
    addRecordedControls();
   #endif
   #endif
    if constexpr (! isDrumFlavor())
        for (const auto& spec : mutagen::harmonic::controls)
            params.push_back (mutagen::harmonic::parameter (spec));
   #if AIMS_INSTRUMENT_FLAVOR == 20
    params.push_back (std::make_unique<juce::AudioParameterFloat> ("ACDEPTH", "Choir Depth", 0.f, 100.f, 0.f));
   #if defined(MUTAGEN_RECORDED_VOICES)
    addRecordedControls();
   #endif
   #elif AIMS_INSTRUMENT_FLAVOR == 12 && defined(MUTAGEN_RECORDED_VOICES)
    params.push_back (std::make_unique<juce::AudioParameterChoice> ("SECBOW", "Section Bowing",
        juce::StringArray { "As played", "Spiccato", "Tremolo" }, 0));
   #endif
   #if AIMS_ADAGIO
    for (const auto& spec : mutagen::adagio::controls)
        params.push_back (std::make_unique<juce::AudioParameterFloat> (spec.id, spec.name, 0.f,
                                                                       spec.maximum, spec.initial));
   #endif
   #if AIMS_STRIKE_FM
    for (const auto& spec : mutagen::strike::controls)
        params.push_back (std::make_unique<juce::AudioParameterFloat> (spec.id, spec.label,
                                                                       spec.lo, spec.hi, spec.initial));
   #endif
    if constexpr (buildFlavor() == InstrumentFlavor::vec1DrumPad)
        for (int pad=mutagen::percussion::first; pad<=mutagen::percussion::last; ++pad)
            for (size_t i=0; i<std::size(mutagen::percussion::controls); ++i)
            {
                const auto& c=mutagen::percussion::controls[i];
                const auto title=juce::String(vecPadTitles[(size_t)pad]) + " " + c.suffix;
                params.push_back (std::make_unique<juce::AudioParameterFloat> (
                    juce::String(mutagen::percussion::id(pad,i)),title,c.minimum,c.maximum,c.initial));
            }
    if constexpr (buildFlavor() == InstrumentFlavor::vec1DrumPad)
    {
        for (int pad=0;pad<vecPadCount;++pad)
            params.push_back (std::make_unique<juce::AudioParameterChoice> (
                juce::String(mutagen::modes::assignment(pad)),juce::String(vecPadTitles[(size_t)pad])+" Ring",
                juce::StringArray {"Off","A","B","C"},0));
        for (int bank=0;bank<mutagen::modes::banks;++bank)
            for (int i=0;i<mutagen::modes::size;++i)
            {
                const auto c=mutagen::modes::control(bank,i);
                params.push_back (std::make_unique<juce::AudioParameterFloat> (
                    juce::String(mutagen::modes::id(bank,i)),juce::String(c.name),c.minimum,c.maximum,c.initial));
            }
    }
   #if AIMS_LEAD_TEXTURE
    for (const auto& spec : mutagen::texture::controls)
        params.push_back (std::make_unique<juce::AudioParameterFloat> (spec.id, spec.name, 0.f,
                                                                       100.f, spec.initial));
   #endif
    return { params.begin(), params.end() };
}

void AdvancedVSTiAudioProcessor::setParameterActual (const char* paramId, float value)
{
    auto* parameter = apvts.getParameter (paramId);
    if (parameter == nullptr)
        return;

    if (parameter->getValue() == parameter->convertTo0to1 (value))
        return;
    parameter->beginChangeGesture();
    parameter->setValueNotifyingHost (parameter->convertTo0to1 (value));
    parameter->endChangeGesture();
}

void AdvancedVSTiAudioProcessor::applyPresetByIndex (int presetIndex)
{
    parameterEpoch.fetch_add (1);
    // Factory patches specify overrides. Start from declared defaults, so a
    // preceding patch cannot leak its release, oscillator or modulation values.
    for (auto* param : getParameters())
        if (auto* identified = dynamic_cast<juce::AudioProcessorParameterWithID*> (param))
            if (identified->paramID != "PRESET" && identified->paramID != "AUTOMATIONBYPASS" && param->getValue() != param->getDefaultValue())
                param->setValueNotifyingHost (param->getDefaultValue());
    currentProgramIndex = juce::jlimit (0, juce::jmax (0, getNumPrograms() - 1), presetIndex);
    int studioProgram = -1;
    if constexpr (buildFlavor() == InstrumentFlavor::advanced)
    {
        studioProgram = presetIndex - (getNumPrograms() - studioVirus::count);
        // The Astral sessions use Init Saw as their starting point.
        if (studioVirus::isAstral (studioProgram))
            presetIndex = 0;
    }

    setParameterActual ("LFO1PITCH", 0.0f);
    setParameterActual ("LFO2FILTER", 0.0f);
    setParameterActual ("RHYTHMGATE_DEPTH", 0.0f);
    setParameterActual ("ARPMODE", 0.0f);
    setParameterActual ("ARPRATE", 4.0f);
    setParameterActual ("ARPPATTERN", 0.0f);
    setParameterActual ("ARPOCTAVES", 0.0f);
    setParameterActual ("ARPSWING", 0.0f);
    setParameterActual ("ARPGATE", 0.85f);
    setParameterActual ("LFO1RATE", 0.1f);
    setParameterActual ("LFO2RATE", 0.1f);
    if constexpr (buildFlavor() == InstrumentFlavor::advanced)
    {
        setParameterActual ("LFO1ENVMODE", 0.0f);
        setParameterActual ("LFO2ENVMODE", 0.0f);
        setParameterActual ("LFO3SHAPE", 0.0f);
        setParameterActual ("LFO3ENVMODE", 1.0f);
    }
    setParameterActual ("FILTERSLOPE", 0.0f);
    setParameterActual ("FILTER2SLOPE", 0.0f);
    if constexpr (buildFlavor() == InstrumentFlavor::advanced)
    {
        setParameterActual ("MASTERLEVEL", 1.0f);
        setParameterActual ("MONOENABLE", 0.0f);
        setParameterActual ("PORTAMENTO", 0.0f);
        setParameterActual ("ARPENABLE", 0.0f);
        setParameterActual ("LFO1ENABLE", 1.0f);
        setParameterActual ("LFO2ENABLE", 1.0f);
        setParameterActual ("LFO3ENABLE", 1.0f);
        setParameterActual ("PANORAMA", 0.0f);
        setParameterActual ("KEYFOLLOW", 0.22f);
        setParameterActual ("RESONANCE2", 0.24f);
        setParameterActual ("SATURATIONTYPE", 0.0f);
        setParameterActual ("FXTYPE", 0.0f);
        setParameterActual ("FXMIX", 0.16f);
        setParameterActual ("FXINTENSITY", 0.24f);
        setParameterActual ("FXRATE", 0.42f);
        setParameterActual ("FXCOLOUR", 0.54f);
        setParameterActual ("FXSPREAD", 0.48f);
        setParameterActual ("DELAYSEND", 0.08f);
        setParameterActual ("DELAYTIME", 0.34f);
        setParameterActual ("DELAYFEEDBACK", 0.22f);
        setParameterActual ("REVERBMIX", 0.12f);
        setParameterActual ("REVERBTIME", 0.48f);
        setParameterActual ("REVERBDAMP", 0.4f);
        setParameterActual ("LOWEQGAIN", 0.0f);
        setParameterActual ("LOWEQFREQ", 220.0f);
        setParameterActual ("LOWEQQ", 0.8f);
        setParameterActual ("MIDEQGAIN", 0.0f);
        setParameterActual ("MIDEQFREQ", 1400.0f);
        setParameterActual ("MIDEQQ", 1.1f);
        setParameterActual ("HIGHEQGAIN", 0.0f);
        setParameterActual ("HIGHEQFREQ", 5000.0f);
        setParameterActual ("HIGHEQQ", 0.8f);
    }

    if constexpr (buildFlavor() == InstrumentFlavor::bassSynth)
    {
        switch (presetIndex)
        {
            case 1:
                setParameterActual ("OSCTYPE", 1.0f);
                setParameterActual ("CUTOFF", 320.0f);
                setParameterActual ("RESONANCE", 0.2f);
                setParameterActual ("FILTERENVAMOUNT", 0.34f);
                setParameterActual ("AMPDECAY", 0.16f);
                setParameterActual ("AMPSUSTAIN", 0.76f);
                break;
            case 2:
                setParameterActual ("OSCTYPE", 2.0f);
                setParameterActual ("CUTOFF", 210.0f);
                setParameterActual ("RESONANCE", 0.16f);
                setParameterActual ("FILTERENVAMOUNT", 0.28f);
                setParameterActual ("AMPDECAY", 0.14f);
                setParameterActual ("AMPSUSTAIN", 0.7f);
                break;
            case 3:
                setParameterActual ("OSCTYPE", 1.0f);
                setParameterActual ("CUTOFF", 430.0f);
                setParameterActual ("RESONANCE", 0.22f);
                setParameterActual ("FILTERENVAMOUNT", 0.46f);
                setParameterActual ("AMPDECAY", 0.11f);
                setParameterActual ("AMPSUSTAIN", 0.42f);
                setParameterActual ("AMPRELEASE", 0.09f);
                break;
            default:
                setParameterActual ("OSCTYPE", 0.0f);
                setParameterActual ("CUTOFF", 170.0f);
                setParameterActual ("RESONANCE", 0.14f);
                setParameterActual ("FILTERENVAMOUNT", 0.2f);
                setParameterActual ("AMPDECAY", 0.14f);
                setParameterActual ("AMPSUSTAIN", 0.82f);
                setParameterActual ("AMPRELEASE", 0.1f);
                break;
        }
    }
    else if constexpr (buildFlavor() == InstrumentFlavor::stringSynth)
    {
        auto applyStringSettings = [this] (std::initializer_list<std::pair<const char*, float>> settings)
        {
            for (const auto& setting : settings)
                setParameterActual (setting.first, setting.second);
        };

        applyStringSettings ({
            { "POLYPHONY", 16.0f },
            { "OSCTYPE", 1.0f },
            { "UNISON", 4.0f },
            { "DETUNE", 0.035f },
            { "OSCGATE", 8.0f },
            { "FILTERTYPE", 0.0f },
            { "CUTOFF", 3200.0f },
            { "RESONANCE", 0.12f },
            { "FILTERENVAMOUNT", 0.08f },
            { "AMPATTACK", 0.3f },
            { "AMPDECAY", 0.7f },
            { "AMPSUSTAIN", 0.88f },
            { "AMPRELEASE", 1.1f },
            { "FILTATTACK", 0.12f },
            { "FILTDECAY", 0.52f },
            { "FILTSUSTAIN", 0.72f },
            { "FILTRELEASE", 0.9f },
            { "FXTYPE", 3.0f },
            { "FXMIX", 0.16f },
            { "FXINTENSITY", 0.24f },
            { "DELAYSEND", 0.08f },
            { "DELAYTIME", 0.34f },
            { "DELAYFEEDBACK", 0.22f },
            { "REVERBMIX", 0.14f },
        });

        switch (presetIndex)
        {
            case 1:
                applyStringSettings ({
                    { "OSCTYPE", 2.0f }, { "UNISON", 4.0f }, { "DETUNE", 0.028f }, { "CUTOFF", 2500.0f },
                    { "AMPATTACK", 0.48f }, { "AMPRELEASE", 1.5f }, { "FXMIX", 0.12f }, { "REVERBMIX", 0.22f },
                });
                break;
            case 2:
                applyStringSettings ({
                    { "UNISON", 2.0f }, { "DETUNE", 0.018f }, { "OSCGATE", 2.2f }, { "CUTOFF", 1800.0f },
                    { "RESONANCE", 0.18f }, { "FILTERENVAMOUNT", 0.24f }, { "AMPATTACK", 0.03f }, { "AMPDECAY", 0.26f },
                    { "AMPSUSTAIN", 0.66f }, { "AMPRELEASE", 0.28f }, { "FILTATTACK", 0.001f }, { "FILTDECAY", 0.18f },
                    { "FILTSUSTAIN", 0.16f }, { "FILTRELEASE", 0.1f }, { "FXTYPE", 1.0f }, { "FXMIX", 0.04f },
                    { "FXINTENSITY", 0.12f }, { "DELAYSEND", 0.02f }, { "REVERBMIX", 0.06f },
                });
                break;
            case 3:
                applyStringSettings ({
                    { "OSCTYPE", 2.0f }, { "POLYPHONY", 24.0f }, { "UNISON", 4.0f }, { "DETUNE", 0.034f },
                    { "CUTOFF", 2200.0f }, { "FILTERENVAMOUNT", 0.12f }, { "AMPATTACK", 0.36f }, { "AMPRELEASE", 1.9f },
                    { "FXMIX", 0.18f }, { "FXINTENSITY", 0.28f }, { "REVERBMIX", 0.28f },
                });
                break;
            case 4:
                applyStringSettings ({
                    { "POLYPHONY", 32.0f }, { "UNISON", 6.0f }, { "DETUNE", 0.06f }, { "CUTOFF", 4000.0f },
                    { "FILTERENVAMOUNT", 0.18f }, { "AMPATTACK", 1.2f }, { "AMPRELEASE", 2.8f }, { "FXMIX", 0.24f },
                    { "FXINTENSITY", 0.34f }, { "DELAYSEND", 0.14f }, { "DELAYTIME", 0.46f }, { "DELAYFEEDBACK", 0.32f },
                    { "REVERBMIX", 0.24f },
                });
                break;
            case 5:
                applyStringSettings ({
                    { "UNISON", 4.0f }, { "DETUNE", 0.032f }, { "CUTOFF", 3300.0f }, { "AMPATTACK", 0.22f },
                    { "AMPDECAY", 0.52f }, { "AMPSUSTAIN", 0.82f }, { "AMPRELEASE", 0.9f }, { "FILTATTACK", 0.08f },
                    { "FILTDECAY", 0.36f }, { "FILTSUSTAIN", 0.58f }, { "FILTRELEASE", 0.56f }, { "FXMIX", 0.08f },
                    { "DELAYSEND", 0.04f }, { "REVERBMIX", 0.1f },
                });
                break;
            case 6:
                applyStringSettings ({
                    { "UNISON", 6.0f }, { "DETUNE", 0.044f }, { "CUTOFF", 4100.0f }, { "AMPATTACK", 0.18f },
                    { "AMPRELEASE", 1.2f }, { "FXMIX", 0.24f }, { "FXINTENSITY", 0.36f }, { "DELAYSEND", 0.05f },
                    { "REVERBMIX", 0.18f },
                });
                break;
            case 7:
                applyStringSettings ({
                    { "OSCTYPE", 2.0f }, { "UNISON", 2.0f }, { "DETUNE", 0.015f }, { "OSCGATE", 3.4f }, { "CUTOFF", 2600.0f },
                    { "RESONANCE", 0.2f }, { "FILTERENVAMOUNT", 0.3f }, { "AMPATTACK", 0.08f }, { "AMPDECAY", 0.25f },
                    { "AMPSUSTAIN", 0.7f }, { "AMPRELEASE", 0.35f }, { "FILTATTACK", 0.001f }, { "FILTDECAY", 0.22f },
                    { "FILTSUSTAIN", 0.24f }, { "FILTRELEASE", 0.18f }, { "FXTYPE", 2.0f }, { "FXMIX", 0.14f },
                    { "FXINTENSITY", 0.22f },
                });
                break;
            case 8:
                applyStringSettings ({
                    { "POLYPHONY", 32.0f }, { "UNISON", 5.0f }, { "DETUNE", 0.052f }, { "CUTOFF", 3000.0f },
                    { "FILTERENVAMOUNT", 0.1f }, { "AMPATTACK", 0.9f }, { "AMPRELEASE", 2.4f }, { "FXMIX", 0.18f },
                    { "FXINTENSITY", 0.28f }, { "REVERBMIX", 0.24f },
                });
                break;
            case 9:
                applyStringSettings ({
                    { "POLYPHONY", 12.0f }, { "UNISON", 2.0f }, { "DETUNE", 0.012f }, { "OSCGATE", 2.0f }, { "CUTOFF", 1400.0f },
                    { "FILTERENVAMOUNT", 0.18f }, { "AMPATTACK", 0.02f }, { "AMPDECAY", 0.3f }, { "AMPSUSTAIN", 0.52f },
                    { "AMPRELEASE", 0.38f }, { "FILTATTACK", 0.001f }, { "FILTDECAY", 0.18f }, { "FILTSUSTAIN", 0.18f },
                    { "FILTRELEASE", 0.18f }, { "FXTYPE", 0.0f }, { "FXMIX", 0.0f }, { "DELAYSEND", 0.0f }, { "REVERBMIX", 0.08f },
                });
                break;
            case 10:
                applyStringSettings ({
                    { "POLYPHONY", 24.0f }, { "UNISON", 4.0f }, { "DETUNE", 0.03f }, { "CUTOFF", 3600.0f },
                    { "FILTERENVAMOUNT", 0.1f }, { "AMPATTACK", 0.24f }, { "AMPRELEASE", 1.2f }, { "FXTYPE", 2.0f },
                    { "FXMIX", 0.2f }, { "FXINTENSITY", 0.4f }, { "REVERBMIX", 0.18f },
                });
                break;
            case 11:
                applyStringSettings ({
                    { "POLYPHONY", 8.0f }, { "UNISON", 3.0f }, { "DETUNE", 0.02f }, { "CUTOFF", 1200.0f },
                    { "RESONANCE", 0.24f }, { "FILTERENVAMOUNT", 0.06f }, { "AMPATTACK", 0.16f }, { "AMPRELEASE", 1.4f },
                    { "FXTYPE", 0.0f }, { "FXMIX", 0.0f }, { "DELAYSEND", 0.0f }, { "REVERBMIX", 0.12f },
                });
                break;
            case 12:
                applyStringSettings ({
                    { "UNISON", 4.0f }, { "DETUNE", 0.04f }, { "CUTOFF", 5200.0f }, { "FILTERENVAMOUNT", 0.28f },
                    { "AMPATTACK", 0.35f }, { "AMPRELEASE", 1.6f }, { "FILTATTACK", 0.04f }, { "FILTDECAY", 0.7f },
                    { "FILTSUSTAIN", 0.48f }, { "FILTRELEASE", 1.1f }, { "FXTYPE", 4.0f }, { "FXMIX", 0.18f },
                    { "FXINTENSITY", 0.26f }, { "DELAYSEND", 0.08f }, { "REVERBMIX", 0.16f },
                });
                break;
            case 13:
                applyStringSettings ({
                    { "POLYPHONY", 32.0f }, { "UNISON", 6.0f }, { "DETUNE", 0.065f }, { "CUTOFF", 4600.0f },
                    { "AMPATTACK", 1.4f }, { "AMPRELEASE", 3.0f }, { "FXMIX", 0.28f }, { "FXINTENSITY", 0.36f },
                    { "DELAYSEND", 0.18f }, { "DELAYTIME", 0.52f }, { "DELAYFEEDBACK", 0.4f }, { "REVERBMIX", 0.3f },
                });
                break;
            case 14:
                applyStringSettings ({
                    { "POLYPHONY", 48.0f }, { "UNISON", 8.0f }, { "DETUNE", 0.08f }, { "CUTOFF", 3400.0f },
                    { "FILTERENVAMOUNT", 0.14f }, { "AMPATTACK", 0.8f }, { "AMPRELEASE", 2.5f }, { "FXMIX", 0.2f },
                    { "DELAYSEND", 0.1f }, { "REVERBMIX", 0.24f },
                });
                break;
            case 15:
                applyStringSettings ({
                    { "POLYPHONY", 4.0f }, { "UNISON", 2.0f }, { "DETUNE", 0.01f }, { "OSCGATE", 2.8f }, { "CUTOFF", 2100.0f },
                    { "RESONANCE", 0.22f }, { "FILTERENVAMOUNT", 0.32f }, { "AMPATTACK", 0.01f }, { "AMPDECAY", 0.18f },
                    { "AMPSUSTAIN", 0.78f }, { "AMPRELEASE", 0.2f }, { "FILTATTACK", 0.001f }, { "FILTDECAY", 0.18f },
                    { "FILTSUSTAIN", 0.2f }, { "FILTRELEASE", 0.1f }, { "FXTYPE", 1.0f }, { "FXMIX", 0.08f },
                    { "FXINTENSITY", 0.18f }, { "DELAYSEND", 0.02f }, { "REVERBMIX", 0.04f },
                });
                break;
            case 16:
                applyStringSettings ({
                    { "UNISON", 4.0f }, { "DETUNE", 0.045f }, { "CUTOFF", 1800.0f }, { "RESONANCE", 0.2f },
                    { "FILTERENVAMOUNT", 0.4f }, { "AMPATTACK", 0.12f }, { "AMPRELEASE", 1.8f }, { "FILTATTACK", 0.3f },
                    { "FILTDECAY", 1.6f }, { "FILTSUSTAIN", 0.12f }, { "FILTRELEASE", 1.2f }, { "FXTYPE", 2.0f },
                    { "FXMIX", 0.16f }, { "FXINTENSITY", 0.42f }, { "DELAYSEND", 0.1f }, { "REVERBMIX", 0.16f },
                });
                break;
            case 17:
                applyStringSettings ({
                    { "POLYPHONY", 24.0f }, { "UNISON", 5.0f }, { "DETUNE", 0.05f }, { "CUTOFF", 2400.0f },
                    { "FILTERENVAMOUNT", 0.14f }, { "AMPATTACK", 0.55f }, { "AMPRELEASE", 2.2f }, { "FXMIX", 0.2f },
                    { "FXINTENSITY", 0.3f }, { "DELAYSEND", 0.12f }, { "REVERBMIX", 0.34f },
                });
                break;
            case 18:
                applyStringSettings ({
                    { "POLYPHONY", 12.0f }, { "UNISON", 4.0f }, { "DETUNE", 0.022f }, { "CUTOFF", 900.0f },
                    { "RESONANCE", 0.3f }, { "FILTERENVAMOUNT", 0.05f }, { "AMPATTACK", 0.4f }, { "AMPDECAY", 0.8f },
                    { "AMPSUSTAIN", 0.7f }, { "AMPRELEASE", 1.5f }, { "FILTATTACK", 0.6f }, { "FILTDECAY", 1.8f },
                    { "FILTSUSTAIN", 0.4f }, { "FILTRELEASE", 1.4f }, { "FXTYPE", 4.0f }, { "FXMIX", 0.12f },
                    { "FXINTENSITY", 0.18f }, { "REVERBMIX", 0.26f },
                });
                break;
            case 19:
                applyStringSettings ({
                    { "UNISON", 4.0f }, { "DETUNE", 0.035f }, { "OSCGATE", 1.6f }, { "CUTOFF", 2000.0f },
                    { "FILTERENVAMOUNT", 0.36f }, { "AMPATTACK", 0.01f }, { "AMPDECAY", 0.22f }, { "AMPSUSTAIN", 0.46f },
                    { "AMPRELEASE", 0.18f }, { "FILTATTACK", 0.001f }, { "FILTDECAY", 0.16f }, { "FILTSUSTAIN", 0.14f },
                    { "FILTRELEASE", 0.14f }, { "FXMIX", 0.1f }, { "DELAYSEND", 0.06f }, { "REVERBMIX", 0.08f },
                });
                break;
            case 20:
                applyStringSettings ({
                    { "POLYPHONY", 32.0f }, { "UNISON", 8.0f }, { "DETUNE", 0.095f }, { "CUTOFF", 2800.0f },
                    { "AMPATTACK", 0.7f }, { "AMPRELEASE", 2.7f }, { "FXMIX", 0.3f }, { "FXINTENSITY", 0.42f },
                    { "DELAYSEND", 0.12f }, { "DELAYTIME", 0.38f }, { "DELAYFEEDBACK", 0.28f }, { "REVERBMIX", 0.25f },
                });
                break;
            case 21:
                applyStringSettings ({
                    { "UNISON", 3.0f }, { "DETUNE", 0.026f }, { "OSCGATE", 3.2f }, { "CUTOFF", 3100.0f },
                    { "FILTERENVAMOUNT", 0.22f }, { "AMPATTACK", 0.09f }, { "AMPDECAY", 0.42f }, { "AMPSUSTAIN", 0.74f },
                    { "AMPRELEASE", 0.52f }, { "FXTYPE", 2.0f }, { "FXMIX", 0.22f }, { "FXINTENSITY", 0.28f },
                    { "DELAYSEND", 0.08f }, { "REVERBMIX", 0.12f },
                });
                break;
            case 22:
                applyStringSettings ({
                    { "POLYPHONY", 24.0f }, { "UNISON", 5.0f }, { "DETUNE", 0.048f }, { "CUTOFF", 3600.0f },
                    { "FILTERENVAMOUNT", 0.18f }, { "AMPATTACK", 0.95f }, { "AMPRELEASE", 2.3f }, { "FXMIX", 0.18f },
                    { "DELAYSEND", 0.15f }, { "DELAYTIME", 0.58f }, { "DELAYFEEDBACK", 0.36f }, { "REVERBMIX", 0.22f },
                });
                break;
            case 23:
                applyStringSettings ({
                    { "POLYPHONY", 8.0f }, { "UNISON", 2.0f }, { "DETUNE", 0.018f }, { "OSCGATE", 2.4f }, { "CUTOFF", 1700.0f },
                    { "RESONANCE", 0.19f }, { "FILTERENVAMOUNT", 0.3f }, { "AMPATTACK", 0.025f }, { "AMPDECAY", 0.22f },
                    { "AMPSUSTAIN", 0.72f }, { "AMPRELEASE", 0.26f }, { "FILTATTACK", 0.001f }, { "FILTDECAY", 0.24f },
                    { "FILTSUSTAIN", 0.24f }, { "FILTRELEASE", 0.12f }, { "FXTYPE", 1.0f }, { "FXMIX", 0.05f },
                    { "FXINTENSITY", 0.12f }, { "REVERBMIX", 0.06f },
                });
                break;
            case 24:
                applyStringSettings ({
                    { "POLYPHONY", 32.0f }, { "UNISON", 6.0f }, { "DETUNE", 0.058f }, { "CUTOFF", 2900.0f },
                    { "FILTERENVAMOUNT", 0.16f }, { "AMPATTACK", 0.62f }, { "AMPRELEASE", 2.6f }, { "FXTYPE", 4.0f },
                    { "FXMIX", 0.16f }, { "FXINTENSITY", 0.32f }, { "DELAYSEND", 0.16f }, { "DELAYTIME", 0.48f },
                    { "DELAYFEEDBACK", 0.34f }, { "REVERBMIX", 0.32f },
                });
                break;
            case 25:
                applyStringSettings ({
                    { "UNISON", 4.0f }, { "DETUNE", 0.03f }, { "CUTOFF", 4800.0f }, { "RESONANCE", 0.14f },
                    { "FILTERENVAMOUNT", 0.2f }, { "AMPATTACK", 0.12f }, { "AMPDECAY", 0.45f }, { "AMPSUSTAIN", 0.82f },
                    { "AMPRELEASE", 0.9f }, { "FXTYPE", 2.0f }, { "FXMIX", 0.14f }, { "FXINTENSITY", 0.35f },
                    { "DELAYSEND", 0.1f }, { "REVERBMIX", 0.14f },
                });
                break;
            case 26:
                applyStringSettings ({
                    { "POLYPHONY", 1.0f }, { "OSCTYPE", 2.0f }, { "UNISON", 1.0f }, { "DETUNE", 0.0f }, { "OSCGATE", 4.0f },
                    { "CUTOFF", 950.0f }, { "RESONANCE", 0.24f }, { "FILTERENVAMOUNT", 0.18f }, { "AMPATTACK", 0.07f },
                    { "AMPDECAY", 0.32f }, { "AMPSUSTAIN", 0.82f }, { "AMPRELEASE", 0.6f }, { "FILTATTACK", 0.03f },
                    { "FILTDECAY", 0.5f }, { "FILTSUSTAIN", 0.4f }, { "FILTRELEASE", 0.6f }, { "FXTYPE", 0.0f },
                    { "FXMIX", 0.0f }, { "DELAYSEND", 0.0f }, { "REVERBMIX", 0.1f },
                });
                break;
            case 27:
                applyStringSettings ({
                    { "POLYPHONY", 20.0f }, { "UNISON", 4.0f }, { "DETUNE", 0.024f }, { "CUTOFF", 2300.0f },
                    { "FILTERENVAMOUNT", 0.26f }, { "AMPATTACK", 0.4f }, { "AMPDECAY", 0.9f }, { "AMPSUSTAIN", 0.76f },
                    { "AMPRELEASE", 1.7f }, { "FILTATTACK", 0.18f }, { "FILTDECAY", 1.4f }, { "FILTSUSTAIN", 0.22f },
                    { "FILTRELEASE", 1.6f }, { "FXMIX", 0.12f }, { "DELAYSEND", 0.14f }, { "REVERBMIX", 0.28f },
                });
                break;
            case 28:
                applyStringSettings ({
                    { "POLYPHONY", 48.0f }, { "UNISON", 6.0f }, { "DETUNE", 0.07f }, { "CUTOFF", 2600.0f },
                    { "FILTERENVAMOUNT", 0.12f }, { "AMPATTACK", 1.6f }, { "AMPRELEASE", 3.6f }, { "FXMIX", 0.24f },
                    { "FXINTENSITY", 0.2f }, { "DELAYSEND", 0.22f }, { "DELAYTIME", 0.72f }, { "DELAYFEEDBACK", 0.44f },
                    { "REVERBMIX", 0.38f },
                });
                break;
            case 29:
                applyStringSettings ({
                    { "POLYPHONY", 24.0f }, { "UNISON", 5.0f }, { "DETUNE", 0.055f }, { "CUTOFF", 3400.0f },
                    { "FILTERENVAMOUNT", 0.2f }, { "AMPATTACK", 0.52f }, { "AMPRELEASE", 2.0f }, { "FXTYPE", 2.0f },
                    { "FXMIX", 0.12f }, { "FXINTENSITY", 0.46f }, { "DELAYSEND", 0.12f }, { "DELAYTIME", 0.42f },
                    { "DELAYFEEDBACK", 0.3f }, { "REVERBMIX", 0.2f },
                });
                break;
            default:
                break;
        }
    }
    else if constexpr (buildFlavor() == InstrumentFlavor::leadSynth)
    {
        switch (presetIndex)
        {
            case 1:
                setParameterActual ("OSCTYPE", 2.0f);
                setParameterActual ("CUTOFF", 2100.0f);
                setParameterActual ("RESONANCE", 0.24f);
                setParameterActual ("FILTERENVAMOUNT", 0.22f);
                break;
            case 2:
                setParameterActual ("OSCTYPE", 0.0f);
                setParameterActual ("CUTOFF", 1500.0f);
                setParameterActual ("RESONANCE", 0.18f);
                setParameterActual ("FILTERENVAMOUNT", 0.16f);
                setParameterActual ("AMPDECAY", 0.18f);
                setParameterActual ("AMPSUSTAIN", 0.78f);
                break;
            case 3:
                setParameterActual ("OSCTYPE", 1.0f);
                setParameterActual ("CUTOFF", 1700.0f);
                setParameterActual ("RESONANCE", 0.2f);
                setParameterActual ("FILTERENVAMOUNT", 0.34f);
                setParameterActual ("AMPATTACK", 0.01f);
                setParameterActual ("AMPDECAY", 0.22f);
                setParameterActual ("AMPSUSTAIN", 0.56f);
                break;
            default:
                setParameterActual ("OSCTYPE", 1.0f);
                setParameterActual ("CUTOFF", 2200.0f);
                setParameterActual ("RESONANCE", 0.22f);
                setParameterActual ("FILTERENVAMOUNT", 0.28f);
                setParameterActual ("AMPATTACK", 0.002f);
                setParameterActual ("AMPDECAY", 0.12f);
                setParameterActual ("AMPSUSTAIN", 0.7f);
                break;
        }
    }
    else if constexpr (buildFlavor() == InstrumentFlavor::padSynth)
    {
        setParameterActual ("PADGAIN", presetIndex == 0 || presetIndex == 3 ? 3.0f : -2.5f);
        switch (presetIndex)
        {
            case 1:
                setParameterActual ("OSCTYPE", 2.0f);
                setParameterActual ("DETUNE", 0.03f);
                setParameterActual ("CUTOFF", 3200.0f);
                setParameterActual ("AMPATTACK", 0.62f);
                setParameterActual ("AMPRELEASE", 1.9f);
                break;
            case 2:
                setParameterActual ("OSCTYPE", 2.0f);
                setParameterActual ("DETUNE", 0.02f);
                setParameterActual ("CUTOFF", 2500.0f);
                setParameterActual ("AMPATTACK", 0.72f);
                setParameterActual ("AMPRELEASE", 2.1f);
                break;
            case 3:
                setParameterActual ("OSCTYPE", 1.0f);
                setParameterActual ("DETUNE", 0.04f);
                setParameterActual ("CUTOFF", 5200.0f);
                setParameterActual ("FILTERENVAMOUNT", 0.14f);
                setParameterActual ("AMPATTACK", 0.68f);
                setParameterActual ("AMPRELEASE", 2.6f);
                break;
            default:
                setParameterActual ("OSCTYPE", 1.0f);
                setParameterActual ("DETUNE", 0.04f);
                setParameterActual ("CUTOFF", 4200.0f);
                setParameterActual ("FILTERENVAMOUNT", 0.08f);
                setParameterActual ("AMPATTACK", 0.29f);
                setParameterActual ("AMPRELEASE", 1.5f);
                break;
        }
    }
    else if constexpr (buildFlavor() == InstrumentFlavor::pluckSynth)
    {
        switch (presetIndex)
        {
            case 1:
                setParameterActual ("OSCTYPE", 0.0f);
                setParameterActual ("FMAMOUNT", 48.0f);
                setParameterActual ("CUTOFF", 2800.0f);
                setParameterActual ("AMPDECAY", 0.2f);
                break;
            case 2:
                setParameterActual ("OSCTYPE", 2.0f);
                setParameterActual ("CUTOFF", 1250.0f);
                setParameterActual ("AMPDECAY", 0.11f);
                setParameterActual ("FILTERENVAMOUNT", 0.36f);
                break;
            case 3:
                setParameterActual ("OSCTYPE", 0.0f);
                setParameterActual ("FMAMOUNT", 22.0f);
                setParameterActual ("CUTOFF", 4200.0f);
                setParameterActual ("AMPDECAY", 0.26f);
                break;
            default:
                setParameterActual ("OSCTYPE", 2.0f);
                setParameterActual ("FMAMOUNT", 0.0f);
                setParameterActual ("CUTOFF", 1800.0f);
                setParameterActual ("FILTERENVAMOUNT", 0.44f);
                setParameterActual ("AMPDECAY", 0.16f);
                break;
        }
    }
    else if constexpr (buildFlavor() == InstrumentFlavor::sampler)
    {
        setParameterActual ("SESSIONVOICE", 0.0f);
        setParameterActual ("SAMPLEBANK", static_cast<float> (juce::jlimit (0, juce::jmax (0, sampleBankChoices().size() - 1), presetIndex)));
        switch (presetIndex)
        {
            case 1:
                setParameterActual ("CUTOFF", 5400.0f);
                setParameterActual ("AMPRELEASE", 0.9f);
                break;
            case 2:
                setParameterActual ("CUTOFF", 3200.0f);
                setParameterActual ("AMPRELEASE", 0.22f);
                break;
            case 3:
                setParameterActual ("CUTOFF", 4800.0f);
                setParameterActual ("AMPRELEASE", 0.18f);
                break;
            case 4:
                setParameterActual ("CUTOFF", 1400.0f);
                setParameterActual ("AMPRELEASE", 0.2f);
                break;
            case 5:
                setParameterActual ("CUTOFF", 6200.0f);
                setParameterActual ("AMPRELEASE", 1.2f);
                break;
            default:
                setParameterActual ("CUTOFF", 4200.0f);
                setParameterActual ("AMPRELEASE", 0.36f);
                break;
        }
    }
    else if constexpr (buildFlavor() == InstrumentFlavor::piano)
    {
        setParameterActual ("SAMPLEBANK", static_cast<float> (juce::jlimit (0, juce::jmax (0, sampleBankChoices().size() - 1), presetIndex)));
        setParameterActual ("AMPDECAY", 0.04f);
        setParameterActual ("AMPSUSTAIN", 1.0f);
        switch (presetIndex)
        {
            case 1:
                setParameterActual ("CUTOFF", 6400.0f);
                setParameterActual ("AMPATTACK", 0.001f);
                setParameterActual ("AMPRELEASE", 0.08f);
                setParameterActual ("FILTERENVAMOUNT", 0.0f);
                setParameterActual ("REVERBMIX", 0.03f);
                setParameterActual ("DELAYSEND", 0.0f);
                setParameterActual ("FXMIX", 0.0f);
                break;
            case 2:
                setParameterActual ("CUTOFF", 12200.0f);
                setParameterActual ("AMPATTACK", 0.001f);
                setParameterActual ("AMPRELEASE", 0.1f);
                setParameterActual ("FILTERENVAMOUNT", 0.03f);
                setParameterActual ("REVERBMIX", 0.04f);
                setParameterActual ("DELAYSEND", 0.0f);
                setParameterActual ("FXMIX", 0.02f);
                break;
            case 3:
                setParameterActual ("CUTOFF", 9800.0f);
                setParameterActual ("AMPATTACK", 0.001f);
                setParameterActual ("AMPRELEASE", 0.18f);
                setParameterActual ("FILTERENVAMOUNT", 0.02f);
                setParameterActual ("REVERBMIX", 0.22f);
                setParameterActual ("DELAYSEND", 0.03f);
                setParameterActual ("FXMIX", 0.03f);
                break;
            default:
                setParameterActual ("CUTOFF", 14800.0f);
                setParameterActual ("AMPATTACK", 0.001f);
                setParameterActual ("AMPRELEASE", 0.12f);
                setParameterActual ("FILTERENVAMOUNT", 0.02f);
                setParameterActual ("REVERBMIX", 0.06f);
                setParameterActual ("DELAYSEND", 0.0f);
                setParameterActual ("FXMIX", 0.02f);
                break;
        }
    }
    else if constexpr (buildFlavor() == InstrumentFlavor::stringEnsemble)
    {
        setParameterActual ("SAMPLEBANK", static_cast<float> (juce::jlimit (0, juce::jmax (0, sampleBankChoices().size() - 1), presetIndex)));
        switch (presetIndex)
        {
            case 1:
                setParameterActual ("UNISON", 2.0f);
                setParameterActual ("CUTOFF", 3600.0f);
                setParameterActual ("AMPATTACK", 0.09f);
                setParameterActual ("AMPDECAY", 0.6f);
                setParameterActual ("AMPSUSTAIN", 0.92f);
                setParameterActual ("AMPRELEASE", 1.1f);
                setParameterActual ("LFO1PITCH", 0.16f);
                setParameterActual ("FXMIX", 0.16f);
                setParameterActual ("REVERBMIX", 0.22f);
                break;
            case 2:
                setParameterActual ("UNISON", 1.0f);
                setParameterActual ("CUTOFF", 6200.0f);
                setParameterActual ("AMPATTACK", 0.001f);
                setParameterActual ("AMPDECAY", 0.18f);
                setParameterActual ("AMPSUSTAIN", 0.18f);
                setParameterActual ("AMPRELEASE", 0.18f);
                setParameterActual ("FILTERENVAMOUNT", 0.22f);
                setParameterActual ("FXMIX", 0.04f);
                setParameterActual ("REVERBMIX", 0.08f);
                break;
            case 3:
                setParameterActual ("UNISON", 2.0f);
                setParameterActual ("CUTOFF", 3000.0f);
                setParameterActual ("AMPATTACK", 0.22f);
                setParameterActual ("AMPDECAY", 0.62f);
                setParameterActual ("AMPSUSTAIN", 0.94f);
                setParameterActual ("AMPRELEASE", 1.4f);
                setParameterActual ("LFO1PITCH", 0.12f);
                setParameterActual ("FXMIX", 0.18f);
                setParameterActual ("DELAYSEND", 0.08f);
                setParameterActual ("REVERBMIX", 0.28f);
                break;
            default:
                setParameterActual ("UNISON", 1.0f);
                setParameterActual ("CUTOFF", 4200.0f);
                setParameterActual ("AMPATTACK", 0.06f);
                setParameterActual ("AMPDECAY", 0.48f);
                setParameterActual ("AMPSUSTAIN", 0.9f);
                setParameterActual ("AMPRELEASE", 0.55f);
                setParameterActual ("LFO1PITCH", 0.18f);
                setParameterActual ("FXMIX", 0.08f);
                setParameterActual ("REVERBMIX", 0.14f);
                break;
        }
    }
    else if constexpr (buildFlavor() == InstrumentFlavor::violin)
    {
        setParameterActual ("SAMPLEBANK", static_cast<float> (juce::jlimit (0, juce::jmax (0, sampleBankChoices().size() - 1), presetIndex)));
        switch (presetIndex)
        {
            case 1:
                setParameterActual ("CUTOFF", 3900.0f);
                setParameterActual ("AMPATTACK", 0.07f);
                setParameterActual ("AMPRELEASE", 1.1f);
                setParameterActual ("LFO1PITCH", 0.35f);
                setParameterActual ("FXMIX", 0.16f);
                setParameterActual ("REVERBMIX", 0.2f);
                break;
            case 2:
                setParameterActual ("UNISON", 2.0f);
                setParameterActual ("CUTOFF", 3000.0f);
                setParameterActual ("AMPATTACK", 0.12f);
                setParameterActual ("AMPRELEASE", 1.2f);
                setParameterActual ("LFO1PITCH", 0.18f);
                setParameterActual ("FXMIX", 0.18f);
                setParameterActual ("REVERBMIX", 0.24f);
                break;
            case 3:
                setParameterActual ("CUTOFF", 2600.0f);
                setParameterActual ("AMPATTACK", 0.015f);
                setParameterActual ("AMPDECAY", 0.28f);
                setParameterActual ("AMPSUSTAIN", 0.7f);
                setParameterActual ("AMPRELEASE", 0.38f);
                setParameterActual ("FILTERENVAMOUNT", 0.22f);
                setParameterActual ("LFO1PITCH", 0.12f);
                break;
            default:
                setParameterActual ("CUTOFF", 3400.0f);
                setParameterActual ("AMPATTACK", 0.05f);
                setParameterActual ("AMPRELEASE", 0.96f);
                setParameterActual ("LFO1PITCH", 0.24f);
                setParameterActual ("FXMIX", 0.12f);
                setParameterActual ("REVERBMIX", 0.18f);
                break;
        }
    }
    else if constexpr (buildFlavor() == InstrumentFlavor::flute)
    {
        setParameterActual ("SAMPLEBANK", static_cast<float> (juce::jlimit (0, juce::jmax (0, sampleBankChoices().size() - 1), presetIndex)));
        switch (presetIndex)
        {
            case 1:
                setParameterActual ("CUTOFF", 3600.0f);
                setParameterActual ("AMPATTACK", 0.05f);
                setParameterActual ("AMPSUSTAIN", 0.86f);
                setParameterActual ("LFO1PITCH", 0.28f);
                setParameterActual ("REVERBMIX", 0.22f);
                break;
            case 2:
                setParameterActual ("CUTOFF", 6200.0f);
                setParameterActual ("AMPATTACK", 0.02f);
                setParameterActual ("FILTERENVAMOUNT", 0.12f);
                setParameterActual ("LFO1PITCH", 0.18f);
                setParameterActual ("REVERBMIX", 0.14f);
                break;
            case 3:
                setParameterActual ("CUTOFF", 2800.0f);
                setParameterActual ("AMPATTACK", 0.04f);
                setParameterActual ("AMPSUSTAIN", 0.92f);
                setParameterActual ("AMPRELEASE", 0.46f);
                setParameterActual ("LFO1PITCH", 0.14f);
                setParameterActual ("REVERBMIX", 0.2f);
                break;
            default:
                setParameterActual ("CUTOFF", 5200.0f);
                setParameterActual ("AMPATTACK", 0.03f);
                setParameterActual ("AMPSUSTAIN", 0.9f);
                setParameterActual ("AMPRELEASE", 0.34f);
                setParameterActual ("LFO1PITCH", 0.22f);
                setParameterActual ("REVERBMIX", 0.18f);
                break;
        }
    }
    else if constexpr (buildFlavor() == InstrumentFlavor::saxophone)
    {
        setParameterActual ("SAMPLEBANK", static_cast<float> (juce::jlimit (0, juce::jmax (0, sampleBankChoices().size() - 1), presetIndex)));
        setParameterActual ("FILTERTYPE", 1.0f);
        switch (presetIndex)
        {
            case 1:
                setParameterActual ("CUTOFF", 2800.0f);
                setParameterActual ("RESONANCE", 0.18f);
                setParameterActual ("AMPATTACK", 0.028f);
                setParameterActual ("FILTERENVAMOUNT", 0.18f);
                setParameterActual ("LFO1PITCH", 0.2f);
                setParameterActual ("FXMIX", 0.08f);
                break;
            case 2:
                setParameterActual ("CUTOFF", 2200.0f);
                setParameterActual ("RESONANCE", 0.14f);
                setParameterActual ("AMPATTACK", 0.032f);
                setParameterActual ("AMPSUSTAIN", 0.9f);
                setParameterActual ("AMPRELEASE", 0.36f);
                setParameterActual ("LFO1PITCH", 0.14f);
                setParameterActual ("FXMIX", 0.06f);
                break;
            case 3:
                setParameterActual ("CUTOFF", 4200.0f);
                setParameterActual ("RESONANCE", 0.28f);
                setParameterActual ("AMPATTACK", 0.012f);
                setParameterActual ("FILTERENVAMOUNT", 0.3f);
                setParameterActual ("LFO1PITCH", 0.24f);
                setParameterActual ("FXMIX", 0.14f);
                setParameterActual ("FXINTENSITY", 0.24f);
                break;
            default:
                setParameterActual ("CUTOFF", 3400.0f);
                setParameterActual ("RESONANCE", 0.22f);
                setParameterActual ("AMPATTACK", 0.018f);
                setParameterActual ("AMPSUSTAIN", 0.82f);
                setParameterActual ("AMPRELEASE", 0.3f);
                setParameterActual ("LFO1PITCH", 0.18f);
                break;
        }
    }
    else if constexpr (buildFlavor() == InstrumentFlavor::bassGuitar)
    {
        setParameterActual ("SAMPLEBANK", static_cast<float> (juce::jlimit (0, juce::jmax (0, sampleBankChoices().size() - 1), presetIndex)));
        switch (presetIndex)
        {
            case 1:
                setParameterActual ("CUTOFF", 2100.0f);
                setParameterActual ("FILTERENVAMOUNT", 0.3f);
                setParameterActual ("AMPDECAY", 0.22f);
                setParameterActual ("AMPSUSTAIN", 0.64f);
                setParameterActual ("FXMIX", 0.05f);
                break;
            case 2:
                setParameterActual ("CUTOFF", 1100.0f);
                setParameterActual ("AMPDECAY", 0.18f);
                setParameterActual ("AMPSUSTAIN", 0.46f);
                setParameterActual ("AMPRELEASE", 0.12f);
                setParameterActual ("FILTERENVAMOUNT", 0.16f);
                break;
            case 3:
                setParameterActual ("CUTOFF", 1300.0f);
                setParameterActual ("RESONANCE", 0.14f);
                setParameterActual ("AMPDECAY", 0.34f);
                setParameterActual ("AMPSUSTAIN", 0.82f);
                setParameterActual ("AMPRELEASE", 0.24f);
                setParameterActual ("FXTYPE", 0.0f);
                setParameterActual ("REVERBMIX", 0.02f);
                break;
            default:
                setParameterActual ("CUTOFF", 1500.0f);
                setParameterActual ("RESONANCE", 0.18f);
                setParameterActual ("AMPDECAY", 0.28f);
                setParameterActual ("AMPSUSTAIN", 0.72f);
                setParameterActual ("AMPRELEASE", 0.18f);
                break;
        }
    }
   #if AIMS_MODELLED_INSTRUMENT
    else if constexpr (isModelledFlavor())
    {
        const auto bank = juce::jlimit (0, int (std::size (mutagen::acoustic::patches)) - 1, presetIndex);
        const auto& patch = mutagen::acoustic::patches[bank];
        setParameterActual ("SAMPLEBANK", float (bank));
        setParameterActual ("AMPATTACK", patch.attack);
        setParameterActual ("AMPDECAY", patch.decay);
        setParameterActual ("AMPSUSTAIN", patch.hold);
        setParameterActual ("AMPRELEASE", patch.release);
        setParameterActual ("CUTOFF", patch.cutoff);
        setParameterActual ("REVERBMIX", patch.room);
        setParameterActual ("FXMIX", patch.width);
        setParameterActual ("ACEXCITE", patch.force);
        setParameterActual ("ACSHAPE", patch.colour);
        setParameterActual ("ACMOTION", patch.motion);
    }
   #endif
    else if constexpr (buildFlavor() == InstrumentFlavor::organ)
    {
        setParameterActual ("SAMPLEBANK", static_cast<float> (juce::jlimit (0, juce::jmax (0, sampleBankChoices().size() - 1), presetIndex)));
        setParameterActual ("FILTERTYPE", 1.0f);
        switch (presetIndex)
        {
            case 1:
                setParameterActual ("CUTOFF", 6600.0f);
                setParameterActual ("RESONANCE", 0.06f);
                setParameterActual ("FXMIX", 0.1f);
                setParameterActual ("REVERBMIX", 0.08f);
                break;
            case 2:
                setParameterActual ("CUTOFF", 7200.0f);
                setParameterActual ("AMPATTACK", 0.01f);
                setParameterActual ("AMPRELEASE", 0.26f);
                setParameterActual ("REVERBMIX", 0.26f);
                setParameterActual ("FXMIX", 0.14f);
                setParameterActual ("DELAYSEND", 0.06f);
                break;
            case 3:
                setParameterActual ("CUTOFF", 5800.0f);
                setParameterActual ("FILTERENVAMOUNT", 0.04f);
                setParameterActual ("FXMIX", 0.16f);
                setParameterActual ("REVERBMIX", 0.18f);
                break;
            default:
                setParameterActual ("CUTOFF", 7600.0f);
                setParameterActual ("FXMIX", 0.12f);
                setParameterActual ("REVERBMIX", 0.14f);
                break;
        }
    }
    else if constexpr (buildFlavor() == InstrumentFlavor::acid303)
    {
        switch (presetIndex)
        {
            case 1:
                setParameterActual ("OSCTYPE", 2.0f);
                setParameterActual ("CUTOFF", 620.0f);
                setParameterActual ("RESONANCE", 0.74f);
                setParameterActual ("FILTERENVAMOUNT", 0.88f);
                setParameterActual ("FMAMOUNT", 360.0f);
                break;
            case 2:
                setParameterActual ("OSCTYPE", 1.0f);
                setParameterActual ("CUTOFF", 420.0f);
                setParameterActual ("RESONANCE", 0.58f);
                setParameterActual ("FILTERENVAMOUNT", 0.62f);
                setParameterActual ("FMAMOUNT", 180.0f);
                break;
            case 3:
                setParameterActual ("OSCTYPE", 1.0f);
                setParameterActual ("CUTOFF", 820.0f);
                setParameterActual ("RESONANCE", 0.92f);
                setParameterActual ("FILTERENVAMOUNT", 1.0f);
                setParameterActual ("FMAMOUNT", 520.0f);
                break;
            default:
                setParameterActual ("OSCTYPE", 1.0f);
                setParameterActual ("CUTOFF", 540.0f);
                setParameterActual ("RESONANCE", 0.82f);
                setParameterActual ("FILTERENVAMOUNT", 0.94f);
                setParameterActual ("FMAMOUNT", 460.0f);
                break;
        }
    }
    else if constexpr (buildFlavor() == InstrumentFlavor::advanced)
    {
        auto applyAdvancedSettings = [this] (std::initializer_list<std::pair<const char*, float>> settings)
        {
            for (const auto& setting : settings)
                setParameterActual (setting.first, setting.second);
        };

        auto resetAdvancedMatrix = [this]
        {
            for (int slotIndex = 1; slotIndex <= 6; ++slotIndex)
            {
                setParameterActual (("MATRIX" + juce::String (slotIndex) + "SOURCE").toRawUTF8(), 0.0f);
                for (int targetIndex = 1; targetIndex <= 3; ++targetIndex)
                {
                    setParameterActual (("MATRIX" + juce::String (slotIndex) + "AMOUNT" + juce::String (targetIndex)).toRawUTF8(), 0.0f);
                    setParameterActual (("MATRIX" + juce::String (slotIndex) + "DEST" + juce::String (targetIndex)).toRawUTF8(), 0.0f);
                }
            }
        };

        auto syncLegacyLfoRouting = [this]
        {
            setParameterActual ("LFO1AMOUNT", juce::jlimit (-1.0f, 1.0f, paramValue (apvts, "LFO1PITCH") / 24.0f));
            setParameterActual ("LFO1DEST", 0.0f);
            setParameterActual ("LFO1ASSIGNDEST", 0.0f);

            setParameterActual ("LFO2AMOUNT", juce::jlimit (-1.0f, 1.0f, paramValue (apvts, "LFO2FILTER")));
            setParameterActual ("LFO2DEST", 5.0f);
            setParameterActual ("LFO2ASSIGNDEST", 0.0f);

            setParameterActual ("LFO3AMOUNT", juce::jlimit (0.0f, 1.0f, paramValue (apvts, "RHYTHMGATE_DEPTH")));
            setParameterActual ("LFO3DEST", 10.0f);
            setParameterActual ("LFO3ASSIGNDEST", static_cast<float> (static_cast<int> (MatrixDestination::ampLevel)));
        };

        auto remapLegacyFxType = [this]
        {
            const auto legacyType = paramIndex (apvts, "FXTYPE");
            int mappedType = legacyType;
            if (legacyType == 2)
                mappedType = 4;
            else if (legacyType == 4)
                mappedType = 5;
            setParameterActual ("FXTYPE", static_cast<float> (mappedType));
        };

        resetAdvancedMatrix();
        applyAdvancedSettings ({
            { "MASTERLEVEL", 1.0f },
            { "MONOENABLE", 0.0f },
            { "PORTAMENTO", 0.0f },
            { "ARPENABLE", 0.0f },
            { "ARPMODE", 0.0f },
            { "ARPPATTERN", 0.0f },
            { "ARPOCTAVES", 0.0f },
            { "ARPRATE", 4.0f },
            { "ARPSWING", 0.0f },
            { "ARPGATE", 0.85f },
            { "OSCTYPE", 1.0f },
            { "OSC2TYPE", 2.0f },
            { "OSC3TYPE", 2.0f },
            { "UNISON", 2.0f },
            { "DETUNE", 0.045f },
            { "OSC1SEMITONE", 0.0f },
            { "OSC1DETUNE", 0.0f },
            { "OSC1PW", 0.5f },
            { "OSC2SEMITONE", 0.0f },
            { "OSC2DETUNE", 0.08f },
            { "OSC2PW", 0.5f },
            { "OSC2MIX", 0.42f },
            { "OSC3ENABLE", 1.0f },
            { "OSC3SEMITONE", -12.0f },
            { "OSC3DETUNE", 0.0f },
            { "OSC3PW", 0.5f },
            { "SUBOSCLEVEL", 0.18f },
            { "NOISELEVEL", 0.04f },
            { "RINGMOD", 0.08f },
            { "RINGMODENABLE", 1.0f },
            { "FMENABLE", 1.0f },
            { "SYNCENABLE", 1.0f },
            { "FMAMOUNT", 120.0f },
            { "SYNC", 0.24f },
            { "FILTER1ENABLE", 1.0f },
            { "FILTER2ENABLE", 1.0f },
            { "FILTERTYPE", 0.0f },
            { "FILTER2TYPE", 2.0f },
            { "FILTERSLOPE", 0.0f },
            { "FILTER2SLOPE", 0.0f },
            { "CUTOFF", 2200.0f },
            { "CUTOFF2", 5400.0f },
            { "RESONANCE", 0.36f },
            { "FILTERENVAMOUNT", 0.42f },
            { "FILTERBALANCE", 0.28f },
            { "AMPATTACK", 0.004f },
            { "AMPDECAY", 0.28f },
            { "AMPSUSTAIN", 0.74f },
            { "AMPRELEASE", 0.36f },
            { "FILTATTACK", 0.001f },
            { "FILTDECAY", 0.24f },
            { "FILTSUSTAIN", 0.42f },
            { "FILTRELEASE", 0.24f },
            { "LFO1ENABLE", 1.0f },
            { "LFO1RATE", 0.18f },
            { "LFO1SHAPE", 0.0f },
            { "LFO1ENVMODE", 0.0f },
            { "LFO1AMOUNT", 0.0f },
            { "LFO1DEST", 0.0f },
            { "LFO1ASSIGNDEST", 0.0f },
            { "LFO1PITCH", 0.0f },
            { "LFO2ENABLE", 1.0f },
            { "LFO2RATE", 0.22f },
            { "LFO2SHAPE", 0.0f },
            { "LFO2ENVMODE", 0.0f },
            { "LFO2AMOUNT", 0.12f },
            { "LFO2DEST", 5.0f },
            { "LFO2ASSIGNDEST", 0.0f },
            { "LFO2FILTER", 0.12f },
            { "LFO3ENABLE", 1.0f },
            { "LFO3SHAPE", 0.0f },
            { "LFO3ENVMODE", 1.0f },
            { "LFO3AMOUNT", 0.0f },
            { "LFO3DEST", 10.0f },
            { "LFO3ASSIGNDEST", static_cast<float> (static_cast<int> (MatrixDestination::ampLevel)) },
            { "RHYTHMGATE_RATE", 8.0f },
            { "RHYTHMGATE_DEPTH", 0.0f },
            { "FXTYPE", 3.0f },
            { "FXMIX", 0.18f },
            { "FXINTENSITY", 0.32f },
            { "DELAYSEND", 0.16f },
            { "DELAYTIME", 0.36f },
            { "DELAYFEEDBACK", 0.28f },
            { "REVERBMIX", 0.12f },
            { "REVERBTIME", 0.48f },
            { "REVERBDAMP", 0.4f },
            { "LOWEQGAIN", 0.0f },
            { "LOWEQFREQ", 220.0f },
            { "LOWEQQ", 0.8f },
            { "MIDEQGAIN", 0.0f },
            { "MIDEQFREQ", 1400.0f },
            { "MIDEQQ", 1.1f },
            { "HIGHEQGAIN", 0.0f },
            { "HIGHEQFREQ", 5000.0f },
            { "HIGHEQQ", 0.8f },
        });

        const auto builtInCount = builtInAdvancedVirusPresetChoices().size();
        const auto importedIndex = presetIndex - builtInCount;
        const auto& importedPresets = importedVirusPresets();

        if (juce::isPositiveAndBelow (importedIndex, static_cast<int> (importedPresets.size())))
        {
            const auto& imported = importedPresets[static_cast<size_t> (importedIndex)];
            const auto lowerName = imported.name.toLowerCase();

            const auto pitchSeed = importedAverageNorm (imported, 16, 8);
            const auto colourSeed = importedAverageNorm (imported, 32, 12);
            const auto motionSeed = importedAverageNorm (imported, 60, 16);
            const auto filterSeed = importedAverageNorm (imported, 80, 16);
            const auto filter2Seed = importedAverageNorm (imported, 96, 16);
            const auto ampSeed = importedAverageNorm (imported, 120, 16);
            const auto envSeed = importedAverageNorm (imported, 144, 16);
            const auto fxSeed = importedAverageNorm (imported, 168, 16);
            const auto lfoSeed = importedAverageNorm (imported, 192, 16);
            const auto matrixSeed = importedAverageNorm (imported, 216, 16);

            const bool isBass = importedNameContains (lowerName, { "bass", "sub", "303", "acid" });
            const bool isLead = importedNameContains (lowerName, { "lead", "lazer", "solo", "hero", "gallop", "zipp" });
            const bool isPad = importedNameContains (lowerName, { "pad", "wash", "choir", "solar", "omni", "mystery", "swell" });
            const bool isArp = importedNameContains (lowerName, { "arp", "seq", "gallop", "pulse", "step" });
            const bool isFm = importedNameContains (lowerName, { "fm", "sin", "metal", "bell" });
            const bool isNoise = importedNameContains (lowerName, { "noise", "dirty", "chip", "ufo", "rev" });
            const bool isWide = importedNameContains (lowerName, { "wide", "omni", "solar", "wave", "pad", "poly" });
            const bool isBright = importedNameContains (lowerName, { "high", "glass", "chip", "bright", "air" });
            const bool isDark = importedNameContains (lowerName, { "deep", "dark", "mystery" });
            const bool isPluck = importedNameContains (lowerName, { "pluck", "zip", "chip", "stab" });

            int osc1Type = 1;
            int osc2Type = 1;
            int osc3Type = 2;

            if (importedNameContains (lowerName, { "square", "chip" }))
                osc1Type = 2;
            else if (isFm)
                osc1Type = 0;
            else if (isPad)
                osc1Type = 5 + importedChoice (imported, 40, 8, 4);
            else if (colourSeed > 0.78f)
                osc1Type = 5 + importedChoice (imported, 44, 8, 4);

            if (importedNameContains (lowerName, { "vocal", "choir" }))
                osc2Type = 9;
            else if (importedNameContains (lowerName, { "form", "talk" }))
                osc2Type = 6;
            else if (importedNameContains (lowerName, { "metal" }))
                osc2Type = 8;
            else if (isFm)
                osc2Type = 0;
            else if (isPad)
                osc2Type = 6 + importedChoice (imported, 48, 8, 4);
            else if (importedNameContains (lowerName, { "square", "chip" }))
                osc2Type = 2;

            if (isNoise)
                osc3Type = 3;
            else if (isFm)
                osc3Type = 0;
            else if (isPad && colourSeed > 0.52f)
                osc3Type = 6 + importedChoice (imported, 56, 8, 4);
            else if (isPluck)
                osc3Type = 2;

            osc1Type = juce::jlimit (0, 9, osc1Type);
            osc2Type = juce::jlimit (0, 9, osc2Type);
            osc3Type = juce::jlimit (0, 9, osc3Type);

            const float cutoff = isBass ? importedRange (imported, 120, 120.0f, 1800.0f)
                                        : (isPad ? importedRange (imported, 120, 1400.0f, 5200.0f)
                                                 : importedRange (imported, 120, 700.0f, 7200.0f));
            const float cutoff2 = juce::jmax (cutoff + 120.0f, importedRange (imported, 127, 1800.0f, 12000.0f));
            const float resonance = importedRange (imported, 128, isBass ? 0.18f : 0.12f, isLead ? 0.72f : 0.56f);
            const float resonance2 = importedAverageRange (imported, 129, 4, 0.12f, isPad ? 0.52f : 0.42f);
            const float envAmount = importedRange (imported, 132, isPad ? 0.08f : 0.16f, isLead ? 0.8f : 0.62f);
            const float ampAttack = isPad ? importedRange (imported, 138, 0.08f, 1.8f)
                                          : importedRange (imported, 138, 0.001f, isBass ? 0.08f : 0.28f);
            const float ampDecay = importedRange (imported, 140, isPad ? 0.45f : 0.08f, isPad ? 1.9f : 0.95f);
            const float ampSustain = importedRange (imported, 142, isArp ? 0.05f : 0.32f, isPad ? 0.96f : 0.84f);
            const float ampRelease = importedRange (imported, 144, isArp ? 0.04f : 0.12f, isPad ? 2.6f : 0.9f);
            const float filtAttack = importedRange (imported, 146, 0.001f, isPad ? 0.5f : 0.1f);
            const float filtDecay = importedRange (imported, 148, 0.06f, isPad ? 1.6f : 0.7f);
            const float filtSustain = importedRange (imported, 150, 0.04f, isPad ? 0.72f : 0.44f);
            const float filtRelease = importedRange (imported, 152, 0.04f, isPad ? 1.8f : 0.8f);

            const int fxType = isFm ? 6 : (isPad ? 3 : (isNoise ? 1 : ((fxSeed > 0.78f) ? 5 : 0)));
            const float fxMix = importedRange (imported, 168, 0.04f, isPad ? 0.34f : 0.24f);
            const float fxIntensity = importedRange (imported, 170, 0.12f, isFm ? 0.72f : 0.5f);
            const float fxRate = importedRange (imported, 171, 0.08f, 7.2f);
            const float fxColour = importedRange (imported, 172, 0.18f, 0.9f);
            const float fxSpread = importedRange (imported, 173, 0.1f, 0.95f);
            const float delaySend = importedRange (imported, 174, 0.0f, isPad ? 0.26f : 0.14f);
            const float delayTime = importedRange (imported, 175, 0.18f, 0.72f);
            const float delayFeedback = importedRange (imported, 176, 0.06f, 0.48f);
            const float reverbMix = importedRange (imported, 177, 0.02f, isPad ? 0.34f : 0.18f);
            const float reverbTime = importedRange (imported, 178, 0.24f, 0.92f);
            const float reverbDamp = importedRange (imported, 179, 0.2f, 0.82f);

            const float lfoAmount = importedRange (imported, 194, isPad ? 0.04f : 0.0f, isPad ? 0.22f : 0.14f);
            const float lfoRate = importedRange (imported, 196, 0.08f, isArp ? 8.0f : 2.0f);

            applyAdvancedSettings ({
                { "MONOENABLE", isBass || isLead ? 1.0f : 0.0f },
                { "ARPENABLE", isArp ? 1.0f : 0.0f },
                { "ARPMODE", isArp ? static_cast<float> (juce::jlimit (0, 5, 1 + static_cast<int> (std::floor (motionSeed * 4.0f)))) : 0.0f },
                { "ARPPATTERN", isArp ? static_cast<float> (juce::jlimit (0, static_cast<int> (virusArpPatterns().size()) - 1, static_cast<int> (std::floor (importedPayloadNorm (imported, 209) * static_cast<float> (virusArpPatterns().size()))))) : 0.0f },
                { "ARPOCTAVES", isArp ? static_cast<float> (juce::jlimit (0, 3, static_cast<int> (std::floor (importedPayloadNorm (imported, 211) * 4.0f)))) : 0.0f },
                { "ARPRATE", isArp ? importedRange (imported, 210, 4.0f, 12.0f) : 4.0f },
                { "ARPSWING", isArp ? importedRange (imported, 212, 0.0f, 0.32f) : 0.0f },
                { "ARPGATE", isArp ? importedRange (imported, 213, 0.38f, 1.1f) : 0.85f },
                { "OSCTYPE", static_cast<float> (osc1Type) },
                { "OSC2TYPE", static_cast<float> (osc2Type) },
                { "OSC3TYPE", static_cast<float> (osc3Type) },
                { "UNISON", isWide || matrixSeed > 0.66f ? 2.0f : 1.0f },
                { "DETUNE", importedRange (imported, 114, isBass ? 0.006f : 0.012f, isWide ? 0.09f : 0.05f) },
                { "OSC1SEMITONE", (pitchSeed > 0.86f && ! isBass) ? 12.0f : 0.0f },
                { "OSC1DETUNE", importedRange (imported, 115, -0.05f, 0.05f) },
                { "OSC1PW", importedRange (imported, 116, 0.18f, 0.86f) },
                { "OSC2SEMITONE", isBass ? -12.0f : (isBright ? 12.0f : (importedPayloadNorm (imported, 117) > 0.66f ? 7.0f : 0.0f)) },
                { "OSC2DETUNE", importedRange (imported, 118, -0.12f, 0.12f) },
                { "OSC2PW", importedRange (imported, 119, 0.18f, 0.86f) },
                { "OSC2MIX", importedRange (imported, 121, 0.18f, 0.58f) },
                { "OSC3ENABLE", importedPayloadNorm (imported, 122) > 0.28f ? 1.0f : 0.0f },
                { "OSC3SEMITONE", isBass ? -12.0f : 0.0f },
                { "OSC3DETUNE", importedRange (imported, 123, -0.05f, 0.05f) },
                { "OSC3PW", importedRange (imported, 124, 0.18f, 0.84f) },
                { "SUBOSCLEVEL", importedRange (imported, 125, isBass ? 0.18f : 0.0f, isBass ? 0.62f : 0.24f) },
                { "NOISELEVEL", importedRange (imported, 126, 0.0f, isNoise ? 0.34f : 0.12f) },
                { "RINGMOD", importedRange (imported, 129, 0.0f, isFm ? 0.42f : 0.18f) },
                { "RINGMODENABLE", (isFm || isNoise || importedPayloadNorm (imported, 129) > 0.22f) ? 1.0f : 0.0f },
                { "FMAMOUNT", importedRange (imported, 130, isFm ? 90.0f : 0.0f, isFm ? 760.0f : 220.0f) },
                { "FMENABLE", (isFm || importedPayloadNorm (imported, 130) > 0.18f) ? 1.0f : 0.0f },
                { "SYNC", importedRange (imported, 131, 0.0f, isLead ? 0.66f : 0.28f) },
                { "SYNCENABLE", (isLead || importedPayloadNorm (imported, 131) > 0.18f) ? 1.0f : 0.0f },
                { "FILTER1ENABLE", 1.0f },
                { "FILTER2ENABLE", importedPayloadNorm (imported, 133) > 0.22f ? 1.0f : 0.0f },
                { "FILTERTYPE", static_cast<float> (juce::jlimit (0, 3, static_cast<int> (std::floor (filterSeed * 4.0f)))) },
                { "FILTER2TYPE", static_cast<float> (juce::jlimit (0, 3, static_cast<int> (std::floor (filter2Seed * 4.0f)))) },
                { "FILTERSLOPE", static_cast<float> (importedChoice (imported, 133, 3, 3)) },
                { "FILTER2SLOPE", static_cast<float> (importedChoice (imported, 136, 3, 3)) },
                { "CUTOFF", cutoff },
                { "CUTOFF2", cutoff2 },
                { "RESONANCE", resonance },
                { "RESONANCE2", resonance2 },
                { "FILTERENVAMOUNT", envAmount },
                { "FILTERBALANCE", importedRange (imported, 135, 0.08f, 0.52f) },
                { "PANORAMA", importedAverageRange (imported, 136, 3, -0.35f, 0.35f) },
                { "KEYFOLLOW", importedAverageRange (imported, 139, 3, isDark ? 0.06f : 0.18f, 0.82f) },
                { "AMPATTACK", ampAttack },
                { "AMPDECAY", ampDecay },
                { "AMPSUSTAIN", ampSustain },
                { "AMPRELEASE", ampRelease },
                { "FILTATTACK", filtAttack },
                { "FILTDECAY", filtDecay },
                { "FILTSUSTAIN", filtSustain },
                { "FILTRELEASE", filtRelease },
                { "ENVCURVE", juce::jlimit (-0.65f, 0.65f, (ampSeed - 0.5f) * 1.1f) },
                { "LFO1ENABLE", lfoAmount > 0.01f ? 1.0f : 0.0f },
                { "LFO1RATE", lfoRate },
                { "LFO1SHAPE", static_cast<float> (juce::jlimit (0, 4, importedChoice (imported, 198, 3, 5))) },
                { "LFO1ENVMODE", isArp ? 1.0f : 0.0f },
                { "LFO1AMOUNT", lfoAmount },
                { "LFO1DEST", static_cast<float> (juce::jlimit (0, 10, importedChoice (imported, 199, 3, 11))) },
                { "LFO1ASSIGNDEST", static_cast<float> (juce::jlimit (1, static_cast<int> (MatrixDestination::ringModAmount),
                                                                       1 + importedChoice (imported, 212, 4, static_cast<int> (MatrixDestination::ringModAmount)))) },
                { "LFO2ENABLE", importedPayloadNorm (imported, 200) > 0.18f ? 1.0f : 0.0f },
                { "LFO2RATE", importedRange (imported, 201, 0.08f, 6.2f) },
                { "LFO2SHAPE", static_cast<float> (juce::jlimit (0, 4, importedChoice (imported, 202, 3, 5))) },
                { "LFO2ENVMODE", isPad ? 0.0f : 1.0f },
                { "LFO2AMOUNT", importedRange (imported, 203, 0.0f, 0.18f + lfoSeed * 0.12f) },
                { "LFO2DEST", static_cast<float> (juce::jlimit (0, 10, importedChoice (imported, 204, 3, 11))) },
                { "LFO2ASSIGNDEST", static_cast<float> (juce::jlimit (1, static_cast<int> (MatrixDestination::ringModAmount),
                                                                       1 + importedChoice (imported, 214, 4, static_cast<int> (MatrixDestination::ringModAmount)))) },
                { "LFO3ENABLE", importedPayloadNorm (imported, 205) > 0.36f ? 1.0f : 0.0f },
                { "RHYTHMGATE_RATE", importedRange (imported, 206, 2.0f, 12.0f) },
                { "LFO3SHAPE", static_cast<float> (juce::jlimit (0, 4, importedChoice (imported, 207, 3, 5))) },
                { "LFO3ENVMODE", 1.0f },
                { "LFO3AMOUNT", importedRange (imported, 208, 0.0f, 0.26f) },
                { "RHYTHMGATE_DEPTH", importedRange (imported, 208, 0.0f, 0.32f) },
                { "LFO3DEST", static_cast<float> (juce::jlimit (0, 10, importedChoice (imported, 209, 3, 11))) },
                { "LFO3ASSIGNDEST", static_cast<float> (juce::jlimit (1, static_cast<int> (MatrixDestination::ringModAmount),
                                                                       1 + importedChoice (imported, 216, 4, static_cast<int> (MatrixDestination::ringModAmount)))) },
                { "FXTYPE", static_cast<float> (fxType) },
                { "FXMIX", fxMix },
                { "FXINTENSITY", fxIntensity },
                { "FXRATE", fxRate },
                { "FXCOLOUR", fxColour },
                { "FXSPREAD", fxSpread },
                { "DELAYSEND", delaySend },
                { "DELAYTIME", delayTime },
                { "DELAYFEEDBACK", delayFeedback },
                { "REVERBMIX", reverbMix },
                { "REVERBTIME", reverbTime },
                { "REVERBDAMP", reverbDamp },
                { "LOWEQGAIN", importedRange (imported, 180, -4.0f, 4.0f) },
                { "LOWEQFREQ", importedRange (imported, 181, 90.0f, 420.0f) },
                { "LOWEQQ", importedRange (imported, 182, 0.5f, 1.4f) },
                { "MIDEQGAIN", importedRange (imported, 183, -4.0f, 4.0f) },
                { "MIDEQFREQ", importedRange (imported, 184, 420.0f, 4200.0f) },
                { "MIDEQQ", importedRange (imported, 185, 0.6f, 1.7f) },
                { "HIGHEQGAIN", importedRange (imported, 186, -4.0f, 4.0f) },
                { "HIGHEQFREQ", importedRange (imported, 187, 1800.0f, 9000.0f) },
                { "HIGHEQQ", importedRange (imported, 189, 0.5f, 1.4f) },
                { "SATURATIONTYPE", static_cast<float> (juce::jlimit (0, 3, importedChoice (imported, 191, 2, 4))) },
                { "MASTERLEVEL", importedRange (imported, 190, 0.9f, isBass ? 1.18f : 1.06f) },
            });

            resetAdvancedMatrix();
            if (motionSeed > 0.42f)
            {
                setParameterActual ("MATRIX1SOURCE", 1.0f);
                setParameterActual ("MATRIX1DEST1", static_cast<float> (static_cast<int> (MatrixDestination::cutoff1)));
                setParameterActual ("MATRIX1AMOUNT1", importedRange (imported, 220, -0.12f, 0.22f));
                if (isWide)
                {
                    setParameterActual ("MATRIX1DEST2", static_cast<float> (static_cast<int> (MatrixDestination::panorama)));
                    setParameterActual ("MATRIX1AMOUNT2", importedRange (imported, 221, 0.02f, 0.18f));
                }
            }

            if (envSeed > 0.55f)
            {
                setParameterActual ("MATRIX2SOURCE", 5.0f);
                setParameterActual ("MATRIX2DEST1", static_cast<float> (static_cast<int> (MatrixDestination::filterBalance)));
                setParameterActual ("MATRIX2AMOUNT1", importedRange (imported, 222, -0.14f, 0.22f));
            }

            if (matrixSeed > 0.28f)
            {
                setParameterActual ("MATRIX3SOURCE", static_cast<float> (juce::jlimit (1, 5, 1 + importedChoice (imported, 223, 3, 5))));
                setParameterActual ("MATRIX3DEST1", static_cast<float> (juce::jlimit (1, static_cast<int> (MatrixDestination::ringModAmount),
                                                                                        1 + importedChoice (imported, 226, 4, static_cast<int> (MatrixDestination::ringModAmount)))));
                setParameterActual ("MATRIX3AMOUNT1", importedAverageRange (imported, 230, 4, -0.18f, 0.24f));
                setParameterActual ("MATRIX3DEST2", static_cast<float> (static_cast<int> (MatrixDestination::fxMix)));
                setParameterActual ("MATRIX3AMOUNT2", importedAverageRange (imported, 234, 4, 0.0f, 0.16f));
            }

        }
        else switch (presetIndex)
        {
            case 1:
                applyAdvancedSettings ({
                    { "OSCTYPE", 2.0f }, { "OSC2TYPE", 1.0f }, { "UNISON", 2.0f }, { "DETUNE", 0.03f },
                    { "OSC2DETUNE", 0.04f }, { "OSC2MIX", 0.36f }, { "SUBOSCLEVEL", 0.14f }, { "NOISELEVEL", 0.02f },
                    { "RINGMOD", 0.04f }, { "FMAMOUNT", 80.0f }, { "SYNC", 0.18f }, { "CUTOFF", 1800.0f },
                    { "CUTOFF2", 4200.0f }, { "RESONANCE", 0.3f }, { "FILTERENVAMOUNT", 0.34f },
                    { "FILTERBALANCE", 0.22f }, { "AMPDECAY", 0.24f }, { "AMPSUSTAIN", 0.78f },
                    { "AMPRELEASE", 0.32f }, { "FILTDECAY", 0.18f }, { "FILTSUSTAIN", 0.34f },
                    { "FILTRELEASE", 0.18f }, { "FXMIX", 0.16f }, { "FXINTENSITY", 0.28f },
                    { "DELAYSEND", 0.12f }, { "DELAYTIME", 0.32f }, { "DELAYFEEDBACK", 0.22f },
                    { "REVERBMIX", 0.08f },
                });
                break;
            case 2:
                applyAdvancedSettings ({
                    { "DETUNE", 0.064f }, { "OSC2SEMITONE", 12.0f }, { "OSC2MIX", 0.35f },
                    { "SUBOSCLEVEL", 0.08f }, { "NOISELEVEL", 0.018f }, { "RINGMOD", 0.04f },
                    { "FMAMOUNT", 160.0f }, { "SYNC", 0.36f }, { "FILTERTYPE", 0.0f },
                    { "CUTOFF", 2400.0f }, { "CUTOFF2", 3700.0f }, { "RESONANCE", 0.42f },
                    { "FILTERENVAMOUNT", 0.52f }, { "FILTERBALANCE", 0.24f }, { "FXTYPE", 2.0f },
                    { "FXMIX", 0.28f }, { "FXINTENSITY", 0.42f }, { "DELAYSEND", 0.18f },
                    { "DELAYTIME", 0.44f }, { "DELAYFEEDBACK", 0.3f },
                    { "FILTER2TYPE", 1.0f }, { "AMPATTACK", 0.115f }, { "AMPDECAY", 0.65f }, { "AMPSUSTAIN", 0.82f }, { "AMPRELEASE", 1.18f }, { "MASTERLEVEL", 1.04f },
                });
                break;
            case 3:
                applyAdvancedSettings ({
                    { "OSCTYPE", 0.0f }, { "OSC2TYPE", 4.0f }, { "UNISON", 1.0f }, { "DETUNE", 0.02f },
                    { "OSC2SEMITONE", 7.0f }, { "OSC2DETUNE", -0.06f }, { "OSC2MIX", 0.28f },
                    { "SUBOSCLEVEL", 0.22f }, { "NOISELEVEL", 0.024f }, { "RINGMOD", 0.0f },
                    { "FMAMOUNT", 44.0f }, { "SYNC", 0.1f }, { "FILTER2TYPE", 1.0f }, { "CUTOFF", 980.0f },
                    { "CUTOFF2", 2400.0f }, { "RESONANCE", 0.24f }, { "FILTERENVAMOUNT", 0.24f },
                    { "FILTERBALANCE", 0.12f }, { "FXTYPE", 1.0f }, { "FXMIX", 0.14f },
                    { "FXINTENSITY", 0.36f }, { "DELAYSEND", 0.06f }, { "DELAYTIME", 0.26f },
                    { "DELAYFEEDBACK", 0.18f }, { "REVERBMIX", 0.04f },
                    { "MASTERLEVEL", 0.79f },
                });
                break;
            case 4:
                applyAdvancedSettings ({
                    { "MONOENABLE", 1.0f }, { "OSCTYPE", 2.0f }, { "OSC2TYPE", 1.0f }, { "UNISON", 1.0f },
                    { "DETUNE", 0.01f }, { "OSC2DETUNE", 0.02f }, { "OSC2MIX", 0.22f }, { "SUBOSCLEVEL", 0.38f },
                    { "NOISELEVEL", 0.0f }, { "RINGMOD", 0.0f }, { "FMAMOUNT", 28.0f }, { "SYNC", 0.06f },
                    { "CUTOFF", 340.0f }, { "CUTOFF2", 1800.0f }, { "RESONANCE", 0.62f }, { "FILTERENVAMOUNT", 0.78f },
                    { "FILTERBALANCE", 0.16f }, { "AMPATTACK", 0.001f }, { "AMPDECAY", 0.18f },
                    { "AMPSUSTAIN", 0.46f }, { "AMPRELEASE", 0.1f }, { "FILTDECAY", 0.2f },
                    { "FILTSUSTAIN", 0.08f }, { "FILTRELEASE", 0.16f }, { "FXTYPE", 1.0f }, { "FXMIX", 0.1f },
                    { "FXINTENSITY", 0.34f }, { "DELAYSEND", 0.02f }, { "REVERBMIX", 0.0f }, { "MASTERLEVEL", 0.84f },
                });
                break;
            case 5:
                applyAdvancedSettings ({
                    { "MONOENABLE", 1.0f }, { "ARPENABLE", 1.0f }, { "ARPMODE", 2.0f }, { "ARPPATTERN", 2.0f }, { "ARPOCTAVES", 1.0f }, { "ARPRATE", 8.0f }, { "ARPSWING", 0.14f }, { "ARPGATE", 0.72f },
                    { "OSCTYPE", 1.0f }, { "OSC2TYPE", 2.0f }, { "DETUNE", 0.03f }, { "OSC2SEMITONE", 12.0f },
                    { "OSC2MIX", 0.36f }, { "SUBOSCLEVEL", 0.08f }, { "NOISELEVEL", 0.018f }, { "RINGMOD", 0.14f },
                    { "FMAMOUNT", 90.0f }, { "SYNC", 0.22f }, { "FILTERTYPE", 0.0f }, { "CUTOFF", 880.0f },
                    { "CUTOFF2", 5200.0f }, { "RESONANCE", 0.72f }, { "FILTERENVAMOUNT", 0.68f },
                    { "FILTERBALANCE", 0.21f }, { "AMPDECAY", 0.24f }, { "AMPSUSTAIN", 0.38f },
                    { "AMPRELEASE", 0.08f }, { "FILTDECAY", 0.14f }, { "FILTSUSTAIN", 0.04f },
                    { "LFO2RATE", 5.2f }, { "LFO2FILTER", 0.16f }, { "FXTYPE", 2.0f }, { "FXMIX", 0.24f },
                    { "FXINTENSITY", 0.36f }, { "DELAYSEND", 0.1f }, { "DELAYTIME", 0.29f },
                    { "DELAYFEEDBACK", 0.18f }, { "REVERBMIX", 0.04f },
                    { "FILTER2TYPE", 1.0f },
                });
                break;
            case 6:
                applyAdvancedSettings ({
                    { "ARPENABLE", 1.0f }, { "ARPMODE", 0.0f }, { "ARPPATTERN", 1.0f }, { "ARPOCTAVES", 1.0f }, { "ARPRATE", 6.0f }, { "ARPSWING", 0.08f }, { "ARPGATE", 0.82f }, { "OSCTYPE", 1.0f },
                    { "OSC2TYPE", 1.0f }, { "DETUNE", 0.02f }, { "OSC2SEMITONE", 7.0f }, { "OSC2MIX", 0.32f },
                    { "SUBOSCLEVEL", 0.12f }, { "NOISELEVEL", 0.01f }, { "FMAMOUNT", 30.0f }, { "SYNC", 0.1f },
                    { "CUTOFF", 1200.0f }, { "CUTOFF2", 3800.0f }, { "RESONANCE", 0.38f }, { "FILTERENVAMOUNT", 0.42f },
                    { "AMPDECAY", 0.3f }, { "AMPSUSTAIN", 0.5f }, { "AMPRELEASE", 0.15f }, { "FXMIX", 0.14f },
                    { "FXINTENSITY", 0.3f }, { "DELAYSEND", 0.18f }, { "DELAYTIME", 0.36f },
                    { "DELAYFEEDBACK", 0.24f }, { "REVERBMIX", 0.08f },
                });
                break;
            case 7:
                applyAdvancedSettings ({
                    { "MONOENABLE", 1.0f }, { "ARPENABLE", 1.0f }, { "ARPMODE", 3.0f }, { "ARPPATTERN", 6.0f }, { "ARPOCTAVES", 2.0f }, { "ARPRATE", 10.0f }, { "ARPSWING", 0.18f }, { "ARPGATE", 0.68f },
                    { "OSCTYPE", 1.0f }, { "OSC2TYPE", 2.0f }, { "DETUNE", 0.04f }, { "OSC2SEMITONE", 12.0f },
                    { "OSC2MIX", 0.34f }, { "NOISELEVEL", 0.04f }, { "RINGMOD", 0.1f }, { "FMAMOUNT", 180.0f },
                    { "SYNC", 0.4f }, { "FILTERTYPE", 0.0f }, { "CUTOFF", 1280.0f }, { "CUTOFF2", 7800.0f },
                    { "RESONANCE", 0.66f }, { "FILTERENVAMOUNT", 0.54f }, { "FILTERBALANCE", 0.22f },
                    { "AMPDECAY", 0.24f }, { "AMPSUSTAIN", 0.3f }, { "AMPRELEASE", 0.06f }, { "FILTDECAY", 0.12f },
                    { "FILTSUSTAIN", 0.06f }, { "LFO2RATE", 7.0f }, { "LFO2FILTER", 0.22f }, { "FXTYPE", 4.0f },
                    { "FXMIX", 0.28f }, { "FXINTENSITY", 0.52f }, { "DELAYSEND", 0.18f }, { "DELAYTIME", 0.41f },
                    { "DELAYFEEDBACK", 0.28f }, { "REVERBMIX", 0.06f },
                    { "FILTER2TYPE", 1.0f },
                });
                break;
            case 8:
                applyAdvancedSettings ({
                    { "MONOENABLE", 1.0f }, { "OSCTYPE", 0.0f }, { "OSC2TYPE", 0.0f }, { "UNISON", 1.0f },
                    { "DETUNE", 0.0f }, { "OSC2SEMITONE", 12.0f }, { "OSC2MIX", 0.18f }, { "SUBOSCLEVEL", 0.0f },
                    { "NOISELEVEL", 0.015f }, { "RINGMOD", 0.0f }, { "FMAMOUNT", 420.0f }, { "SYNC", 0.0f },
                    { "CUTOFF", 6400.0f }, { "CUTOFF2", 12000.0f }, { "RESONANCE", 0.24f }, { "FILTERENVAMOUNT", 0.82f },
                    { "FILTERBALANCE", 0.1f }, { "AMPDECAY", 0.105f }, { "AMPSUSTAIN", 0.0f }, { "AMPRELEASE", 0.07f },
                    { "FILTDECAY", 0.08f }, { "FILTSUSTAIN", 0.0f }, { "FILTRELEASE", 0.05f }, { "FXTYPE", 0.0f },
                    { "FXMIX", 0.0f }, { "FXINTENSITY", 0.0f }, { "DELAYSEND", 0.0f }, { "REVERBMIX", 0.05f },
                    { "MASTERLEVEL", 0.9f },
                });
                break;
            case 9:
                applyAdvancedSettings ({
                    { "MONOENABLE", 1.0f }, { "OSCTYPE", 0.0f }, { "OSC2TYPE", 0.0f }, { "UNISON", 1.0f },
                    { "OSC2SEMITONE", 19.0f }, { "OSC2MIX", 0.19f }, { "SUBOSCLEVEL", 0.0f }, { "NOISELEVEL", 0.0f },
                    { "RINGMOD", 0.0f }, { "FMAMOUNT", 760.0f }, { "SYNC", 0.0f }, { "FILTERTYPE", 0.0f },
                    { "FILTER2ENABLE", 0.0f }, { "CUTOFF", 3600.0f }, { "CUTOFF2", 4200.0f }, { "RESONANCE", 0.68f },
                    { "FILTERENVAMOUNT", 0.48f }, { "FILTERBALANCE", 0.0f }, { "AMPDECAY", 0.121f },
                    { "AMPSUSTAIN", 0.0f }, { "AMPRELEASE", 0.08f }, { "FILTDECAY", 0.081f }, { "FILTSUSTAIN", 0.0f },
                    { "FILTRELEASE", 0.05f }, { "FXTYPE", 0.0f }, { "FXMIX", 0.0f }, { "FXINTENSITY", 0.0f },
                    { "DELAYSEND", 0.0f }, { "REVERBMIX", 0.0f }, { "MASTERLEVEL", 0.9f },
                });
                break;
            case 10:
                applyAdvancedSettings ({
                    { "OSCTYPE", 1.0f }, { "OSC2TYPE", 1.0f }, { "UNISON", 6.0f }, { "DETUNE", 0.08f },
                    { "OSC2DETUNE", 0.032f }, { "OSC2MIX", 0.48f }, { "SUBOSCLEVEL", 0.12f }, { "NOISELEVEL", 0.02f },
                    { "RINGMOD", 0.0f }, { "FILTER2ENABLE", 0.0f }, { "CUTOFF", 1800.0f }, { "RESONANCE", 0.22f },
                    { "FILTERENVAMOUNT", 0.14f }, { "FILTERBALANCE", 0.12f }, { "AMPATTACK", 0.8f },
                    { "AMPDECAY", 1.2f }, { "AMPSUSTAIN", 0.88f }, { "AMPRELEASE", 2.8f }, { "FILTATTACK", 0.3f },
                    { "FILTDECAY", 1.8f }, { "FILTSUSTAIN", 0.54f }, { "FILTRELEASE", 1.8f }, { "LFO2RATE", 0.18f },
                    { "LFO2SHAPE", 1.0f }, { "LFO2FILTER", 0.18f }, { "FXTYPE", 3.0f }, { "FXMIX", 0.28f },
                    { "FXINTENSITY", 0.4f }, { "DELAYSEND", 0.24f }, { "DELAYTIME", 0.58f },
                    { "DELAYFEEDBACK", 0.42f }, { "REVERBMIX", 0.32f },
                });
                break;
            case 11:
                applyAdvancedSettings ({
                    { "OSCTYPE", 3.0f }, { "OSC2TYPE", 1.0f }, { "UNISON", 1.0f }, { "DETUNE", 0.02f },
                    { "OSC2SEMITONE", -12.0f }, { "OSC2MIX", 0.22f }, { "SUBOSCLEVEL", 0.0f }, { "NOISELEVEL", 0.28f },
                    { "RINGMOD", 0.06f }, { "FMAMOUNT", 40.0f }, { "SYNC", 0.0f }, { "FILTERTYPE", 3.0f },
                    { "CUTOFF", 3200.0f }, { "CUTOFF2", 6800.0f }, { "RESONANCE", 0.74f }, { "FILTERENVAMOUNT", 0.22f },
                    { "FILTERBALANCE", 0.35f }, { "AMPATTACK", 0.24f }, { "AMPDECAY", 0.7f }, { "AMPSUSTAIN", 0.38f },
                    { "AMPRELEASE", 1.1f }, { "FILTATTACK", 0.58f }, { "FILTDECAY", 1.6f }, { "FILTSUSTAIN", 0.22f },
                    { "FILTRELEASE", 1.0f }, { "LFO2RATE", 0.34f }, { "LFO2SHAPE", 2.0f }, { "LFO2FILTER", 0.28f },
                    { "FXTYPE", 2.0f }, { "FXMIX", 0.32f }, { "FXINTENSITY", 0.62f }, { "DELAYSEND", 0.1f },
                    { "DELAYTIME", 0.47f }, { "DELAYFEEDBACK", 0.36f }, { "REVERBMIX", 0.22f },
                    { "MASTERLEVEL", 1.17f },
                });
                break;
            case 12:
                applyAdvancedSettings ({
                    { "MONOENABLE", 1.0f }, { "ARPENABLE", 1.0f }, { "ARPMODE", 2.0f }, { "ARPPATTERN", 3.0f }, { "ARPOCTAVES", 1.0f }, { "ARPRATE", 12.0f }, { "ARPSWING", 0.1f }, { "ARPGATE", 0.64f },
                    { "OSCTYPE", 1.0f }, { "OSC2TYPE", 2.0f }, { "UNISON", 1.0f }, { "DETUNE", 0.015f },
                    { "OSC2SEMITONE", 12.0f }, { "OSC2MIX", 0.3f }, { "SUBOSCLEVEL", 0.0f }, { "NOISELEVEL", 0.02f },
                    { "RINGMOD", 0.04f }, { "FMAMOUNT", 220.0f }, { "SYNC", 0.55f }, { "FILTERTYPE", 0.0f },
                    { "CUTOFF", 1840.0f }, { "CUTOFF2", 7600.0f }, { "RESONANCE", 0.56f }, { "FILTERENVAMOUNT", 0.64f },
                    { "FILTERBALANCE", 0.18f }, { "AMPDECAY", 0.17f }, { "AMPSUSTAIN", 0.29f }, { "AMPRELEASE", 0.08f },
                    { "FILTDECAY", 0.12f }, { "FILTSUSTAIN", 0.06f }, { "FXTYPE", 4.0f }, { "FXMIX", 0.18f },
                    { "FXINTENSITY", 0.44f }, { "DELAYSEND", 0.08f }, { "REVERBMIX", 0.04f },
                    { "FILTER2TYPE", 1.0f },
                });
                break;
            case 13:
                applyAdvancedSettings ({
                    { "MONOENABLE", 1.0f }, { "OSCTYPE", 1.0f }, { "OSC2TYPE", 1.0f }, { "UNISON", 1.0f },
                    { "DETUNE", 0.0f }, { "OSC2DETUNE", 0.02f }, { "OSC2MIX", 0.24f }, { "SUBOSCLEVEL", 0.52f },
                    { "NOISELEVEL", 0.0f }, { "RINGMOD", 0.0f }, { "FMAMOUNT", 16.0f }, { "SYNC", 0.0f },
                    { "FILTER2ENABLE", 0.0f }, { "CUTOFF", 180.0f }, { "RESONANCE", 0.22f }, { "FILTERENVAMOUNT", 0.42f },
                    { "AMPATTACK", 0.001f }, { "AMPDECAY", 0.22f }, { "AMPSUSTAIN", 0.54f }, { "AMPRELEASE", 0.12f },
                    { "FILTDECAY", 0.2f }, { "FILTSUSTAIN", 0.08f }, { "FXTYPE", 1.0f }, { "FXMIX", 0.06f },
                    { "FXINTENSITY", 0.28f }, { "DELAYSEND", 0.0f }, { "REVERBMIX", 0.0f }, { "MASTERLEVEL", 0.8f },
                });
                break;
            case 14:
                applyAdvancedSettings ({
                    { "OSCTYPE", 1.0f }, { "OSC2TYPE", 1.0f }, { "UNISON", 7.0f }, { "DETUNE", 0.09f },
                    { "OSC2MIX", 0.5f }, { "SUBOSCLEVEL", 0.12f }, { "NOISELEVEL", 0.03f }, { "RINGMOD", 0.0f },
                    { "FILTER2ENABLE", 0.0f }, { "CUTOFF", 4200.0f }, { "RESONANCE", 0.18f }, { "FILTERENVAMOUNT", 0.18f },
                    { "AMPATTACK", 0.9f }, { "AMPDECAY", 1.2f }, { "AMPSUSTAIN", 0.92f }, { "AMPRELEASE", 3.0f },
                    { "FILTATTACK", 0.24f }, { "FILTDECAY", 1.1f }, { "FILTSUSTAIN", 0.64f }, { "FILTRELEASE", 1.8f },
                    { "LFO2RATE", 0.12f }, { "LFO2SHAPE", 1.0f }, { "LFO2FILTER", 0.14f }, { "FXTYPE", 3.0f },
                    { "FXMIX", 0.26f }, { "FXINTENSITY", 0.34f }, { "DELAYSEND", 0.18f }, { "DELAYTIME", 0.52f },
                    { "DELAYFEEDBACK", 0.38f }, { "REVERBMIX", 0.26f },
                });
                break;
            case 15:
                applyAdvancedSettings ({
                    { "MONOENABLE", 1.0f }, { "OSCTYPE", 2.0f }, { "OSC2TYPE", 1.0f }, { "UNISON", 2.0f },
                    { "DETUNE", 0.028f }, { "OSC2SEMITONE", 7.0f }, { "OSC2MIX", 0.34f }, { "SUBOSCLEVEL", 0.08f },
                    { "NOISELEVEL", 0.02f }, { "RINGMOD", 0.0f }, { "FMAMOUNT", 110.0f }, { "SYNC", 0.18f },
                    { "FILTERTYPE", 0.0f }, { "CUTOFF", 790.0f }, { "CUTOFF2", 4200.0f }, { "RESONANCE", 0.52f },
                    { "FILTERENVAMOUNT", 0.58f }, { "FILTERBALANCE", 0.26f }, { "AMPATTACK", 0.004f },
                    { "AMPDECAY", 0.18f }, { "AMPSUSTAIN", 0.43f }, { "AMPRELEASE", 0.14f }, { "FILTDECAY", 0.16f },
                    { "FILTSUSTAIN", 0.08f }, { "FXTYPE", 2.0f }, { "FXMIX", 0.16f }, { "FXINTENSITY", 0.44f },
                    { "DELAYSEND", 0.06f }, { "REVERBMIX", 0.04f },
                    { "FILTER2TYPE", 1.0f },
                });
                break;
            case 16:
                applyAdvancedSettings ({
                    { "OSCTYPE", 0.0f }, { "OSC2TYPE", 0.0f }, { "UNISON", 2.0f }, { "DETUNE", 0.016f },
                    { "OSC2SEMITONE", 7.0f }, { "OSC2MIX", 0.36f }, { "SUBOSCLEVEL", 0.0f }, { "NOISELEVEL", 0.0f },
                    { "RINGMOD", 0.04f }, { "FMAMOUNT", 260.0f }, { "SYNC", 0.0f }, { "FILTER2ENABLE", 0.0f },
                    { "CUTOFF", 3600.0f }, { "RESONANCE", 0.16f }, { "FILTERENVAMOUNT", 0.28f }, { "AMPATTACK", 0.02f },
                    { "AMPDECAY", 0.62f }, { "AMPSUSTAIN", 0.68f }, { "AMPRELEASE", 0.74f }, { "FILTATTACK", 0.01f },
                    { "FILTDECAY", 0.38f }, { "FILTSUSTAIN", 0.42f }, { "FILTRELEASE", 0.44f }, { "FXTYPE", 3.0f },
                    { "FXMIX", 0.12f }, { "FXINTENSITY", 0.22f }, { "DELAYSEND", 0.08f }, { "REVERBMIX", 0.18f },
                });
                break;
            case 17:
                applyAdvancedSettings ({
                    { "OSCTYPE", 1.0f }, { "OSC2TYPE", 0.0f }, { "UNISON", 5.0f }, { "DETUNE", 0.055f },
                    { "OSC2SEMITONE", 12.0f }, { "OSC2MIX", 0.42f }, { "SUBOSCLEVEL", 0.12f }, { "NOISELEVEL", 0.02f },
                    { "RINGMOD", 0.0f }, { "CUTOFF", 2400.0f }, { "CUTOFF2", 5200.0f }, { "RESONANCE", 0.24f },
                    { "FILTERENVAMOUNT", 0.16f }, { "FILTERBALANCE", 0.2f }, { "AMPATTACK", 0.36f },
                    { "AMPDECAY", 0.92f }, { "AMPSUSTAIN", 0.84f }, { "AMPRELEASE", 2.2f }, { "FILTATTACK", 0.12f },
                    { "FILTDECAY", 0.76f }, { "FILTSUSTAIN", 0.52f }, { "FILTRELEASE", 1.1f }, { "LFO2RATE", 0.09f },
                    { "LFO2FILTER", 0.12f }, { "FXTYPE", 3.0f }, { "FXMIX", 0.22f }, { "FXINTENSITY", 0.3f },
                    { "DELAYSEND", 0.14f }, { "DELAYTIME", 0.48f }, { "DELAYFEEDBACK", 0.32f },
                    { "REVERBMIX", 0.26f },
                });
                break;
            case 18:
                applyAdvancedSettings ({
                    { "OSCTYPE", 2.0f }, { "OSC2TYPE", 0.0f }, { "UNISON", 3.0f }, { "DETUNE", 0.03f },
                    { "OSC2SEMITONE", -12.0f }, { "OSC2MIX", 0.2f }, { "SUBOSCLEVEL", 0.14f }, { "NOISELEVEL", 0.06f },
                    { "RINGMOD", 0.0f }, { "FMAMOUNT", 60.0f }, { "SYNC", 0.04f }, { "FILTERTYPE", 3.0f },
                    { "FILTER2TYPE", 0.0f }, { "CUTOFF", 900.0f }, { "CUTOFF2", 2800.0f }, { "RESONANCE", 0.48f },
                    { "FILTERENVAMOUNT", 0.26f }, { "FILTERBALANCE", 0.32f }, { "AMPATTACK", 0.06f },
                    { "AMPDECAY", 0.52f }, { "AMPSUSTAIN", 0.58f }, { "AMPRELEASE", 0.44f }, { "FILTATTACK", 0.08f },
                    { "FILTDECAY", 0.46f }, { "FILTSUSTAIN", 0.18f }, { "FILTRELEASE", 0.38f }, { "LFO2RATE", 0.3f },
                    { "LFO2FILTER", 0.1f }, { "FXTYPE", 2.0f }, { "FXMIX", 0.18f }, { "FXINTENSITY", 0.38f },
                    { "DELAYSEND", 0.08f }, { "REVERBMIX", 0.14f },
                    { "MASTERLEVEL", 0.85f },
                });
                break;
            case 19:
                applyAdvancedSettings ({
                    { "OSCTYPE", 1.0f }, { "OSC2TYPE", 1.0f }, { "UNISON", 6.0f }, { "DETUNE", 0.075f },
                    { "OSC2MIX", 0.44f }, { "SUBOSCLEVEL", 0.1f }, { "NOISELEVEL", 0.04f }, { "RINGMOD", 0.0f },
                    { "FILTER2TYPE", 3.0f }, { "CUTOFF", 1400.0f }, { "CUTOFF2", 5200.0f }, { "RESONANCE", 0.28f },
                    { "FILTERENVAMOUNT", 0.72f }, { "FILTERBALANCE", 0.38f }, { "AMPATTACK", 0.22f },
                    { "AMPDECAY", 1.0f }, { "AMPSUSTAIN", 0.78f }, { "AMPRELEASE", 2.0f }, { "FILTATTACK", 0.08f },
                    { "FILTDECAY", 2.2f }, { "FILTSUSTAIN", 0.12f }, { "FILTRELEASE", 1.4f }, { "LFO2RATE", 0.18f },
                    { "LFO2SHAPE", 1.0f }, { "LFO2FILTER", 0.22f }, { "FXTYPE", 4.0f }, { "FXMIX", 0.16f },
                    { "FXINTENSITY", 0.3f }, { "DELAYSEND", 0.12f }, { "DELAYTIME", 0.46f },
                    { "DELAYFEEDBACK", 0.34f }, { "REVERBMIX", 0.22f },
                });
                break;
            default:
                break;
        }

        remapLegacyFxType();
        syncLegacyLfoRouting();
        // The Firestarter voices derive the oscillator switches from their levels.
        if (juce::isPositiveAndBelow (studioProgram, studioVirus::count) && ! studioVirus::isAstral (studioProgram))
            studioVirus::apply (*this, studioProgram);
    }
    else if constexpr (buildFlavor() == InstrumentFlavor::drumMachine)
    {
        setParameterActual ("DRUMMASTERLEVEL", 1.0f);
        setParameterActual ("DRUM_KICK_ATTACK", 0.72f);
        setParameterActual ("DRUM_SNARE_TONE", 0.56f);
        setParameterActual ("DRUM_SNARE_SNAPPY", 0.62f);

        for (size_t index = 0; index < drumVoiceTuneParamIds.size(); ++index)
            setParameterActual (drumVoiceTuneParamIds[index], drumMachineVoiceTuneDefaults[index]);

        for (size_t index = 0; index < drumVoiceDecayParamIds.size(); ++index)
            setParameterActual (drumVoiceDecayParamIds[index], drumMachineVoiceDecayDefaults[index]);

        for (size_t index = 0; index < drumVoiceLevelParamIds.size(); ++index)
            setParameterActual (drumVoiceLevelParamIds[index], drumMachineVoiceLevelDefaults[index]);

        switch (presetIndex)
        {
            case 1:
                setParameterActual ("DETUNE", 0.0f);
                setParameterActual ("SYNC", 0.34f);
                setParameterActual ("FMAMOUNT", 120.0f);
                setParameterActual ("OSCGATE", 0.34f);
                setParameterActual ("CUTOFF", 10000.0f);
                setParameterActual ("FILTERENVAMOUNT", 0.08f);
                setParameterActual ("DRUM_KICK_ATTACK", 0.78f);
                setParameterActual ("DRUM_SNARE_SNAPPY", 0.58f);
                setParameterActual ("DRUMDECAY_CLOSED_HAT", 0.26f);
                setParameterActual ("DRUMDECAY_OPEN_HAT", 0.52f);
                break;
            case 2:
                setParameterActual ("DETUNE", 0.0f);
                setParameterActual ("SYNC", 0.22f);
                setParameterActual ("FMAMOUNT", 90.0f);
                setParameterActual ("OSCGATE", 0.52f);
                setParameterActual ("CUTOFF", 7600.0f);
                setParameterActual ("FILTERENVAMOUNT", 0.18f);
                setParameterActual ("DRUM_SNARE_TONE", 0.42f);
                setParameterActual ("DRUM_SNARE_SNAPPY", 0.78f);
                setParameterActual ("DRUMDECAY_KICK", 0.6f);
                setParameterActual ("DRUMDECAY_OPEN_HAT", 0.68f);
                break;
            default:
                setParameterActual ("DETUNE", 0.0f);
                setParameterActual ("SYNC", 0.28f);
                setParameterActual ("FMAMOUNT", 150.0f);
                setParameterActual ("OSCGATE", 0.42f);
                setParameterActual ("CUTOFF", 14000.0f);
                setParameterActual ("FILTERENVAMOUNT", 0.12f);
                break;
        }
    }
    else if constexpr (buildFlavor() == InstrumentFlavor::drum808)
    {
        setParameterActual ("DRUMMASTERLEVEL", 1.0f);
        setParameterActual ("DRUM_KICK_ATTACK", 0.34f);
        setParameterActual ("DRUM_SNARE_TONE", 0.48f);
        setParameterActual ("DRUM_SNARE_SNAPPY", 0.54f);

        for (size_t index = 0; index < drumVoiceTuneParamIds.size(); ++index)
            setParameterActual (drumVoiceTuneParamIds[index], drum808VoiceTuneDefaults[index]);

        for (size_t index = 0; index < drumVoiceDecayParamIds.size(); ++index)
            setParameterActual (drumVoiceDecayParamIds[index], drum808VoiceDecayDefaults[index]);

        for (size_t index = 0; index < drumVoiceLevelParamIds.size(); ++index)
            setParameterActual (drumVoiceLevelParamIds[index], drum808VoiceLevelDefaults[index]);

        switch (presetIndex)
        {
            case 1:
                setParameterActual ("DETUNE", -1.5f);
                setParameterActual ("SYNC", 0.06f);
                setParameterActual ("FMAMOUNT", 70.0f);
                setParameterActual ("OSCGATE", 1.35f);
                setParameterActual ("CUTOFF", 8400.0f);
                setParameterActual ("FILTERENVAMOUNT", 0.04f);
                setParameterActual ("DRUMDECAY_KICK", 0.82f);
                setParameterActual ("DRUMDECAY_OPEN_HAT", 0.86f);
                setParameterActual ("DRUM_KICK_ATTACK", 0.26f);
                break;
            case 2:
                setParameterActual ("DETUNE", 0.8f);
                setParameterActual ("SYNC", 0.12f);
                setParameterActual ("FMAMOUNT", 120.0f);
                setParameterActual ("OSCGATE", 0.75f);
                setParameterActual ("CUTOFF", 11200.0f);
                setParameterActual ("FILTERENVAMOUNT", 0.08f);
                setParameterActual ("DRUM_SNARE_TONE", 0.58f);
                setParameterActual ("DRUM_SNARE_SNAPPY", 0.66f);
                setParameterActual ("DRUMTUNE_CRASH", 1.5f);
                break;
            default:
                setParameterActual ("DETUNE", 0.0f);
                setParameterActual ("SYNC", 0.08f);
                setParameterActual ("FMAMOUNT", 90.0f);
                setParameterActual ("OSCGATE", 0.95f);
                setParameterActual ("CUTOFF", 9200.0f);
                setParameterActual ("FILTERENVAMOUNT", 0.05f);
                break;
        }
    }
    else if constexpr (buildFlavor() == InstrumentFlavor::vec1DrumPad)
    {
        setParameterActual ("DRUMMASTERLEVEL", 1.0f);
        setParameterActual ("DETUNE", 0.0f);
        setParameterActual ("SYNC", 0.0f);
        setParameterActual ("FMAMOUNT", 0.0f);
        setParameterActual ("OSCGATE", 1.0f);
        setParameterActual ("FILTERTYPE", 0.0f);
        setParameterActual ("CUTOFF", 20000.0f);
        setParameterActual ("RESONANCE", 0.1f);
        setParameterActual ("FILTERENVAMOUNT", 0.0f);

        for (int padIndex = 0; padIndex < vecPadCount; ++padIndex)
        {
            setParameterActual (padTuningId (padIndex).toRawUTF8(), 0.0f);
            setParameterActual (padAttackId (padIndex).toRawUTF8(), 0.0f);
            setParameterActual (padPanId (padIndex).toRawUTF8(), 0.0f);
            setParameterActual (linnVariantId (padIndex).toRawUTF8(), 0.0f);
            setParameterActual (externalPadLevelParameterIdForIndex (padIndex).toRawUTF8(), 1.0f);
            setParameterActual (externalPadSustainParameterIdForIndex (padIndex).toRawUTF8(), 120.0f);
            setParameterActual (externalPadReleaseParameterIdForIndex (padIndex).toRawUTF8(), 0.2f);
            setParameterActual (externalPadSampleParameterIdForIndex (padIndex).toRawUTF8(), 0.0f);
        }
        setParameterActual ("VECKIT", 0.0f);
        setParameterActual ("VECCONSOLE", 0.0f);
        setParameterActual ("VECROOM", 0.0f);
        setParameterActual ("VECCONCERT", 0.0f);
    }
    else
    {
        switch (presetIndex)
        {
            case 1:
                setParameterActual ("OSCTYPE", 2.0f);
                setParameterActual ("DETUNE", 0.0f);
                setParameterActual ("FMAMOUNT", 0.0f);
                setParameterActual ("SYNC", 0.0f);
                setParameterActual ("CUTOFF", 1800.0f);
                setParameterActual ("RESONANCE", 0.16f);
                setParameterActual ("FILTERENVAMOUNT", 0.22f);
                break;
            case 2:
                setParameterActual ("OSCTYPE", 1.0f);
                setParameterActual ("DETUNE", 0.05f);
                setParameterActual ("UNISON", 2.0f);
                setParameterActual ("CUTOFF", 3600.0f);
                setParameterActual ("AMPATTACK", 0.45f);
                setParameterActual ("AMPRELEASE", 1.2f);
                break;
            case 3:
                setParameterActual ("OSCTYPE", 1.0f);
                setParameterActual ("DETUNE", 0.0f);
                setParameterActual ("UNISON", 1.0f);
                setParameterActual ("CUTOFF", 2200.0f);
                setParameterActual ("AMPATTACK", 0.002f);
                setParameterActual ("AMPDECAY", 0.12f);
                setParameterActual ("AMPSUSTAIN", 0.7f);
                break;
            default:
                setParameterActual ("OSCTYPE", 1.0f);
                setParameterActual ("DETUNE", 0.0f);
                setParameterActual ("FMAMOUNT", 0.0f);
                setParameterActual ("SYNC", 0.0f);
                setParameterActual ("UNISON", 1.0f);
                setParameterActual ("CUTOFF", 2600.0f);
                setParameterActual ("RESONANCE", 0.18f);
                setParameterActual ("FILTERENVAMOUNT", 0.26f);
                break;
        }
    }

    if constexpr (buildFlavor() == InstrumentFlavor::advanced)
    {
        setParameterActual ("OSC3ENABLE", paramValue (apvts, "SUBOSCLEVEL") > 0.0001f ? 1.0f : 0.0f);
        setParameterActual ("RINGMODENABLE", paramValue (apvts, "RINGMOD") > 0.0001f ? 1.0f : 0.0f);
        setParameterActual ("FMENABLE", paramValue (apvts, "FMAMOUNT") > 0.0001f ? 1.0f : 0.0f);
        setParameterActual ("SYNCENABLE", paramValue (apvts, "SYNC") > 0.0001f ? 1.0f : 0.0f);
        // These patches have explicit enable switches, applied after the defaults.
        if (studioVirus::isAstral (studioProgram))
            studioVirus::apply (*this, studioProgram);
    }

    parameterEpoch.fetch_add (1);
    paramsDirty.store (true);
    updateHostDisplay (juce::AudioProcessorListener::ChangeDetails().withProgramChanged (true));
}

void AdvancedVSTiAudioProcessor::parameterChanged (const juce::String& parameterID, float newValue)
{
    if (parameterID == "CUTOFF")
    {
        cutoffDirty.store (true);
        return;
    }
    paramsDirty.store (true);
    if (parameterID == "PRESET" && ! suppressPresetCallback.load())
    {
        currentProgramIndex = juce::jlimit (0, juce::jmax (0, getNumPrograms() - 1), juce::roundToInt (newValue));
        pendingPresetIndex.store (currentProgramIndex.load());
        triggerAsyncUpdate();
        return;
    }

    if constexpr (buildFlavor() == InstrumentFlavor::vec1DrumPad)
    {
        if (parameterID.startsWith ("VECPADSELECT_") || parameterID.startsWith ("VECPERSONAL_"))
        {
            pendingExternalPadReload.store (true);
            triggerAsyncUpdate();
        }
    }
}

void AdvancedVSTiAudioProcessor::handleAsyncUpdate()
{
    const auto presetIndex = pendingPresetIndex.exchange (-1);
    const auto shouldRefreshExternalPads = pendingExternalPadReload.exchange (false);

    if (presetIndex >= 0)
        applyPresetByIndex (presetIndex);

    if constexpr (buildFlavor() == InstrumentFlavor::vec1DrumPad)
    {
        if (presetIndex >= 0 || shouldRefreshExternalPads)
            refreshExternalPadSamples();
    }
}

juce::AudioProcessor* JUCE_CALLTYPE createPluginFilter()
{
    return new AdvancedVSTiAudioProcessor();
}
