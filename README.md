# Wavefronts

A two-oscillator wavetable synthesizer, built with [JUCE](https://juce.com), that you play by moving across your trackpad. It comes as a standalone Mac app and a VST3 instrument.

## Playing it

Wavefronts has three screens, switched with the **Play**, **Oscillators** and **Effects** tabs at the top.

### Play

The pad fills the window above an on-screen keyboard. Both oscillators' wavetables are drawn on it, crossing each other:

- **Oscillator 1** lies along the screen. Moving **up and down** on the pad moves it through its table.
- **Oscillator 2** stands upright. Moving **left and right** moves it through its table.

You don't need to click: each wavefront follows the pointer while it's over the pad, so you can take it right out to the pad's edges. Oscillator 1's wavefront runs from the bottom edge to the top, and oscillator 2's from the left edge to the right. Moving off the pad (onto the keyboard, say) holds them where they are.

Each oscillator's current wave, its *wavefront*, glows, and the glow brightens while notes sound. As a wavefront moves through its table, it leaves the waves it passes behind it as ripples, which keep the colour the wavefront had when it passed and fade away within about a second. Each oscillator's colour drifts smoothly as its position changes: oscillator 1 from cyan through violet to pink, oscillator 2 from ember through gold to green.

Play notes with:

- a **MIDI keyboard**. The standalone app plays from every MIDI input that's plugged in, including ones plugged in while it runs. The VST3 takes its MIDI from its host.
- the **on-screen keyboard**, by clicking its keys.
- your **computer keyboard** (A, W, S, E, D, F, T, G …) while the on-screen keyboard has focus.

### Oscillators

- **Wavetables:** each oscillator has a row of category tabs (Classic, Sync, Shaper, FM, Additive, Filtered, Vocal, Digital) over a grid of tiles, one for each table in the category shown. Click a tab to see its tables, and a tile to choose that table. A dot marks the tab holding the chosen table.
- **Osc 1 Level, Osc 2 Level:** set how loud each oscillator is, independently. Turn one down to hear the other alone.
- **Volume:** sets the output level.

### Effects

The sound goes through three effects in turn: chorus, then delay, then reverb. Each oscillator goes through its own chain of them, so you can, say, keep oscillator 1 dry while oscillator 2 sits deep in the reverb. Each has an **On** switch; an effect that's switched off shows faintly, and its settings are kept for when it's switched back on.

- **Chorus** thickens the sound with slowly swept copies of it. **Rate** sets how fast they sweep, **Depth** how far, **Delay** how far behind the sound they sit, and **Feedback** how much of them is fed back in.
- **Delay** repeats the sound, each repeat quieter than the last. **Time** sets the gap in milliseconds; with **Sync to tempo** on, **Note** sets it as a note length at the tempo instead (the host's, or 120 BPM in the standalone app). **Feedback** sets how slowly the repeats die away.
- **Reverb** puts a room around the sound. **Pre-delay** sets the gap before the room answers, **Size** the room's size, and **Decay** how long it rings. The **Room** menu sets all three at once to one of six rooms, from Metal Tank to Cathedral; it shows *Custom* once you turn them away from every room.

Each effect has two mix dials, **Osc 1 Mix** and **Osc 2 Mix**, at its panel's right, in the oscillators' colours. Each sets how much of the effected sound you hear from that oscillator. The other dials are shared by both oscillators.

Drag a dial up and down to turn it, and double-click it to reset it.

## The wavetables

Each table holds 128 single-cycle frames that morph from one end to the other. Moving through a table's position crossfades smoothly between neighbouring frames.

There are 83 tables in 8 categories. Most come from EZ Wavetable; the six marked ★ are Wavefronts' own.

| Category | Tables |
| --- | --- |
| Classic | Basic Shapes, Shape Morph ★, Sine → Saw, Sine → Square, Ramp Slope, PWM, Saw Phase, Saw Octaves, Square Octaves, Trapezoid, Sharkfin, Sine Squeeze, Triangle Pulse, Gauss Pulse, Rectifier |
| Sync | Saw Sync, Square Sync, Sine Sync, Tri Sync, Formant Sync, Reso Sync |
| Shaper | Sine Fold, Tri Fold, Sine Shaper, Tanh Drive, Asym Drive, Drive ★, Chebyshev, Phase Dist Saw, Phase Dist Pulse, Resonance ★ |
| FM | FM 1:1, 1:2, 1:3, 1:4, 1:5, 1:7, 2:1, 3:1, 3:2, FM Feedback, FM Stack, FM Metal, Self PM, Ring Mod |
| Additive | Harmonic Sweep, Additive Build, Buzz, Hollow → Full, Odd → Even, Octave Partials, Fifth Partials, Organ Drawbars, Organ Build ★, Primes, Spectral Tilt, Comb Sweep, Spectral Clouds, Spectral Drift ★, Glass, Phase Scramble, Bell Tones, Plucked String |
| Filtered | Resonant Saw, Resonant Square, Acid Saw, Thin Saw, Wah, Phaser, Dual Peak |
| Vocal | Vowels A-E-I-O-U, Choir U-O-A-E-I, Formant Sweep, Throat |
| Digital | Bitcrush, Downsample, Digital Steps ★, Stepped Saw, Chirp, Fractal, Noise Cycles, Pixel, XOR |

Each table's recipe, and what it does from one end to the other, is in `Source/Wavetables.cpp`.

Every frame is kept at 11 band limits, one per octave. Each note plays from the band limit that fits under the sample rate's Nyquist frequency, so high notes don't alias. Duller band limits are stored with fewer samples (from 2048 down to 256), so a table takes about 3 MB. A table is made the first time it's chosen (in about 10 ms, spread across the processor's cores) and kept from then on; every instance of the synth shares them. Until a newly chosen table is ready, the one before it keeps playing. The Oscillators screen's tiles show quick, rough previews, made all at once when it first opens.

## Building

You'll need CMake 3.22 or later and Xcode's command-line tools. The first configure downloads JUCE 9.0.2.

```bash
cmake -B build -DCMAKE_BUILD_TYPE=Release
cmake --build build --config Release -j10
```

This builds:

- **Standalone app:** `build/Wavefronts_artefacts/Release/Standalone/Wavefronts.app`
- **VST3 plugin:** `build/Wavefronts_artefacts/Release/VST3/Wavefronts.vst3`, which the build also copies to `~/Library/Audio/Plug-Ins/VST3`, where hosts find it.

The standalone app's Options button (top left of the window) opens JUCE's audio and MIDI settings.

## Source

| File | What it does |
| --- | --- |
| `Source/Wavetables.*` | Defines the 83 tables and their categories, and makes their band-limited frames |
| `Source/PluginProcessor.*` | The parameters, the voices (16 at once), the levels and an effects chain for each oscillator |
| `Source/Chorus.*`, `Source/Delay.*`, `Source/Reverb.*` | The effects, from EZ Synth |
| `Source/PluginEditor.*` | The window, the tabs and the Play screen's layout |
| `Source/WaveViewport.*` | The Play screen's pad: drawing, wavefront trails, pointer control |
| `Source/OscillatorsPage.*` | The Oscillators screen: the category tabs, table tiles and level dials |
| `Source/EffectsPage.*` | The Effects screen: a panel of switches and dials for each effect |
| `Source/Controls.*` | The glowing dials and switches the screens share |
| `Tests/Tests.cpp` | Checks every table, the synth's output with and without effects, and that each oscillator's effect mixes are its own (run `build/WavefrontsTests`) |
| `Source/StandaloneApp.cpp` | The standalone app, which opens MIDI inputs as they're plugged in |

### Parameters

All of these can be automated from a host:

| Parameter | Range |
| --- | --- |
| Osc 1 Shape, Osc 2 Shape | one of the 83 tables |
| Osc 1 Position, Osc 2 Position | 0 – 1, through the table |
| Osc 1 Level, Osc 2 Level | 0 – 100% |
| Volume | 0 – 100% |
| Chorus On | on or off |
| Chorus Rate | 0.05 – 10 Hz |
| Chorus Depth | 0 – 100% |
| Chorus Delay | 1 – 40 ms |
| Chorus Feedback | 0 – 95% |
| Delay On, Delay Sync | on or off |
| Delay Time | 1 – 2000 ms |
| Delay Note | a note length, used when Delay Sync is on |
| Delay Feedback | 0 – 100% |
| Reverb On | on or off |
| Reverb Pre-delay | 0 – 1000 ms |
| Reverb Size | 1 – 100 |
| Reverb Decay | 0.1 – 20 s |
| Chorus, Delay and Reverb Osc 1 Mix and Osc 2 Mix | 0 – 100% |

### Things to tweak

- **How long the ripples last:** `fadeSeconds` in `Trail::update` in `Source/WaveViewport.cpp`. Bigger means longer ripples.
- **The note envelope:** fixed for now, in the `Voice` constructor in `Source/PluginProcessor.cpp`, as attack, decay, sustain and release.
- **The oscillators' colours:** `Look::oscColour` in `Source/WaveViewport.cpp`.
