# AdvancedVSTi Bundled Instruments (JUCE VST3)

## Mutagen Studio 0.4.15

**AI Lead Synth** has a **Texture** page. Start with Saw Lead. Raise
Blend for a second oscillator made of filtered noise. Use Focus to
narrow the bands and Shift to move them together. Key track at zero
keeps the band centres fixed. At full level they follow the played
note. The sixteen level controls cover 100 Hz to 18.1 kHz. Use Width
for the noise, Phase for the stereo angle of the Match partials and
Expression and Pan for the complete voice. Check the corresponding
automation lanes before adjusting a control in a reconstructed project.

**AI VEC1 Drum Pads** has a **Resonance** page on all 23 pads. Assign
a pad to Bank A, B or C and raise Blend. Each bank has twelve modes.
Select a mode to edit its frequency, level and decay. Gain, Rise and
Damp affect the whole bank. Pads sharing a bank can have different
tunings. Changing a bank affects new hits. A sounding cymbal keeps
its original settings. Choose Off for the original pad.

**AI Strings** and **AI Violin** have a **Friction** control on Adagio
and Solo bow. It brings out the irregular part of a recorded bow
stroke. Keep the level low on smooth notes. It starts at zero, so
earlier projects retain their sound.

## Recorded instruments

**AI Strings** now includes 70 sustained stereo section recordings from
VSCO 2 Community Edition. Choose an Adagio fingerprint, then use **Concert
Mics** for the balance between the recorded section and the legacy blend.
**Bow Release** follows the recorded end of the stroke. **Bow Spectrum**
and **Match Blend** shape the recorded harmonics with the editable Match
partials. At full Concert Mics the sound comes from the players throughout.
Earlier projects start with the original microphone balance. The instrument
stores no audio from the imported song.

**AI Violin** uses a single stereo performance for each note on its **Solo bow** page. Choose **Recorded Solo Violin** on Match. **Pitch follow** reduces the tuning motion of the original player so an imported bend can supply the new vibrato. Pressure and velocity can switch the attack between two recorded takes. The original violin remains available with the solo blend at zero.

See [recording sources and build instructions](tools/Recitals.md).

**AI Choir** adds a Choir Depth control. At zero it preserves the original
five patches. Raise it to blend in four singers with independent tuning,
vowel resonances, vibrato and staggered attacks. The **Full Ahs** and
**Symphonic Oohs** fingerprints set both Choir Depth and Vowel. These
settings travel with the project and with exported tone profiles.

The **Chime Bars** fingerprint for AI Mallets combines a short bright
inharmonic strike with a longer pitched ring. Adjust the first mode ratio
and level on the Response page to match the bar material.

**AI VEC1 Drum Pads** has a Drum synth page on pads 38 through 47. Select
a pad, then open Drum synth. Blend mixes the original hit with a pitched
body and filtered noise. Body Hz and Body set the pitch and balance.
Noise Hz and Width control the centre and bandwidth of the noise. Ring ms
and Noise ms set the two decay times to fall by 40 dB. The original Hold
and Release controls still gate the whole pad. All ten blends default to
zero in older sessions. The screenshot exporter accepts
`output.png 0 --check-percussion` to verify the panels, decay at five
sample rates, and old and new patch recall.

The default build supplies 25 instruments to Mutagen. The workstation adds
Clean Guitar and 14 inserts from its own `native/fx` directory. Use JUCE
8.0.15 with CMake 3.22 or newer.

```sh
cmake -S . -B build-studio -DJUCE_DIR=/path/to/JUCE -DAIMS_BUILD_STANDALONE=OFF -DCMAKE_BUILD_TYPE=Release
cmake --build build-studio --config Release --parallel 3
```

The [recorded voices](tools/Recitals.md) include multiple pianos, organ
registrations, basses, guitars, strings, winds and sung vowels. Choose
spiccato or tremolo under **Bowing** in Strings. In Choir, blend a recorded
short, sustained or layered Ah with the model. **Match** loads a tone
fingerprint from a solo import. **Response** adjusts articulation and
dynamics. **Harmonics** changes the spectrum relative to the played pitch.
The recordings and drum banks are checked in. No sample download is required.

