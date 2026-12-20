# Recorded voices and tone controls

A project can keep its instrument preset, add a different recorded source, shape the response to touch and change the balance of individual harmonics. The instrument saves these settings in the plug-in state. Each instrument embeds its own bank, so playback needs no network or third-party sample path.

## Choosing a sound

1. Choose a preset. On an instrument with a recorded bank, open **Instrument** and choose a **Recorded voice**. **Off** keeps the original sound. **Recorded Mix** controls how much of the performance comes from that voice.
2. On **Match** choose **Load fingerprint** to try an instrument profile or one of the tones measured in Mutagen. The profile sets the blend, sub tone, partials and response. It leaves the main preset and its effects in place. **Reset Match controls** clears this layer.
3. Use **Response** for decay, damping, beating, hammer or pick attack, breath or bow noise, touch and key tracking. Four additional modes have independent frequency ratios and levels for partials between the integer harmonics.
4. Use **Harmonics** to boost or cut selected overtones of the current sound. Twelve filters follow each MIDI note. The bandwidth, amount, rise time and tilt controls shape how strongly they act. Lower the amount to hear the original tone again.

On Strings, **Bowing** selects a short spiccato or a sustained tremolo. **As played** restores the previous voice selection. On Choir, the short and sustained Ah voices use single performances. Choral Ah layers four recordings of one singer, with independent pitch and time adjustments. All three use the same vowel. Try blending the model with the recordings for other colours.

Match and Harmonics start neutral. The nine recorded performance fingerprints select their matching articulation on Strings, Violin or Choir and start at full recorded mix. Switching back to a modelled fingerprint or resetting Match clears this articulation. The host can automate these edits. Clean Guitar has its own editor and performance model in the host repository. It uses the guitar bank and the harmonic filters there. The pad instruments use per-pad and drum controls.

## Adagio on Strings

On **Match**, load **Adagio Violins**, **Adagio Violas** or **Adagio Cellos**. Each selects the corresponding recorded section and turns up **Blend** on the **Adagio** page. The instrument selects soft and loud takes by pitch and blends them by velocity. With the recorded voice set to Off the section follows the keyboard register. Set Adagio Blend to zero for the original path.

- **Rise ms** sets the time it takes to draw the bow. **Legato** shortens the attack when a nearby note is held or has just been released. **Swell** shapes the pressure during the stroke. The amplitude envelope still controls note release.
- **Concert mics** selects the stereo recordings. At full level, the sound comes entirely from the real players. The bow continues through the long take before it crossfades into a sustain loop. **Bow release** fades into the recorded ending on key-up. Allow enough time on Amp Release to hear it.
- **Spread** separates the tuning of overlapping layers. **Width** adjusts the stereo field. **Vibrato** adds pitch movement to the players’ own vibrato.
- **Warmth** softens high harmonics. **Bow air** adds the high frequencies from the recordings.
- Raise **Spectrum** and **Match Blend** together to filter the recorded bow using the editable Match partials. The centre and sides follow the tone separately. Set **Spectrum** to zero for the unfiltered stereo pair.
- Turn **Concert mics** down to hear the earlier section sound. Three sample voices play neighbouring zones at the correct pitch. Match Blend brings in six modelled players alongside the main voice.

All twelve controls support host automation. Projects saved before Concert Mics was added retain their earlier sound. The new stereo recordings reuse 70 of the existing section performances.

## Solo bow on Violin

Choose **Recorded Solo Violin** on **Match**. The solo bank uses 22 long stereo performances from the solo Violin sustain recordings in VSCO 2 Community Edition. It chooses a single take for each note. Set **Blend** to zero to return to the original path. Earlier projects load at zero. All twelve controls can be automated.

- **Pressure** and note velocity choose a softer or louder take at key-down. Pressure continues to change brightness and level during a held note.
- **Rise**, **Legato**, **Swell** and **Bow release** shape contact, connected entries, sustained movement and the recorded tail. Allow enough Amp Release for that tail.
- **Pitch follow** reduces recorded pitch motion using a tuning measurement every 5 ms. Leave it down for the natural vibrato of the take. Raise it for a MIDI part with its own pitch curve. **Vibrato** adds more motion if required.
- **Width** adjusts stereo ambience. **Warmth** and **Bow air** tilt the sound. Raise **Spectrum** with **Match Blend** and edit the Match partial levels to change the balance of the bow harmonics.

## FM layer on Electric Piano and Mallets

Raise **Blend** to mix a frequency-modulated tone with the model or its recorded voice. Start with **Ratio** at 2 and raise **Index** for a brighter strike. **Velocity** scales the brightness with MIDI velocity. **Decay** is the time in milliseconds for the initial modulation to fall by about two thirds of the distance to **Sustain**. Set Sustain to zero for a pure tone at the end of the strike. The amplitude envelope controls the length of the note separately.

**Bell ratio** sets the frequency of a short additional resonance relative to the played key. Try fractional ratios for metallic bars. **Bell level** sets its strength. These oscillators follow pitch bend, and reduce their high-frequency content near the sample rate limit. The harmonic filters and effects follow the blend. All eight dials can be automated. Blend starts at zero on factory programs and when loading a project from before this feature.

