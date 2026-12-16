# AdvancedVSTi Bundled Instruments (JUCE VST3)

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

The shared source now builds these VST3 products:

- `Virus Synth`
- `AI Drum Machine`
- `AI 808 Machine`
- `AI Bass Synth`
- `AI TB303`
- `AI String Synth`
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

The packaged variants use flavor-specific defaults. `AI Drum Machine` is now voiced as a punchier 909-style kit, `AI 808 Machine` adds longer analogue-style low-end drums, and `AI TB303` adds a more resonant acid-bass flavor. The sampler variant adds internal sample-bank playback with loop-window controls, so it behaves like a compact ROMpler/sampler without depending on external content. The acoustic suite now covers `AI Piano`, `AI Strings`, `AI Violin`, `AI Flute`, `AI Saxophone`, `AI Bass Guitar`, and `AI Organ`: piano uses the bundled Splendid Grand library, and the others can load open multisample libraries from `.cache/OpenInstrumentSamples` for real SFZ-based playback.

## Fetch acoustic sample libraries

Run this once from the plugin repo root to populate `.cache/OpenInstrumentSamples` with the open sample sets used by the acoustic plugins:

```bash
python scripts/fetch_open_instrument_samples.py
```

That script pulls a sparse subset of Sonatina Symphonic Orchestra for strings / violin / flute, the FreePats electric bass repository for bass guitar, and small FreePats archive sets for tenor saxophone and church organ.

## GitHub Pages catalog

This repo now includes a static catalog site in `docs/` that is designed for GitHub Pages. The page:

- shows every bundled instrument in a responsive grid,
- loads real screenshot PNGs from `docs/screenshots/`,
- checks the latest GitHub release at runtime,
- and enables direct **VST3** / **Standalone** download buttons when the matching release assets exist.

The deployment workflow lives at `.github/workflows/deploy-pages.yml`.

## Automated GitHub build + download

This repository includes a GitHub Actions workflow at `.github/workflows/build-vsti.yml` that compiles the bundled VST3 instruments on `windows-latest` and `macos-latest` and uploads downloadable ZIP artifacts.

For durable public downloads, use `.github/workflows/release-vsti.yml`. That workflow:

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

## Build locally (Windows example)

1. Install JUCE and CMake.
2. Configure:

```bash
cmake -S . -B build -DJUCE_DIR=C:/dev/JUCE
```

3. Build:

```bash
cmake --build build --config Release
```

4. JUCE creates one `*.vst3` bundle per target in the build artifacts.
5. If you are using this repo as the `plugins/AdvancedVSTi` submodule inside AI Music Studio, copy the desired `.vst3` bundles into `../vsti/` from the parent app repo to package them with the app.

## Render catalog screenshots locally

If you want to refresh the UI screenshots used by the GitHub Pages catalog, build the optional screenshot exporters and run the helper script:

```bash
cmake -S . -B build-screens -DJUCE_DIR=/path/to/JUCE -DAIMS_BUILD_SCREENSHOT_EXPORTERS=ON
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