The [original catalog and FX](#classic-pack) remain available with
`-DAIMS_CLASSIC_PACK=ON`. Use a separate build directory and keep the packs in
separate scan paths. Some products share VST3 IDs but have different controls.
Use the same pack when reopening an existing session.

## Mutagen Studio 0.4.6

Meters, pads and synth displays follow the display refresh clock up to 60 updates per second. The editor uses a timer when the host cannot supply display events. Pad flashes and meter decay keep their original duration.

### Virus Synth programs and vocal controls

The factory bank now has 77 programs. The first 20 keep their positions.
The additional sounds include 15 leads, basses, hits and sweeps from the
Firestarter session, 40 programs from Flying Into a Star and Dancing Galaxy,
then Firestarter Voice and Firestarter Shout. The bank contains panel settings
only. Song automation and external inserts remain part of each project.
If you have imported MIDI programs, those keep their place before the new bank.

On the **Vocal** page, turn on **Enabled** and raise **Mix** to hear the
formant filter. **Vowels** moves between A, E, I, O and U. **Manual** gives
each of the four formants a frequency and level. Try a short Syllable envelope
on a bright saw, then adjust Motion and Accent to shape each attack. Breath,
Grit, the notch and presence controls work in both modes. The stage is off
in earlier projects.

### Edit from the displays

The amp and filter envelopes show a moving level while notes play. Drag the
left dot for attack, the middle dot for decay and sustain, or the right dot
for release. The mouse wheel changes the contour. Hold Shift to make smaller
changes. Double-click a point to reset its controls.

On **Effects**, drag the insert, echo and room points to adjust their knobs.
In Virus Synth, switch to **EQ** to see the live output spectrum. Drag low,
mid and high bands by frequency and gain, and scroll over a band to adjust Q.
In Manual mode on **Vocal**, drag F1 through F4 to move the formants and
scroll to adjust focus. The display uses the stereo output of the instrument.

### Sustained notes in Virus Synth

Enable **Full note** on the **Envelopes** page for pads and drones longer
than the Note gate. Use Amp Sustain to set the held level. Note-off still
starts the release. The switch defaults to off and leaves existing patches
on their original timed gate.

### Personal sounds for AI VEC1 Drum Pads

Open **Browse** on a pad, filter by pack or type part of a name, then
select a hit to audition and assign it. **Use kit sound** returns just that
pad to the current kit. Pitch, level and envelope controls work with either
source. See [Personal pad library](docs/PersonalPads.md) to build or move
a private collection. Try the four original [Orbit kicks](examples/Orbit/Kicks)
with the importer. Their [generator](scripts/generate_orbit_kicks.py) uses
oscillators, a pitch sweep and a shaped amplitude envelope.

## Mutagen Studio 0.4.4

The built-in strings, violin, flute, saxophone and bass guitar now track
concert pitch across registers. The bass guitar keeps its octave layer
under the pluck as it fades. Holding an upper note no longer triggers
the pick a second time. Short custom sample loops still repeat.

When opening older sessions made with these generated sounds, check
any manual transposition used to compensate for the old tuning. External
SFZ instruments retain their own key maps and tuning.

Pick **Linn Mix** at the top of the VEC kit menu to play the layered kick,
gated backbeat and tuned toms straight from the pads. For separate channels,
choose **LinnDrum / Studio** and step through the articulations. The direct
hits leave space for your own EQ, compression and room. Each pad has its own
tuning, level, attack, hold and release.

VEC has eleven embedded kits with 541 articulations across notes 36 to 58.
The first ten use original synthesis, including two LM-1 style kits, two
LinnDrum style kits, the console mix, Midnight, Detroit, Sunset, Pulse and
Soundstage. These need no hardware ROM or commercial samples. Live Room
adds 112 recorded strikes. Use Auto for velocity and alternating takes,
or lock a single take with the arrows. Local banks stay on your computer.

In **AI Sampler**, switch **Session** from **Original** to a DI bass,
synth brass or ensemble. The original Source bank remains available.
[Session sound guide and credits](tools/Session.md)

Both banks ship with the source. A clean build needs no Python or network
access for these sounds. The plug-ins prepare shared sample data before
playback and latch the sound on note-on. Existing kit indices stay in place.
With a generic editor, enable **Linn Mix** on **LinnDrum / Studio** for the
printed sound.

## Instrument controls

The pitched instruments add a performance page for glide and vibrato. Use
the envelope graph to compare linear and log contours. Earlier sessions
recall their saved contour. Controls vary by instrument.

The shared JUCE engine provides the following building blocks.

- Oscillator types: sine, saw, square, noise, sample (internal placeholder sample buffer).
- Unison voice stacking + detune.
- FM operator amount.
- Oscillator hard-sync style reset control.
- Amp and filter ADSR envelopes with logarithmic/exponential shaping.
- Filter modes: low-pass, high-pass, band-pass, notch.
- Two assignable LFOs (pitch and filter assignments in this version).
- Arpeggiator modes: up, down, up/down, random.
- Rhythm gate and per-note oscillator length gate.

## Classic pack

The standalone installer and catalog release workflow use the original
15 instruments and 13 effects in `Source/Classic`. The optional sample
libraries below apply to this pack. Its instruments are

- `Virus Synth`
- `AI 909 Drum Machine`
- `AI Bass Synth`
- `AI Lead Synth`
- `AI Pad Synth`
- `AI Pluck Synth`
- `AI Sampler`
- `AI VEC1 Drum Pads`
- `AI Piano`
- `AI Strings`
- `AI Violin`
- `AI Flute`
- `AI Saxophone`
- `AI Bass Guitar`
- `AI Organ`

AI Sampler offers internal playback and loop controls. AI Piano supports
the Splendid Grand library. The other acoustic instruments can load SFZ
libraries from `.cache/OpenInstrumentSamples`.

## Fetch acoustic sample libraries

Run this once from the plugin repo root to populate `.cache/OpenInstrumentSamples` with the open sample sets used by the acoustic plugins:

```bash
python scripts/fetch_open_instrument_samples.py
```

That script pulls a sparse subset of Sonatina Symphonic Orchestra for strings / violin / flute, the FreePats electric bass repository for bass guitar, and small FreePats archive sets for tenor saxophone and church organ.

To try the newer GrandOrgue-based `AI Organ` banks locally, run:

```bash
python scripts/fetch_open_instrument_samples.py --include-grandorgue-organ
```

That downloads Lars Palo's `Burea Church` GrandOrgue package, extracts a curated subset of stops, converts the internal WavPack-compressed samples to PCM `.wav` with `ffmpeg`, and generates four SFZ banks for `Cathedral Principal`, `Soft Stops`, `Bright Mixture`, and `Warm Diapason`. The runtime will prefer those generated banks automatically when they are present. The upstream set is published under `CC BY-SA 2.5`, so treat this as a user-local fetch path rather than content to bundle blindly into installers or releases.

## Fetch TR-909 drum samples

`AI 909 Drum Machine` can now switch to real TR-909 one-shots if a local library is present. The recommended fetch path is:

```bash
python scripts/fetch_tr909_samples.py
```

That downloads the Audiorealism TR-909 pack into `.cache/TR909Samples/Audiorealism/TR-909-44.1kHz-16bit`, which the plugin will discover automatically. You can also point the runtime at another local root with `AI_MUSIC_STUDIO_TR909_LIBRARY`.

Important: the upstream Audiorealism readme says the sample pack may not be redistributed without permission. Treat this as a user-local download step rather than content to bundle into public installers or releases.

## GitHub Pages catalog

This repo now includes a static catalog site in `docs/` that is designed for GitHub Pages. The page:

- shows every bundled instrument in a responsive grid,
- loads real screenshot PNGs from `docs/screenshots/`,
- checks the latest GitHub release at runtime,
- and enables direct **VST3** / **Standalone** download buttons when the matching release assets exist.

The deployment workflow lives at `.github/workflows/deploy-pages.yml`.

## Automated GitHub build + download

The GitHub Actions workflow at `.github/workflows/build-vsti.yml` compiles the Studio VST3 instruments on Windows and macOS and uploads downloadable ZIP artifacts.

The catalog uses `.github/workflows/release-vsti.yml` for the Classic pack. It

- builds Windows and macOS release outputs,
- packages every instrument separately,
- creates cross-platform ZIPs for **VST3** and **Standalone**,
- and uploads them to a GitHub release with predictable asset names that the catalog page can discover automatically.

### When it runs

- Pushes affecting the native VST source tree
- Pull requests affecting the native VST source tree
- Manual runs from **Actions > Build Bundled VST3 Instruments > Run workflow**

### How to publish downloads

1. Open **Actions > Release Bundled Instruments**.
2. Run the workflow and provide a tag such as `v0.2.0`, or push a matching Git tag.
3. Wait for the release workflow to finish.
4. The GitHub Pages catalog will then pick up the latest release automatically and enable the matching download buttons.

## Build the Classic pack locally (Windows example)

1. Install JUCE and CMake.
2. Configure:

```bash
cmake -S . -B build -DJUCE_DIR=C:/dev/JUCE -DAIMS_CLASSIC_PACK=ON
```

3. Build:

```bash
cmake --build build --config Release
```

4. JUCE creates one `*.vst3` bundle per target in the build artifacts.
5. For the workstation use `scripts/build_bundled_vsti.py` from the parent repository. It selects the Studio processors explicitly.

## Build a Windows installer

The runtime now looks for shared sample data in this order:

- bundled plugin resources inside the `.vst3` itself,
- `%ProgramData%\AI Music Studio\VSTData\...`,
- and explicit overrides from `AI_MUSIC_STUDIO_VST_DATA_ROOT`, `AI_MUSIC_STUDIO_OPEN_INSTRUMENT_SAMPLES`, `AI_MUSIC_STUDIO_PIANO_LIBRARY`, `AI_MUSIC_STUDIO_VEC1_LIBRARY`, or `AI_MUSIC_STUDIO_TR909_LIBRARY`.

That lets a Windows installer place every plugin in `C:\Program Files\Common Files\VST3` while keeping shared libraries in `%ProgramData%` where the DAW-facing VSTs can still resolve them consistently.

1. Build the Windows release artifacts:

```bash
cmake -S . -B build -DJUCE_DIR=C:/dev/JUCE -DAIMS_CLASSIC_PACK=ON
cmake --build build --config Release
```

2. Collect the built `.vst3` bundles into the expected packaging layout:

```bash
python scripts/package_platform_builds.py --build-dir build --platform windows --output-dir dist/release-input/windows
```

3. Install [Inno Setup 6](https://jrsoftware.org/isinfo.php) and build the installer:

```bash
python scripts/build_windows_installer.py --package-root dist/release-input/windows --build-dir build --fetch-open-instrument-samples
```

If `AI Piano` or `AI VEC1 Drum Pads` are not already carrying their sample libraries inside the built `.vst3` bundles, pass the source roots explicitly with `--piano-library-dir` and `--vec1-library-dir`, or configure CMake with `-DAIMS_PIANO_LIBRARY_DIR=...` and `-DAIMS_VEC1_LIBRARY_DIR=...` before building.

Use `--skip-compile` if you only want the staged installer layout plus the generated `.iss` file. A successful compiled build writes `AI-Music-Studio-Bundled-Instruments-Windows-Installer-<version>.exe` into `dist/windows-installer/`.

The installer now lets the user choose either the default VST3 target folder (`C:\Program Files\Common Files\VST3`) or a custom VST3 folder during setup. Standalone `.exe` builds still install into `C:\Program Files\AI Music Studio\Standalone\...`, and shared sample libraries still install into `%ProgramData%\AI Music Studio\VSTData`. There is no separate VST3 registration step beyond copying the bundles into the chosen VST3 folder and rescanning plugins in the DAW if needed.

## Build a Windows installer for the FX pack

For the native FX suite, use the dedicated wrapper:

```bash
python scripts/build_windows_fx_installer.py --build-dir build
```

That script:

- packages the FX `.vst3` bundles into `dist/release-input/windows-fx/`,
- generates an Inno Setup installer in `dist/windows-installer-fx/`,
- defaults plugin installation to `C:\Program Files\Common Files\VST3`,
- and shows the same custom-folder choice page if the user wants a different VST3 location.

Use `--skip-package` if `dist/release-input/windows-fx/` is already staged, or `--skip-compile` if you only want the packaged layout plus the generated `.iss` file.

## Render catalog screenshots locally

If you want to refresh the UI screenshots used by the GitHub Pages catalog, build the optional screenshot exporters and run the helper script:

```bash
cmake -S . -B build-screens -DJUCE_DIR=/path/to/JUCE -DAIMS_CLASSIC_PACK=ON -DAIMS_BUILD_SCREENSHOT_EXPORTERS=ON
cmake --build build-screens --config Release
python scripts/render_instrument_screenshots.py --build-dir build-screens
```

That writes PNG files into `docs/screenshots/`.

## About `.dll`

Modern plugin hosts typically use **VST3** (`.vst3`). Legacy VST2 `.dll` output is generally not enabled in current JUCE/public SDK workflows.

If you specifically need a `.dll`, use one of:
- a host that supports CLAP/LV2 with bridge tools,
- an older licensed VST2 pipeline,
- or deploy VST3 and rely on host-native support (recommended).

[Buy me a coffee](https://buymeacoffee.com/dhooksterm)

Donate with crypto — Solana (SOL): `G7UcLGoFL8fMuJk1D2eHBCtX8sLYedLZygg4kmK9Kwuw`
