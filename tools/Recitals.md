# Recorded voices and tone controls

A project can keep its instrument preset, add a different recorded source, shape the response to touch and change the balance of individual harmonics. The instrument saves these settings in the plug-in state. Each instrument embeds its own bank, so playback needs no network or third-party sample path.

## Choosing a sound

1. Choose a preset. On an instrument with a recorded bank, open **Instrument** and choose a **Recorded voice**. **Off** keeps the original sound. **Recorded Mix** controls how much of the performance comes from that voice.
2. On **Match** choose **Load fingerprint** to try an instrument profile or one of the tones measured in Mutagen. The profile sets the blend, sub tone, partials and response. It leaves the main preset and its effects in place. **Reset Match controls** clears this layer.
3. Use **Response** for decay, damping, beating, hammer or pick attack, breath or bow noise, touch and key tracking. Four additional modes have independent frequency ratios and levels for partials between the integer harmonics.
4. Use **Harmonics** to boost or cut selected overtones of the current sound. Twelve filters follow each MIDI note. The bandwidth, amount, rise time and tilt controls shape how strongly they act. Lower the amount to hear the original tone again.

Match and Harmonics start neutral. A recording is selected separately. The edits can also be animated by the host. Clean Guitar has its own editor and performance model in the host repository. It uses the guitar bank and the harmonic filters there. The pad instruments use per-pad and drum controls.

## Banks

The 41 recorded voices contain 890 pitched samples. The instrument finds the closest recorded key, compensates measured pitch and blends available dynamics by velocity. Decaying notes play through their tails. Sustained notes use individually selected loops. The shared, immutable bank decodes outside note playback.

| Instrument | Recorded voices | Samples |
| --- | --- | ---: |
| Piano | Studio Grand, Close Grand, Upright | 108 |
| Organ | Church Diapason, Quiet Chapel, Renaissance 8 ft, Full Organ | 70 |
| Electric Piano | FM Tines | 44 |
| Clean Guitar | Nylon strings, Steel strings, Electric bridge | 124 |
| Bass Guitar | Fingered electric, Picked electric | 25 |
| Upright Bass | Pizzicato Bass, Bowed Bass | 33 |
| Strings | Violin Section, Viola Section, Cello Section, Plucked Section | 90 |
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
```

The scripts verify files against the pinned Git tree blobs. Held-out entries are excluded when packing. The pitched MRC1 format uses a little-endian header with rate, voice count and layer count, followed by zero-terminated labels. Each layer carries a one-based voice index, key, velocity, flags, loop index, root frequency and the length of its embedded 32 kHz mono 16-bit FLAC. Keep the order of existing voice labels stable to preserve projects. The host fingerprint assets need recalibration when a playback model changes.
