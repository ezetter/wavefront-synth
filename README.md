# Wavefronts

A two-oscillator wavetable synthesizer, built with [JUCE](https://juce.com), that you play by moving across your trackpad. It comes as a standalone Mac app and a VST3 instrument.

## Playing it

Wavefronts has two screens, switched with the **Play** and **Setup** tabs at the top.

### Play

The pad fills the window above an on-screen keyboard. Both oscillators' wavetables are drawn on it, crossing each other:

- **Oscillator 1** lies along the screen. Moving **up and down** on the pad moves it through its table.
- **Oscillator 2** stands upright. Moving **left and right** moves it through its table.

You don't need to click: each wavefront follows the pointer while it's over the pad, so you can take it right out to the pad's edges. Oscillator 1's wavefront runs from the bottom edge to the top, and oscillator 2's from the left edge to the right. Moving off the pad (onto the keyboard, say) holds them where they are.

Each oscillator's current wave, its *wavefront*, glows, and the glow brightens while notes sound. As a wavefront moves through its table, it leaves the waves it passes behind it as ripples, which keep the colour the wavefront had when it passed and fade away within a couple of seconds. Each oscillator's colour drifts smoothly as its position changes: oscillator 1 from cyan through violet to pink, oscillator 2 from ember through gold to green.

Play notes with:

- a **MIDI keyboard**. The standalone app plays from every MIDI input that's plugged in, including ones plugged in while it runs. The VST3 takes its MIDI from its host.
- the **on-screen keyboard**, by clicking its keys.
- your **computer keyboard** (A, W, S, E, D, F, T, G …) while the on-screen keyboard has focus.

### Setup

- **Wavetables:** each oscillator has a grid of tiles, one for each of the 16 built-in tables. Click a tile to choose that table.
- **Mix:** crossfades from oscillator 1 to oscillator 2. It's an equal-power crossfade, so the middle isn't quieter.
- **Volume:** sets the output level.

Double-click either slider to reset it.

## The wavetables

Each table holds 128 single-cycle frames that morph from one end to the other. Moving through a table's position crossfades smoothly between neighbouring frames.

| Table | From start to end |
| --- | --- |
| Classic | sine → triangle → saw → square |
| Sine to Saw | a sine that gains harmonics until it's a saw |
| Pulse Width | a square that narrows to a thin pulse |
| Hard Sync | a saw synced to the fundamental, its slave pitch sweeping up to 8× |
| Harmonic Sweep | a peak of harmonics sweeping from the 1st to the 31st |
| Vowels | formants moving through a, e, i, o, u |
| FM Growl | sine-on-sine FM at a 1:1 ratio, index rising to 8 |
| FM Metal | FM at a 1:3 ratio, index rising to 6 |
| Wavefold | a sine folded back on itself more and more |
| Resonance | a phase-distortion-style resonant sweep |
| Digital Steps | a sine crushed to fewer samples and fewer levels |
| Organ | drawbars pulled out one by one |
| Comb Sweep | a saw through a comb filter whose teeth sweep across it |
| Odd to Even | square-like odd harmonics giving way to even ones |
| Drive | a sine driven harder and harder into a tanh clipper |
| Spectral Drift | a sequence of random spectra, morphing between them |

Every frame is kept at 11 band limits, one per octave. Each note plays from the band limit that fits under the sample rate's Nyquist frequency, so high notes don't alias. Duller band limits are stored with fewer samples (from 2048 down to 256), which keeps 128 frames to about 46 MB in all. The tables are made once, when the synth starts (each on its own thread), and every instance of the synth shares them.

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
| `Source/Wavetables.*` | Defines the 16 tables and makes their band-limited frames |
| `Source/PluginProcessor.*` | The parameters, the voices (16 at once) and the mix |
| `Source/PluginEditor.*` | The window, the tabs and the Play screen's layout |
| `Source/WaveViewport.*` | The Play screen's pad: drawing, wavefront trails, pointer control |
| `Source/SetupPage.*` | The Setup screen: the table tiles and sliders |
| `Source/StandaloneApp.cpp` | The standalone app, which opens MIDI inputs as they're plugged in |

### Parameters

All of these can be automated from a host:

| Parameter | Range |
| --- | --- |
| Osc 1 Shape, Osc 2 Shape | one of the 16 tables |
| Osc 1 Position, Osc 2 Position | 0 – 1, through the table |
| Osc Mix | 0 (all oscillator 1) – 1 (all oscillator 2) |
| Volume | 0 – 1 |

### Things to tweak

- **How long the ripples last:** `fadeSeconds` in `Trail::update` in `Source/WaveViewport.cpp`. Bigger means longer ripples.
- **The note envelope:** fixed for now, in the `Voice` constructor in `Source/PluginProcessor.cpp`, as attack, decay, sustain and release.
- **The oscillators' colours:** `Look::oscColour` in `Source/WaveViewport.cpp`.