## Banks

The 46 recorded voices across 15 instruments contain 991 pitched samples, including 16 layered choral notes. The instrument finds the closest recorded key, compensates measured pitch and blends available dynamics by velocity. Decaying notes play through their tails. Sustained notes use individually selected loops. The shared, immutable bank decodes outside note playback.

| Instrument | Recorded voices | Samples |
| --- | --- | ---: |
| Piano | Studio Grand, Close Grand, Upright | 108 |
| Organ | Church Diapason, Quiet Chapel, Renaissance 8 ft, Full Organ | 70 |
| Electric Piano | FM Tines | 44 |
| Clean Guitar | Nylon strings, Steel strings, Electric bridge | 124 |
| Bass Guitar | Fingered electric, Picked electric | 25 |
| Upright Bass | Pizzicato Bass, Bowed Bass | 33 |
| Strings | Violin Section, Viola Section, Cello Section, Plucked Section, Section spiccato, Section tremolo | 133 |
| Choir | Ah sustain, Ah short, Choral Ah | 58 |
| Violin | Solo Bow, Pizzicato | 39 |
| Brass | Natural Trumpet, Muted Trumpet, Tenor Trombone, French Horn, Tuba | 83 |
| Flute | Silver Flute, Flute Vibrato, Piccolo | 34 |
| Reeds | Clarinet, Oboe, Bassoon | 61 |
| Saxophone | Tenor, Tenor Vibrato, Saxello | 51 |
| Harp | Concert Harp, Folk Harp | 69 |
| Mallets | Marimba, Orchestral Bells, Vibes, Xylophone | 59 |

Concert Percussion adds 82 takes across 23 pads, including orchestral bass drums, snare wire settings, rolls, cymbals, toms, hand drums and auxiliary percussion. Round robins and the available dynamic layers come from the individual performances. VEC1 also offers a synthetic kick layer with its own pitch sweep, attack and decay.

## Recording credits

These banks use recordings released under [CC0](https://creativecommons.org/publicdomain/zero/1.0/). Sources are credited for provenance. The banks contain selections edited for pitch, onset, level, duration and playback.

* [Versilian Community Sample Library](https://github.com/sgossner/VCSL) by Versilian Studios and contributors and [Versilian Studios Chamber Orchestra 2 Community Edition](https://github.com/sgossner/VSCO-2-CE) supply the keyboards, orchestral and percussion samples.
* The additional string articulations use [VSCO spiccato and tremolo recordings](https://github.com/sgossner/VSCO-2-CE/tree/440300901dfe9275fd84e0b7763af1f8443ae62e). [Karoryfer Samples](https://github.com/sfzinstruments/legato_vocal_tutorial/tree/fac6461ee4c7f498b23246eced644616fa58d2ec) supplies the sustained and short sung vowels and the source material for the layered version.
* [Meta Open Sound](https://github.com/facebookincubator/Meta-open-sound) supplies acoustic nylon and steel guitars.
* [FreePats FSBS direct](https://github.com/freepats/electric-guitar-FSBS-direct) supplies the clean electric bridge. [FreePats Electric Bass YR](https://github.com/freepats/electric-bass-YR) by Andrea Biasior supplies Yamaha RBX fingered and picked bass.

## Rebuild the banks

Normal builds use the versioned resources. To regenerate them, run these commands from the plug-in repository using Python with NumPy, SciPy and SoundFile. The first run fetches the pinned public recordings. Set `MUTAGEN_ACOUSTIC_CACHE` to choose another cache location. The default is `.cache/acoustic`. Use a fresh cache after a source revision change.

```sh
python tools/acoustic_sources.py download
python tools/acoustic_pack.py
python tools/acoustic_pack.py Source/Recitals
python tools/concert_drums.py --download --pack Source/ConcertDrums.mtg
python tools/plucked_pack.py Source/Recitals
python tools/section_pack.py Source/Recitals
python tools/concert_strings.py Source/Recitals
python tools/section_profiles.py
```

The scripts verify files against the pinned Git tree blobs. Held-out entries are excluded when packing. The pitched MRC1 format uses a little-endian header with rate, voice count and layer count, followed by zero-terminated labels. Each layer carries a one-based voice index, key, velocity, flags, loop index, root frequency and the length of its embedded 32 kHz mono 16-bit FLAC. Keep the order of existing voice labels stable to preserve projects. The host fingerprint assets need recalibration when a playback model changes.

Each MST1 stereo section has a little-endian sample rate and layer count. Each layer stores key, velocity, measured root frequency, loop start, loop end, release position and FLAC length, then the two-channel 32 kHz FLAC. Positions count sample frames. MST2 uses the same structure for solo violin. Between the FLAC length and each FLAC payload, it stores a 32-bit count and that many little-endian floating-point playback speed ratios at 5 ms intervals. Pitch Follow controls the amount of correction applied. The original MRC1 data remains available for project recall.
