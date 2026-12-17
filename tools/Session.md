# Live Room and Session voices

## Playing the kit

Choose **Live Room** in AI VEC1 Drum Pads. In Auto, the velocity of a hit
selects a playing intensity and repeated hits alternate between takes.
Audition the sounds with the pad arrows to use a particular strike in a
pattern. Keep a consistent kick and let the drummer vary the hats, or layer
a hard backbeat over softer grace notes. Pad tuning and envelopes are saved
with the kit.

## Playing the Session voices

In AI Sampler, choose **Original** under **Session** to hear the existing
six Source programs. The other choices select a voice for the next notes.
The four electric basses use four velocity layers and alternating takes.
Try E1 to E2 (MIDI 28 to 40) with short rests before accents.

| Session | Starting point |
| --- | --- |
| Finger DI | Rounded fingerstyle low end |
| Pick DI | Sharper attack for a driving eighth-note part |
| Motor Bass | Bass with extra weight and drive |
| Phase Relay | A brighter, moving bass sound |
| Muted Wire | Short rhythmic figures |
| Analog Horn | Staggered synth brass chords |
| Bow Ensemble | Sustained string harmonies |
| Prism Lead | A clear melody over dense chords |
| Low Rev | Pitch effects around middle C |

## Credits and source files

- [Virtuosity Drums](https://github.com/sfzinstruments/virtuosity_drums/tree/9f04cf9a734527edfbb0a4eee1f674e45bbf71bc) by Versilian Studios with drummer Austin McMahon, CC0. Live Room uses edited and level-matched strikes.
- [Yamaha RBX electric bass](https://github.com/freepats/electric-bass-YR/tree/8dcb7ea9116f417273ef8c030d15e7b3aa654301) by Andrea Biasior for FreePats, CC0. The bass voices use velocity and take maps with different tone shaping.

The other Session voices and the ten modeled kits are synthesized. No music
recording or commercial drum library is embedded. The source manifest records
the SHA-256 of every input. Only the developer download step uses a network.

## Rebuilding the sound banks

The checked-in banks are ready for CMake. To regenerate both from the
instrument repository root, use Python 3.10 or later with NumPy, SciPy and
SoundFile. Set `MUTAGEN_SESSION_CACHE` to choose a source cache outside the
checkout. Existing files with an unexpected digest are rejected.

```sh
python tools/StudioRoom.py --download
python tools/RenderDrumMachines.py
python tools/SessionTones.py
```

The VEC bank contains 541 named articulations with shared data for identical
waves. The sampler bank contains 306 regions. Both plug-ins use memory-backed
playback without sample reads from disk in the audio callback.
