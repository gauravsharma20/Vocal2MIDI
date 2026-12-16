# Vocal2MIDI (VST3, first draft)

Sing into an audio track; Vocal2MIDI sends MIDI notes that another track's instrument plays.
The vocal passes through unchanged.

## Build and install (macOS, once)

1. Unzip this folder somewhere, for example in Documents.
2. Open Terminal, type `bash ` (with a space), drag `build.sh` into the Terminal window, press Return.
3. If it asks for Apple's command line tools, click Install, then run step 2 again.

The script builds `Vocal2MIDI.vst3`, installs it in `~/Library/Audio/Plug-Ins/VST3`, and leaves a copy in this folder.

## Use in Ableton Live 12

1. Settings > Plug-ins: turn on "Use VST3 Plug-in System Folders", then Rescan.
2. Vocal track (audio): Audio From = your mic, Monitor = In. Add Plug-ins > Vocal2MIDI first in the chain.
3. Instrument track (MIDI): load an instrument. MIDI From = the vocal track, then Vocal2MIDI in the chooser below. Monitor = In.
4. Sing. The light turns green while a note is playing.

## Use in Logic Pro (Audio Unit)

Logic only loads Audio Units, and it cannot route MIDI out of an audio-effect plug-in,
so in Logic the notes travel through a virtual MIDI port named Vocal2MIDI (on by default in Logic).

1. Audio track: input = your mic, input monitoring on. Audio FX slot > Audio Units > Vocal2MIDI > Vocal2MIDI.
2. Software instrument track with any instrument. In the track inspector, set MIDI In Port to Vocal2MIDI
   (or leave All and keep the track selected), and record-enable it.
3. Sing.

## Controls

| Control | Default | What it does |
| --- | --- | --- |
| Speed | 70 % | Higher reacts faster; lower smooths vibrato and scoops |
| Transition | 0.80 st | Pitch movement needed before the note changes |
| Low / High | E1 / G4 | Range tracked (Live note names, C3 = MIDI 60). Higher Low = shorter analysis window, less delay |
| Start | 30 ms | How long a pitch must hold steady before a note starts or changes |
| Gate | -45 dB | Input level that opens tracking; closes 6 dB lower |
| Release | 80 ms | How long a note is held after level or pitch is lost |
| MIDI ch | 1 | Channel the notes are sent on |
| Panic | | Note-off and All Notes Off now |

## Files

- `Source/NoteCore.h` - note logic (same as the Max for Live version), sample by sample on the audio thread
- `Source/PitchDetector.h` - YIN pitch detector, 128-sample hop, window sized from Low
- `Source/PluginProcessor.*`, `Source/PluginEditor.*` - the plugin and its interface
- `tests/core_test.cpp` - offline tests of the detector and note logic (`build/core_test`)
- `tests/host_test.cpp` - loads the built VST3 and checks its MIDI output (developer use)
