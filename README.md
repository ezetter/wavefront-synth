# Wavefronts

A four-oscillator wavetable synthesizer, built with [JUCE](https://juce.com), that you play by moving across your trackpad. It comes as a standalone Mac app and a VST3 instrument.

## Playing it

Wavefronts has five screens, switched with the **Play**, **Oscillators**, **Filters**, **Modulation** and **Effects** tabs at the top. The presets are at the top right (see Presets below).

### Play

The pad fills the window above an on-screen keyboard. The wavetables of the oscillators that are switched on are drawn on it, crossing each other:

- **Oscillator 1** lies along the screen. Moving **up and down** on the pad moves it through its table.
- **Oscillator 2** stands upright. Moving **left and right** moves it through its table.
- **Oscillator 3** lies along the screen too, leaning the other way from oscillator 1, and moves **up and down**.
- **Oscillator 4** stands upright too, leaning the other way from oscillator 2, and moves **left and right**.

Oscillators 1 and 2 are on to begin with, 3 and 4 off (switch them on on the Oscillators screen). Oscillators 3 and 4 start at the other end of their tables from 1 and 2, and their pointer starts inverted, so once it's on, as you move, 3 runs opposite 1 and 4 opposite 2.

The pointer starts off, in Init and every factory preset, so the pad moves nothing until you switch it on: right-click an oscillator's **Position** dial on the Oscillators screen and tick **On** in its **Pointer** section (the Play screen says so while it's off for every oscillator that's on). A preset you save with it on has it on when it's chosen, and a preset or project saved before it started off keeps it on as it was.

Once it's on, you don't need to click: each wavefront follows the pointer while it's over the pad, so you can take it right out to the pad's edges. The pointer is one of the things that can move each position: right-click its **Position** dial on the Oscillators screen (or use **Pointer** on the Modulation screen) to set its **Pointer** section, which turns it on or off for that wavefront, makes it move faster or slower, or runs it the other way. Switched on as it starts, at 50%, it works as described here. Oscillators 1 and 3's wavefronts run between the bottom edge and the top, and 2 and 4's between the left edge and the right. To move the pointer without moving them, hold the mouse button down while you move it; they follow the pointer again once you let go and move it. Moving off the pad (onto the keyboard, say) also holds them where they are.

Each oscillator's current wave, its *wavefront*, glows, and the glow brightens while notes sound. As a wavefront moves through its table, it leaves the waves it passes behind it as ripples, which keep the colour the wavefront had when it passed and fade away over a couple of seconds, at the same pace whatever the wavefront does next (sweeping on, turning back or standing still). A wavefront that jumps rather than sweeps (a note starting an LFO or envelope over, a saw wrapping round, a square or S&H stepping, a fast attack) leaves a wake as if it had swept smoothly from where it was to where it is over the last half second: brightest at its new position and fading back towards the old, each ripple in the colour the wavefront would have had there. So a stepping LFO leaves a wake behind each step. Ripples dim with the level too, though less steeply than the wavefront (as the square root of the level), so they still show behind a quiet wavefront. A ripple goes by the level when the wavefront crossed it or the level now, whichever is lower, so an LFO moving a silent oscillator leaves nothing to flash up when a note starts. Each oscillator's colour drifts smoothly as its position changes: each most of the way round the colour wheel through its table. Oscillator 1 runs from cyan through violet, pink and orange to yellow-green, and oscillator 2 from ember through gold, green and cyan to violet. Oscillators 3 and 4, softer, run from where they start at the end of their tables: oscillator 3 from lime through green, aqua and blue to violet, and oscillator 4 from blue through violet, rose and orange to yellow-green. Each wavefront, with its ripples and the line and edge mark showing its position, is as bright as its oscillator's level: full at full level, dimmer as the level comes down, and gone at 0, so an oscillator you can't hear doesn't show. An LFO or envelope on a level brightens and dims its wavefront with it.

Play notes with:

- a **MIDI keyboard**. The standalone app plays from every MIDI input that's plugged in, including ones plugged in while it runs. The VST3 takes its MIDI from its host.
- the **on-screen keyboard**, by clicking its keys.
- your **computer keyboard** (A, W, S, E, D, F, T, G …) while the on-screen keyboard has focus.

However a note's played, its key on the on-screen keyboard shimmers while it's held, cycling through the colours (red, orange, yellow, green, cyan, blue, violet and magenta, each for the same time), each key a little ahead of the one below it. A key starts fast, going round the colours 5 times a second as it's pressed, and slows steadily the longer it's held, until after 4 seconds it goes round once every 2 seconds. Each key slows on its own, and starts fast again when it's played again.

### Oscillators

The four oscillators sit in a grid, 1 and 2 above, 3 and 4 below, each with its tables on the left, its tune under them, and its **On** switch, level, position and granularity on the right, with a button under them for how it follows its sample while its table is one resynthesised from a sample. The volume is at the far right, and **Randomize** at the bottom left gives all four oscillators (on or off) a table chosen at random from every table there is: the built-in ones, and your drawn and sample tables.

- **Position:** where it plays through its table, from 0% (its first frame) to 100% (its last). Moving the pointer over the Play screen's pad turns it too. While an LFO moves the position, the dial sets the middle of its sweep (for a unipolar LFO, where the sweep starts); an envelope moves it up from there. Right-click (or Control-click) it to choose what moves the position. It sits under the level, or beside it when the window's too short.
- **On:** switches the oscillator on or off. Oscillators 1 and 2 start on, 3 and 4 off. An oscillator that's off shows faintly but can still be set up, makes no sound and doesn't show on the Play screen. Switching one on or off while notes play fades it in or out over 10 ms.
- **Wavetables:** each oscillator has a row of category tabs (Classic, Sync, Shaper, FM, Additive, Filtered, Vocal, Digital, Custom, Sample) over a grid of tiles, one for each table in the category shown. Click a tab to see its tables, and a tile to choose that table. A dot marks the tab holding the chosen table.
- **Drawing a wavetable:** the Custom tab holds the tables you've drawn, and ends with a **Draw a table** tile. Click it to open the drawer over the screen:
  - The table is drawn as a few **curves**, each one cycle of a wave, spread evenly through the table: the first at its start, the last at its end. **Curves** sets how many, from 2 to 32 (4 to begin with).
  - Each curve starts as a flat line across the middle of the frame. The two ends of a curve are one point, so the wave joins up as it cycles: drawing at either end moves the other with it.
  - **Draw** chooses how:
    - **Freeform:** drag across the frame to draw. A fast stroke is joined up in straight lines.
    - **Points:** click to place points, and each one is joined to the last. The first click of a line starts it from the curve's left end, unless it's on the curve (within 10 pixels of it; a ring shows when it is), in which case the line starts there and the curve before it stays as it is. A dashed line shows where the next click would join. Double-click, or press Return or Escape, to finish the line; the next click starts a new one. **Lines** (shown in Points mode) chooses **Straight** lines between the points, or **Curved**: a smooth curve through every point, which carries on the way the curve was heading when the line's begun on it. Switching between them redraws the line being placed.
  - **Cmd-Z** undoes, a step at a time: a freeform stroke, a point placed (the line carries on from the point before it), Flatten curve, a change in how many curves there are, or switching a line between Straight and Curved. **Shift-Cmd-Z** redoes. Undo goes back as far as the drawer was opened.
  - The arrows (or the left and right arrow keys) step from curve to curve, and the strip at the bottom shows every curve; click one to draw it. The curves either side of the one you're drawing show faintly behind it. **Flatten curve** puts the one shown back to a flat line.
  - **Done** makes the table, crossfading from each curve to the next through the frames between them, adds it to Custom as Custom 1, Custom 2 and so on, and chooses it for the oscillator whose Draw tile you clicked. **Cancel** (or Escape, when no line of points is being placed) throws the drawing away.

  - **Copying any table:** every table's tile, built-in or drawn, shows **Copy** while the pointer's over it. Copy opens the drawer as *Copy of* that table, with curves taken evenly through it from its first frame to its last, ready to draw on. Each curve is the table's frame with up to 128 harmonics, as many as a curve holds, and the whole copy is scaled down only if it would go past the frame's top or bottom. It starts with the fewest curves whose crossfades come within 10% of every frame of the table: 2 for a table that barely changes, such as Odd → Even, around 20 for one that sweeps, such as Chirp, and 32 for those that change too much for fewer, such as the sync and resonant sweeps. Their waves slide sideways as they go, which crossfading can only roughly follow, so their copies are the roughest (Saw Sync is about 45% off). Until you draw on it, changing **Curves** takes that many afresh from the table. Done keeps it as a new table in Custom and chooses it for the oscillator, leaving the table copied as it was; a drawn table's copy is a new table too, with its curves.
  - **Editing and deleting:** a drawn table's tile also shows **Edit** and **Delete** while the pointer's over it. Edit opens the drawer with its curves (and how many there are) to draw them again; Done changes the table in its place, for every sound that uses it, and notes playing it change as soon as it's done. Delete asks first, then frees the slot for the next table drawn. An oscillator playing a deleted table changes to Basic Shapes.

  There's room for 16 drawn tables. They're kept in `~/Library/Application Support/Wavefronts/CustomTables.xml`, so every sound and every instance of the synth can use them.

  A sound (or a host's project) also saves the curves of any drawn table its oscillators play, so it brings them with it. Loaded where its slot is empty, the table goes back in that slot. Where the slot holds the same curves, nothing changes. Where it's since been drawn over (or deleted and used again), the table comes back in the slot that already has the same curves, or else in the first free one, and the sound plays it from there; so a sound keeps the table it was saved with even after you've edited it. If every slot's taken, the sound plays whatever's in its old slot.
- **Making a wavetable from a sample:** the Sample tab holds tables made from sound files, and ends with a **Load a sample** tile. Click it to choose a file (WAV, AIFF, FLAC, Ogg, MP3, M4A or CAF; you can also drop one on the loader). The loader shows the whole sample, mixed to mono:
  - **Start** and **End** set the stretch the table's made from, in seconds, starting as the whole sample. Drag either marker over the sample (or click near one), type a time in its box, or double-click the sample to take all of it again.
  - **Resynthesis** and **Cycles** choose how the table's made from that stretch. Resynthesis, which the loader starts on, makes the table that comes closest to the sample itself, and keeps how the sample went through it, so that sweeping through the table plays the sample back. Cycles takes a few single cycles from the stretch, for a table to sweep through like any other, as the loader always has. A new table starts the way the last one was made.
  - **Resynthesis** follows the sample from cycle to cycle and works out all 256 of the table's waveforms together, as the ones whose crossfades, played back in step with the sample, come nearest to it. Beside them it keeps where the sample was in the table, how loud it was and what pitch it was at, moment by moment, and whatever the waveforms can't hold, as noise.
    - **A sound with a pitch** is followed through every cycle, however its pitch drifts, wavers or glides, and its loudness is divided out, so the waveforms hold its tone alone. How much of it they keep goes by how many cycles the stretch has. With up to about 85 (0.4 seconds at 220 Hz, a second and a half at 55 Hz), each cycle has a waveform to itself, and the sample plays back all but exactly, up to 20 kHz. With more, every cycle can still be kept, several to a waveform, which stays exact for up to 2 seconds or so; past that the waveforms can no longer hold the highest frequencies, and those are kept as noise. With a great many (a sound of more than about 6 seconds, or a shorter one that comes out closer this way), each waveform stands for the cycles around it instead: the waveforms are placed closer together where the tone changes fastest, each harmonic is brought back up to the strength it had, and the hiss and breath between the harmonics are kept as noise.
    - **A sound with no pitch to follow** (a drum, a noise, most speech) is cut into slices instead. Up to about 2 seconds, each slice is as long as a waveform has points, so a note of its own key plays the sample's own points back, all but exactly. A longer sound has longer slices, so its waveforms hold only its lower frequencies (up to 7 kHz for 6 seconds of sound, and 700 Hz for a minute), and what's above is kept as noise.
    - **Cut by** chooses between them. **Auto** goes by the pitch if it finds one, unless there are too many cycles to keep each and slices come out closer. **Pitch** goes by the pitch whenever it finds one. **Slices** always cuts slices, which can suit a sound whose pitch is found but means little, such as a drum's.
    - **Key** is the key that plays the table as the sample was: the one nearest the sample's pitch, or C3 for slices, shown dimmed. Type another to choose it yourself, as a name (*A2*, *c#3*, *Eb1*) or a MIDI note number, and clear the box to go back to the one found.
    - The line under the controls says what was found and how much of it is kept, such as *Pitch D2 +9 cents (147.6 Hz): all 61 cycles kept, so it plays back all but exactly as it was*, and then how close the table, swept through in the sample's own time, comes to the sample, as a percentage. That's how alike the two are in loudness, in each band of frequency a third of an octave wide, at each moment, which is nearer to how alike they sound than comparing them sample by sample would be: noise made afresh counts as the same noise.
    - **Play sample** and **Play table** play the stretch, and the table swept through in the sample's own time on its own key, through the synth's output (past the effects), to compare them by ear. Click again to stop.
    - It takes a stretch of up to a minute, and keeps nothing above 20 kHz. Working out the table takes a few hundredths of a second for a short sound, and a few seconds for a minute's.
  - **Cycles** takes single cycles evenly through the stretch:
    - **Waveforms** sets how many, from 1 to 256 (32 to begin with): the first starts at Start and the last ends at End. A tick above the sample marks each one.
    - To find a cycle it needs the sound's pitch, which shows under the controls (named as the keyboard names notes, middle C being C3, with its frequency). It's found where the sound repeats best, first over the whole stretch, which settles the octave, then at each waveform's own place, so a pitch that drifts or wavers is followed. Each cycle is resampled to the same length, keeping up to 511 harmonics, and turned so its fundamental starts at the same point as every other's, so neighbouring cycles crossfade without cancelling out. A sound with no steady pitch (noise, a drum) says so, and is cut into slices about 23 ms long instead.
    - Each waveform is scaled to the same peak, as every table's frames are, so a sample fading in or out plays at one level through the table; shape the loudness with an envelope.
  - The table shows below, as it will play. One made from cycles crossfades from each waveform to the next, so 256 waveforms fill the table frame for frame, and fewer morph between them. A resynthesised one always has all 256, fitted to the whole stretch.
  - **Name** is what the table's called on its tile and wherever it's shown. It starts as the file's name; type another (up to 40 characters) to change it. Left empty, the table goes by its slot, Sample 1, Sample 2 and so on.
  - **Make table** adds it to Sample by that name and chooses it for the oscillator. A new resynthesised table starts out following its sample (see *Playing a resynthesised table* below). **Cancel** (or Escape) leaves everything as it was.

  A sample table's tile shows **Edit**, **Copy** and **Delete** while the pointer's over it. Edit opens the loader on the same file and stretch, made the same way (with its number of waveforms, or how it's cut and its key), to change them; Make table changes it in its place, and leaves how the oscillators follow it as it's set. A table made before there was resynthesis is one of cycles: to resynthesise it, Edit it, choose Resynthesis and Make table. Its name stays unless you change it, even if you choose another file. If the file has moved, it says so: choosing it (or another) makes the table afresh, or you can just type a new name and Make table renames it. Copy opens the drawer with curves taken through it, as for any table. There's room for 16 sample tables, kept (the waveforms themselves and, for a resynthesised one, how the sample played; not the file) in `~/Library/Application Support/Wavefronts/SampleTables.xml`, and a sound or preset playing one saves all of that too, so it brings the table with it as it does a drawn one. A table of cycles adds up to about 350 KB to such a sound, and a resynthesised one from 360 to 550 KB, more the longer its sample.
- **Playing a resynthesised table:** it plays like any other table: nothing moves through it by itself, a note holds wherever the oscillator's position stands for as long as its key's held, and the pad and whatever else moves the position (an LFO, an envelope, velocity, a MIDI controller) move through it at their own pace and in their own direction. What's different is that the position is a place through the sample, from its start at one end of the table to its end at the other, and each place plays as the sample was there: as loud, at the sample's pitch as it drifted and wavered about the note's, with its noise. So the way through the table is yours:
  - **To hear the sample as it was**, sweep the whole table steadily in the sample's own time: a **Saw** LFO with **Retrigger** on, moving the position at 100% with its Position dial at 50%, at one cycle for the sample's length (the oscillator's sample settings, below, give the rate). On the table's key that's the sample all but exactly; on any other, the same sound at that key's pitch, taking as long. While the key's held, it plays again each time the LFO comes round.
  - A slower or faster LFO stretches or squeezes it without changing its pitch. A **Ramp** plays it backwards, a triangle forwards then back, a sine eases in and out of each end, an envelope goes through part of it once and rests, and the pad scrubs through it by hand. Held still, it holds that moment of the sample.
  - A sound cut into slices is read backwards within each slice too when the position's going back, so it really is the sample backwards. Its slices only join up into the sample at the sample's own pace and on its own key; at any other pace or key it's a wavetable made of the sample's moments, as any table is.
  - A note following its sample takes its loudness from the sample in place of the usual shape of a note, so the sample's own attack is the note's when a sweep starts from its beginning. Once its key's let go it fades out over the oscillator's release, as any note does. Granularity steps it from waveform to waveform as ever, and the oscillator's level, tune, filters and effects work as ever.

  The button under the oscillator's granularity (*Follows its sample*, or *Sample: tone only*) opens its sample settings:
  - **Follow the sample** switches the sample's loudness, pitch and noise off and on. Off, the table plays its waveforms alone, all as loud as each other and steady in pitch, with a note's usual shape.
  - **Pitch motion** sets how much of the sample's own movement in pitch each note follows: at 100%, all of it, its vibrato and glides and drift; at 0%, none, so the note holds steady on its key.
  - **Noise** sets how much of the sample's noise is mixed in, from none to twice as much (100% is as it was). It's made afresh for every note, so it never repeats.
  - Under them it says how long the sample lasts and what LFO rate sweeps the table in that time.

  These settings are the oscillator's, saved with the sound, and they apply to whichever resynthesised table it plays; any other table takes no notice of them. A host can automate them, but they aren't among the controls an LFO or envelope can move.
- **Importing another synth's wavetable:** the Sample tab's last tile, **Import a wavetable**, reads a wavetable file made for another synth (Pigments, Serum, Vital, Surge and the like: WAV, AIFF or FLAC) into a sample slot as it was made, frame by frame, rather than resynthesising it as a sound. Pigments' own are in `/Library/Arturia/Samples/Pigments`. Such a file is single cycles one after another, all the same length: Serum's and Surge's files say how long, and any other is taken to have 2048 samples to a cycle (the usual length), or failing that 1024, 4096, 512 or 256, whichever divides it evenly. Each cycle keeps its harmonics, up to 511 (all but the very top of a 2048-sample cycle's), and their phases, so its waveform looks and sounds as it did. It keeps up to 256 cycles, as many as a table has frames, so a Pigments wavetable (256 frames) comes in whole, frame for frame; a file with more keeps 256 spread evenly from its first to its last, and the table crossfades from each to the next. The table's named after the file, and is kept and saved with a sound like any other sample table; it has Copy and Delete but no Edit, as it isn't a sample to open in the loader.
- **Osc 1–4 Level:** set how loud each oscillator is, independently. Turn one down to hear the other alone.
- **Osc 1–4 Granularity:** set how each oscillator moves through its table. At the slider's far right, **Smooth** crossfades between neighbouring frames, so a sweep morphs smoothly. Anywhere from **8** to **128**, the table is split into that many even steps, each playing one frame alone with no crossfade, so a sweep jumps from wave to wave as it reaches each step. The steps are spread from the table's first frame to its last, so 8 steps play 8 of its 128 frames and 128 plays every one. The jumps happen the moment the position reaches a step, so fast sweeps over few steps can click, which is part of the sound. The Play screen's wavefronts jump with them. Double-click the slider to put it back to Smooth.
- **Osc 1–4 Tune:** tune each oscillator, as in EZ Synth, with the slider under its tables, anywhere from two octaves below the note to two octaves above. The longer tick in the middle is in tune. Ticks mark each semitone, and the major and perfect intervals are marked either way, 2 to 15: a major 2nd, 3rd, 6th and 7th, a perfect 4th and 5th, and the octave, then the same an octave further, the 9th to the 14th, and two octaves, the 15th. Zoomed out, only the 5ths and octaves (5, 8, 12 and 15) are numbered, as there isn't room for every number. On a whole semitone the figure names the interval, such as *+7 st · perfect 5th* or *−7 st · perfect 5th below*, and its tick lights up. Dragging snaps to the nearest whole semitone once you're within a few pixels of it, so the intervals are easy to land on; hold Option while dragging to tune without snapping. Double-click the slider to put it back in tune. Each oscillator plays at its own pitch, so tuning one leaves the others where they are.
  - **Zoom:** the small slider beside the figure shows less of the scale, for small tunings: drag it right to zoom in, from two octaves either side down to a semitone either side, and double-click it to zoom right out. The figure beside it says how far either side the scale reaches. Zoomed in, the scale shows the part around the whole semitone nearest the tune, so from in tune it shows a semitone either side of the note, and from a 5th up, a semitone either side of the 5th. Faint ticks mark tenths, quarters or halves of a semitone, whichever fit. The scale stays put while you drag the tune, and follows the tune when it's set from elsewhere, such as by a preset. Zooming never changes the tune. Each oscillator has its own zoom, saved with the sound.
  - **Moving the tune:** right-click (or Control-click) the slider to have an LFO, for vibrato, an envelope, to sweep the pitch with each note, velocity or a MIDI controller move it. Each note follows its own envelope and velocity. The zoom sets how far they move it: at their full range, across as much of the scale as the slider shows. Zoomed right out, an LFO at 100% swings the tune two octaves either side; zoomed right in, a semitone either side, so a range of 10% is a gentle vibrato of a tenth of a semitone. While something moves it, a line in its colour runs along the slider from where the tune's set to where it's been moved to, and the figure follows it, naming what moves it.
- **Volume:** sets the output level.

### Filters

Five filters, of the kinds EZ Synth has, sit along the bottom of the screen. Each one plays on every note, before the levels and effects. A filter that's on cuts the sound in turn after the one before it, so several together shape it further.

- **On** switches a filter in. It starts switched off, and an off filter shows faintly but keeps its settings.
- **Type** is the row of four pictures, each showing what its type lets through, low frequencies at the left:
  - **Low pass** lets the lows through and cuts above its **Cutoff**. **Resonance** lifts the frequencies around the cutoff, from none to a ringing peak.
  - **Mid pass** lets a band through around its **Cutoff**. **Width** sets how wide the band is, in octaves.
  - **High pass** lets the highs through and cuts below its **Cutoff**, with **Resonance** as for a low pass.
  - **Notch** cuts a band around its **Cutoff** and lets everything else through. **Q** sets how narrow the band is, and **Depth** how deeply it cuts, up to 60 dB.
- **Osc 1** to **Osc 4**, under *Through it*, choose which oscillators go through the filter. Turn one off to keep that oscillator out of the filter.

Only the dials a filter's type uses show. Each filter cuts at 12 dB an octave.

The graph above the filters shows what they do together: how loud each frequency comes through all the filters that are on. Frequency runs from 20 Hz at the left to 20 kHz at the right, and loudness from +24 dB down to −48 dB.

- Each filter's own response shows faintly in its colour, with its number on the curve at its cutoff.
- Where the curve falls 3 dB below the unfiltered level (the filters' cutoff, all together), it's marked with a dashed line and the frequency.
- If the oscillators that are on go through different filters, each gets its own curve, in that oscillator's colour.
- When an LFO, envelope, velocity or MIDI controller moves a filter's dials, the curve moves with them. It follows the newest note, or the controls alone between notes.

The filters' dials can be moved from the Modulation screen like any others: right-click a filter's dial to open its editor, or use **Add a modulation** at the foot of a panel's list, which has a **Filters** section with a submenu for each filter.

### Effects

The sound goes through three effects in turn: chorus, then delay, then reverb. Each oscillator goes through its own chain of them, so you can, say, keep oscillator 1 dry while oscillator 2 sits deep in the reverb. Each has an **On** switch; an effect that's switched off shows faintly, and its settings are kept for when it's switched back on.

- **Chorus** thickens the sound with slowly swept copies of it. **Rate** sets how fast they sweep, **Depth** how far, **Delay** how far behind the sound they sit, and **Feedback** how much of them is fed back in.
- **Delay** repeats the sound, each repeat quieter than the last. **Time** sets the gap in milliseconds; with **Sync to tempo** on, **Note** sets it as a note length at the tempo instead (the host's, or 120 BPM in the standalone app). **Feedback** sets how slowly the repeats die away.
- **Reverb** puts a room around the sound. **Pre-delay** sets the gap before the room answers, **Size** the room's size, and **Decay** how long it rings. The **Room** menu sets all three at once to one of six rooms, from Metal Tank to Cathedral; it shows *Custom* once you turn them away from every room.

Each effect has a master **Mix** dial at its panel's right, in the effect's colour, then four more, **Osc 1 Mix** to **Osc 4 Mix**, in the oscillators' colours. The master sets how much of the effected sound you hear overall, and each oscillator's mix is a share of it: with the master at 50% and an oscillator at 50%, that oscillator gets 25%. The masters start at 50% and the oscillators at 100%, so to begin with every oscillator gets half. Turn the master down to bring the effect down for all of them at once, and an oscillator's own mix down to keep it drier than the rest. A sound saved before there were masters opens with them at 100%, so it sounds as it did. The other dials are shared by all the oscillators.

Drag a dial up and down to turn it, and double-click it to reset it.

### Modulation

Eight LFOs, eight envelopes, how hard each note's played (its velocity) and the controls on a MIDI controller can move the synth's controls: every dial on the Oscillators, Filters and Effects screens, each oscillator's position through its table, and the LFOs' own rates. Their settings follow EZ Wavetable's, and giving them something to move follows EZ Synth.

The screen has a card for each in two rows across the top: LFO 1 to 8, then Velocity and MIDI, and under them Env 1 to 8, each under the LFO of the same number, then Pointer. Each card has a small live picture and how many controls it moves. A sound saved when there were five of each loads with its envelopes, velocity and MIDI moving what they did. Click a card to open its panel below, with a large picture (a dot shows where it's got to), its settings, and the list of what it moves.

- **An LFO** swings what it moves either side of where it's set, all the time. On an oscillator's position it swings about where the Position dial is set: with the dial at 50%, at 100% range it sweeps the whole table, bottom to top (or left to right), and at 50% the middle half. Unipolar, it sweeps up from the dial: at 0% and 50% range, the bottom half. The pointer moves the dial, and so the sweep (see below).
  - **Wave:** Sine, Triangle, Saw, Ramp, Square, S&H (a new random level each cycle), or Random (a smooth glide to a new random level each cycle).
  - **Rate:** 0.02 to 200 Hz. Fast enough to reach audio rates, where an LFO on a tune, level, position or filter stops sounding like a sweep and starts adding new tones of its own, as FM and AM do. The effects' dials follow an LFO only once per block of audio, so a fast LFO on them steps rather than sweeps.
  - **Retrigger:** starts the wave again from the beginning with each note.
  - **Unipolar:** moves controls one way from where they're set, rather than either side.
  - **Phase:** 0° to 359° (0 to start with). Shifts the wave along, for everything it moves: where in its wave each cycle starts, so it starts there when Retrigger starts it again with a note, or Start on Play with the host. A triangle starts in the middle, rising; at 270° it starts at its bottom, so a retriggered triangle on a position sweeps up from the bottom of the table with each note (unipolar, or about the middle bipolar), and at 90° from the top. The picture shows the wave from where it starts. A control's own **Phase**, in its editor, shifts it further for that control alone.
  - **Amplitude:** 1% to 100% (100% to start with). How much of its whole swing the wave takes, for everything it moves at once, as a range does for one control. At 90%, a bipolar wave runs from -0.9 to 0.9 rather than -1 to 1, and a unipolar one from 0 to 0.9.
  - **Centre** (bipolar): -100% to 100% (0 to start with). Moves the wave's middle through the room the amplitude leaves, so it never goes past 1 or -1: at 100% its top is at 1, at -100% its bottom is at -1. At 90% amplitude, the wave runs from -0.8 to 1 at 100%, and from -1 to 0.8 at -100%; its middle moves from -0.1 to 0.1. At 100% amplitude there's no room, and it does nothing.
  - **Base** (unipolar, in the Centre dial's place): 0 to 100% (0 to start with). Raises the wave's bottom through the room the amplitude leaves, so its top never goes past 1: at 90% amplitude, from 0–0.9 at 0 to 0.1–1 at 100%.

  The picture shows the wave as these set it.
  - **Sync:** runs it at the host's tempo, as in EZ Synth. The **Rate** dial then sets how many cycles it runs a beat instead of hertz, snapping to 1/16, 1/8, 1/6, 1/4, 1/3, 1/2, 1, 2, 3, 4, 6 or 8 per beat (1 to start with). At 1 per beat a cycle lasts a quarter note in 4/4; at 1/4, a whole bar. The tempo it follows is shown beside the switch. With no host tempo, as in the standalone app, it follows 120 BPM, shown as *120 BPM, no host tempo*. When the tempo changes, it carries on from where it is in its cycle rather than jumping. Its rate in hertz is kept for when Sync is turned off again.
  - **Start on Play** (on to start with): starts it when your host starts playing, as in EZ Synth. Synced, it lines up with the bar, as if it had run from the song's start, so at 1/4 per beat each cycle starts on a bar wherever you start from; not synced, it starts from the beginning of its cycle. Only starting counts: while the host plays on, looping back or jumping leaves it running smoothly, so a loop doesn't restart it mid-cycle. Turned off, the LFO runs on regardless of the host. The standalone app has no host to start, so there it does nothing.
  - **Moving its rate:** another LFO, an envelope, velocity or a MIDI controller can speed it up and slow it down. Right-click (or Control-click) the Rate dial, or choose *LFO 1 Rate* and the rest under **LFOs** in **Add a modulation**. The rate moves along the dial's travel, evenly through the octaves: at 100% range, the whole way from 0.02 to 200 Hz, so small ranges go a long way (an envelope at 25% holding at 70% runs it five times as fast). Synced, it speeds up and slows down from its cycles a beat by the same amount, so it drifts off the beat while it's moved. Like the effects, it follows the newest note's envelope and velocity. No loops: an LFO can't move its own rate, nor the rate of an LFO that moves its rate, however many LFOs round (LFO 1 moving LFO 2's rate, and LFO 2 LFO 3's, LFO 3 can't move LFO 1's). Those choices are greyed out in the menus, marked *its own rate* or *would loop back*, and a sound with a loop in it loads without the assignment that closes it.
  - **Moving its phase:** another LFO (or an envelope, velocity or a MIDI controller) can shift its wave along as it runs. Right-click (or Control-click) the Phase dial, or choose *LFO 1 Phase* and the rest under **LFOs** in **Add a modulation**. The shift is added to the Phase dial's and goes round past either end, a bipolar LFO at 100% range swinging it a whole cycle from end to end (half a cycle either way). A stepped LFO (Square, S&H) moving it makes the wave jump to another place in its cycle at each step: a square at 50% jumps it half a cycle, to the other side of its wave. A smooth one speeds it up and slows it down: a saw adds a cycle for each of its own, so a saw at 2 Hz at 100% runs a 0.5 Hz LFO at 2.5 cycles a second, and inverted at -1.5, backwards. The picture's dot follows the wave as it's moved, and the dial's ring shows how far. The same no-loops rule holds across rates and phases together: an LFO can't move its own phase, nor the phase or rate of an LFO moving it, through either. When this (or anything else, such as a square or S&H LFO, or a coarse Granularity) makes an oscillator's position jump, the oscillator crossfades from where it was to where it jumped over 4 ms, at the same place through its cycle, so the jump doesn't click; anything moving less than 2% of the table from one sample to the next (any smooth sweep) is played as it is. An oscillator following its table's sample does the same when its place through the sample jumps by more than 2%: the sound as it was (its place in the table, its loudness there, and its own place through its cycle) carries on and fades out over 4 ms as the new one fades in, which also smooths a slice of an unpitched sound starting afresh where it leaps to.
- **An envelope** runs separately for every note. It moves what it moves one way from where it's set: up over its **Attack** (1 ms to 10 s), down over its **Decay** (5 ms to 10 s) to its **Sustain** level while the note's key is held, and back over its **Release** (5 ms to 10 s) once it's let go.
  - **Attack Curve**, **Decay Curve** and **Release Curve** bend the attack, the decay and the release, each beside its stage's dial: turned left, convex (bowed out above a straight line, so an attack rises quickly then eases into the top, and a decay or release holds up then falls away), straight at the middle (**Linear**), turned right, concave (bowed in below it, so an attack starts slowly then shoots up, and a decay or release drops quickly then eases into the sustain, or to nothing). Either way the stage takes its set time. Their rings light from the middle, and the picture above draws the curves. They start as the envelopes always ran: the attack a little convex (Convex 15%), the decay and release concave (Concave 50%), so sounds saved before they were added sound as they did.
- **Velocity** leaves what it moves where it's set for the hardest notes, and moves it further (down, or up when inverted) the softer a note's played: at 100% range, a note played at nothing would move it the control's whole travel. Its panel shows the newest note's velocity. Velocity changes nothing unless it's given something to move: to have softer notes play more quietly, give it the volume or an oscillator's level.
- **MIDI** moves what it moves from where it's set as a controller (a knob, slider, pedal or the mod wheel) is turned up: at 100% range, the controller at the top moves it the control's whole travel. Each control chooses its own controller, so different knobs can move different controls. The controller's moves are smoothed over about 20 ms so they don't click. Its panel shows a bar for each controller in use.
- **Pointer** is the pointer moving across the Play screen's pad, which moves only the oscillators' positions: up and down Osc 1's and Osc 3's, left and right Osc 2's and Osc 4's. Its panel shows the pad with where the pointer was last, and lists the positions it moves with their range and polarity. Click one to open that position's editor (its **Pointer** section; see below), take it out with its cross to have the pointer leave it alone, or put it back with **Add a modulation**.

The LFOs run once for the whole synth, so every note moves together with them. The envelopes run per note:

- **Each note's own controls** are the oscillators' positions, their levels and the volume. These follow that note's own envelope. In a chord played one note at a time, each note sweeps through its table from its own start, and a note whose envelope has closed stays closed when you play another.
- **The effects** are shared by every note, so an envelope on an effect's dial follows the newest note's envelope. That restarts its attack from nothing with each note played, even one played as the note before is let go or while it's still held, and lets go when that note is let go.
- **How long a note lasts:** an envelope on an oscillator's level or the volume also sets this. Once the key is let go, that oscillator fades out over the envelope's release (the longest, if two are on it), rather than the usual third of a second. An oscillator with no envelope on its loudness keeps the usual fade.

Velocity works the same way: each note's own controls follow that note's velocity, and the effects follow the newest note's. MIDI controllers, like the LFOs, move every note together.

The Modulation screen's picture, the rings on the dials and the wavefronts on the Play screen follow the newest note, so an envelope's sweep starts again with every note.

**Giving one something to move.** Right-click (or Control-click) a dial to open its editor. To move an oscillator's position through its table, right-click its **Position** dial on the Oscillators screen. You can also use **Add a modulation** at the foot of a panel's list. In the editor:

The editor has a section for each kind of source, as EZ Synth's does, and they can all move the control at once: what each moves it by adds up. Each section has its own **Range** (how far it moves the control, as a share of the control's travel) and **Polarity** (**Normal** raises the control as the source rises; **Inverted** lowers it).

- **LFO / Env** chooses one LFO or envelope (or None): a control has one of these at a time, and choosing another takes its place. An LFO at 100% swings it half its travel either side of where it's set; an envelope at 100% moves it the whole way at its peak. **Phase** (for an LFO) shifts its wave for this control alone, so two controls on one LFO can move out of step. For an envelope, **Base** takes Phase's place: where its attack starts, from 0% (the start of the control's travel, the start of the table for a position) to 100% (its end). It's the control's own setting, so moving Base turns the control's dial (an oscillator's Position dial) and turning the dial moves Base.
- **Velocity**, turned **On**, moves it by how hard each note's played (see above), on top of any LFO or envelope.
- **MIDI**, turned **On**, moves it by a MIDI controller, chosen by number. Or press **Learn** and move a knob, slider or pedal on your MIDI controller: the first one moved is chosen and turned on, leaving the LFO or envelope and velocity as they are. Press Learn again, or close the editor, to stop waiting.
- **Pointer** (only for an oscillator's position): moving across the Play screen's pad, up and down for Osc 1 and 3, left and right for Osc 2 and 4. It's off to start with (in Init and every factory preset), at 50% once it's switched on, inverted for Osc 3 and 4. It sets where the position is set, turning the Position dial (as moving it by hand always has), and an LFO or envelope moves it from there, so with the pointer three quarters up the pad at 50%, a bipolar LFO's sweep is centred three quarters up the table. Across the pad it sweeps the position through twice its range about the middle of the table: at **50%** the wavefront follows the pointer from edge to edge; at **100%** it moves twice as fast and bounces off the table's ends; below 50% it covers less of the table about the middle (at 0, it stays in the middle). **Inverted** runs it the other way, and turning it off leaves the position alone, to its own control and whatever else moves it. These settings are saved with the sound.

On the Modulation screen, **Add a modulation** adds a control to the chosen card's list in the same way: an LFO or envelope takes the place of any other on that control, while Velocity and MIDI are added alongside what's already there.

A dial that's being moved shows a ring, in the colour of what moves it (blue for an LFO, green for an envelope, peach for velocity, lilac for MIDI; the LFO or envelope's when there's more than one), from where it's set to where it's been moved to, with the names of what moves it (such as *LFO 1 + Vel + CC 1*) under it. A moved table's chosen tile carries the same name as a badge. In a panel's list, click a control to open its editor, or its cross to stop moving it.

**Moving a wavefront by hand and by LFO at once.** With an LFO or envelope on an oscillator's position, the pad still works (with the pointer switched on for it): the pad sets where the position is set, turning its Position dial, and an LFO swings about it (or up from it when unipolar) as an envelope moves it up from it. The two add up, so moving the pointer the same way the LFO is moving speeds the wavefront up. Moving against it slows it down, or turns it back if you move fast enough. Taken past either end of its table, the wavefront bounces back off the edge rather than sticking there. The Play screen draws the wavefront where it's playing, so it no longer sits right under the pointer.

### Presets

Presets work as they do in EZ Synth. Their controls are at the top right of the window, in the header beside the tabs.

- **Save as Preset** saves the whole sound as a preset: each oscillator's table, position, level, granularity, tune and zoom, whether it's on and how it follows a sample, the filters, the effects, the volume, the LFOs' and envelopes' settings, and what the LFOs, envelopes, velocity and MIDI controllers move. A sound playing a drawn table saves that table's curves too, and one playing a sample table its waveforms (with how the sample played, if it was resynthesised), so it brings them with it, as a sound saved in a host's project does. It asks for the preset's name, its category and a label of your own, suggesting the current preset's, so saving again over it is quick. The label is shown after the name in the menu, **Custom** if you leave it out. It asks first before replacing a different preset of yours with the same name.
- **The preset's name** opens a menu of the presets, to load one: **Init**, the sound Wavefronts starts with, then a submenu for each category, **Bass**, **Keys**, **Leads**, **Pads**, **Plucks**, **Sweeps**, **Textures** and **Other**, holding its factory presets and your own, together by name. Each has its label after its name, as in *Glass Keys (Factory)*. The category of the preset loaded is ticked. The menu can also open a preset file from anywhere, and show the presets folder in Finder.
- **Categories.** Every factory preset is in one. Your own go in **Other** unless you choose another when saving, except that a copy of a factory preset is saved in its category. To move a preset of yours to another category, save it again and choose one. The category is kept in the preset's file, as its `presetCategory`.
- **Find a preset** with the magnifying glass, just after the left arrow. A panel drops down over the window, listing every preset, factory and your own, with its name, category and label. Type in the search box and the list narrows as you type, to the presets with every word you've typed somewhere in their name, category or label, whatever its case. Under it, click a category's chip, or a label's, to list only presets with it; choose several and a preset with any of the categories chosen, and any of the labels chosen, is listed. **Favorites**, beside the search box, lists only your favorites, which have a yellow star before their names. **Clear** lets go of them all, and of what's typed. Click a column's heading, **Name**, **Category** or **Label**, to sort the list by it, and again to turn it round. Click a preset, or step to it with the arrow keys, to load it; the panel stays open so you can play it and try another. Return in the search box loads the first preset listed. Escape, the cross, or the magnifying glass again closes it.
- **Favorite a preset** with the star between the preset's name and the right arrow. Click it to star the preset loaded, and it turns solid yellow; click it again to unstar it. On Init, or a sound that isn't a preset, the star is dimmed. Favorites are kept in `~/Documents/Wavefronts/Favorites.txt`, a line for each, so the app and the plugin share them.
- **The arrows** either side of the name step back and forth through the presets as the menu lists them, category by category, and by name in each, round again from the end.
- **A dot after the name** means the sound has changed since the preset was loaded or saved: any control, including moving a wavefront on the pad, or what moves one. An LFO or envelope moving a control doesn't count, as that's the sound playing. A sound saved before there were presets shows as *Init* with a dot.
- Presets are kept in `~/Documents/Wavefronts/Presets`, as `.wavefronts` files. They're readable XML, so they can be copied, shared or renamed in Finder; a preset is named after its file.

A host's project, and the standalone app between runs, keep which preset the sound is and whether it's been changed.

#### Factory presets

Wavefronts comes with 31 presets, built into the app and the plugin, four or five in each category. Each is a recipe of changes to Init, in `Source/FactoryPresets.cpp`. In every one, velocity moves the volume at half range, so softer notes play more quietly. The ones marked * are new; the rest were reworked to use what's been added since:

- **Bass:** Acid Wave (harder notes open the filter; the sub, an octave down, kept out of the filter and the delay), FM Growl (a growl synced at two cycles a beat), Sub Drive (the mod wheel drives it harder and opens the filter), Wobble Down* (an envelope on the LFO's rate: the wobble starts fast and settles to once a beat), Zap Bass* (an envelope on the tune drops each note an octave into place)
- **Keys:** Bell Tines (an octave-and-a-fifth partial that rings out only on harder notes), Drawbar Organ (the mod wheel speeds the chorus up, like a rotating speaker), Glass Keys (brighter the harder it's played), Tremolo Tines* (an electric piano with a tremolo in time with the tempo)
- **Leads:** Hyper Stack* (all four oscillators: three saws detuned a tenth of a semitone apart and one an octave down, kept out of the chorus), Square Pulse (the pulse width swinging in the table's lower part only, by the LFO's amplitude and centre), Sync Scream (a gentle vibrato, and a dotted-eighth delay), Vowel Lead (each note starts on the first vowel, by the LFO's phase), Wheel Vibrato* (the mod wheel speeds the vibrato up, and a slow LFO makes its speed wander)
- **Pads:** Choir Pad, Spectral Drift Pad (a slow LFO moving the drift's speed), Tidal Pad* (two tables sweeping opposite ways, a bar each way, lined up with the bar as the host plays), Warm Strings (three detuned oscillators, the mod wheel opening the filter)
- **Plucks:** Digital Pluck, Plucked Harp, Resonant Pluck, Rising Pluck* (each note sweeps up through its table from the bottom and back in a beat: a retriggered triangle shifted to start at its bottom)
- **Sweeps:** Accelerando* (the sweep speeds up the longer a note's held, with a mid-pass band wandering), Bar Sweep* (a sweep up the table each bar from the bar's start, the filter pulsing four times a beat in its upper reaches), Formant Sweep, Harmonic Rise, Phaser Wash
- **Textures:** Dark Drone (four oscillators, a fifth and an octave apart), Glitch Chatter* (stepped tables jumping at a rate that itself jumps, one S&H LFO setting the other's speed), Granular Steps, Metal Rain (stepping through its table four times a beat)

The synced LFOs and delays follow the host's tempo, or 120 BPM in the standalone app. On an LFO on a position, the pointer, once it's switched on, shifts the sweep (see Modulation), so moving across the Play screen's pad changes those sounds as you play.

Most shape each note's loudness with an envelope on the volume, so turning the Volume dial on them sets where the envelope starts from rather than how loud the note is.

## The wavetables

Each table holds 256 single-cycle frames that morph from one end to the other, as many as Pigments' tables, so an imported one keeps every frame and a table that changes sharply from frame to frame (a hard-sync sweep, say) moves in finer steps. Moving through a table's position crossfades smoothly between neighbouring frames, unless the oscillator's granularity is set to a number of steps (see Oscillators above).

There are 83 built-in tables in 8 categories, up to 16 drawn ones in Custom, and up to 16 made from samples in Sample (see *Making a wavetable from a sample* above; one resynthesised from a sample also keeps how the sample played, so that each place in it can play as the sample did there). Most come from EZ Wavetable; the six marked ★ are Wavefronts' own.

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

Every frame is kept at 11 band limits, one per octave. Each note plays from the band limit that fits under the sample rate's Nyquist frequency, so high notes don't alias. Duller band limits are stored with fewer samples (from 2048 down to 256), so a table takes about 6 MB. A table is made the first time it's chosen (in about 20 ms, spread across the processor's cores) and kept from then on; every instance of the synth shares them. Until a newly chosen table is ready, the one before it keeps playing. The Oscillators screen's tiles show quick, rough previews, made all at once when it first opens. A table resynthesised from a sample is read a little differently: along a smooth curve through four of a waveform's points rather than straight between two, which keeps the high harmonics a sample can be full of where they belong, and at the brightest band limit whenever everything its waveforms hold fits under Nyquist, so its own key plays all the sample had.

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
| `Source/Wavetables.*` | Defines the 83 built-in tables and their categories, makes their band-limited frames, makes, keeps and loads the drawn ones and those made from samples (with how the sample played, for a resynthesised one), reads a table for a note, and takes curves through any table to copy it |
| `Source/PluginProcessor.*` | The parameters, saving and loading presets, the voices (16 at once, each with its own five filters, and playing each place in a resynthesised table as its sample was there), playing a sound through the output for the sample loader, the levels and an effects chain for each oscillator |
| `Source/Chorus.*`, `Source/Delay.*`, `Source/Reverb.*` | The effects, from EZ Synth |
| `Source/PluginEditor.*` | The window, the tabs, the presets' place in the header and the Play screen's layout |
| `Source/PresetBar.*`, `Source/PresetSearch.*`, `Source/Favorites.*` | The presets' controls, the panel for finding one, and the favorites, from EZ Synth |
| `Source/FactoryPresets.*` | The factory presets' recipes |
| `Source/WaveViewport.*` | The Play screen's pad: drawing, wavefront trails, pointer control |
| `Source/OscillatorsPage.*` | The Oscillators screen: the four oscillators' category tabs, table tiles, On switches, level and position dials, granularity sliders and tune sliders with their zooms, and the button and settings for how an oscillator follows its sample |
| `Source/TableDrawer.*` | The drawer for drawing a new table, drawing one again, or drawing on a copy of any table |
| `Source/SampleAnalysis.*` | Reading a sound file, finding its pitch, and taking evenly spaced single cycles from it (the loader's Cycles) |
| `Source/Resynthesis.*` | The loader's Resynthesis: following a sample's pitch from cycle to cycle, reading every cycle at the same points, fitting all the table's frames to the whole stretch at once, measuring what they leave out as noise, choosing between the ways a sound can be cut, and working out how close the replay comes |
| `Source/Replay.*` | What a resynthesised table keeps of how its sample played: its path through the table, its pitch and its loudness, moment by moment, and its noise in 32 bands; and packing them to keep |
| `Source/Replaying.*` | Playing a place in a resynthesised table as its sample was there: the table where the sample was in it then, its loudness, its pitch and its noise made afresh; for the voices and, swept through in the sample's own time, for the loader's Play table |
| `Source/WavetableFile.*` | Reading another synth's wavetable file into a sample slot: finding its frame length and redrawing each frame at the table's cycle length |
| `Source/SampleLoader.*` | The loader for making a table from a sample: the sample with its markers, start and end, Resynthesis or Cycles and each one's settings, what was found, playing the sample and the table to compare, and the table they make |
| `Source/FilterStage.*` | A filter (low pass, mid pass, high pass or notch), from EZ Synth, and how much it lets through at each frequency, for drawing it |
| `Source/FiltersPage.*` | The Filters screen: the five filters' panels and the graph of what they do together |
| `Source/EffectsPage.*` | The Effects screen: a panel of switches and dials for each effect |
| `Source/Controls.*` | The dials (tinted metal faces, their lit arcs sweeping through hues around each dial's colour) and switches the screens share; a dial shows what moves it |
| `Source/Tuning.*` | Tuning an oscillator, as EZ Synth does: its range, the intervals marked, snapping, the figures and names, and zooming in |
| `Source/Modulation.*` | The LFOs, envelopes, velocity, MIDI controllers and the pointer, what each control is moved by (several at once), learning controllers, and saving that with the sound |
| `Source/ModulationEditor.*` | The editor a right-click opens: a section for each kind of source moving a control, the pointer's for a position |
| `Source/ModulationPage.*` | The Modulation screen: the cards, each LFO's and envelope's panel, and its list |
| `Tests/Tests.cpp` | Checks every table, making, drawing again, deleting, saving and loading drawn ones, and bringing them back with a sound, straight and curved lines of points (in a file of its own, never the app's), copying every built-in table to curves and keeping a copy, finding a sample's pitch and cycles (a sine turning to a saw, with vibrato, and noise), keeping a table made from it and bringing it back with a sound, importing another synth's wavetable file (its frame length, each frame's harmonics and height, keeping all 256 of a Pigments-sized one and cutting a longer one to 256, and saving it), the synth's output with and without effects, that each oscillator's effect mixes are its own and a share of the effect's master mix, and that sounds saved before the masters sound as they did, oscillators 3 and 4 off at the far ends of their tables as they start, and sounding once switched on, granularity's steps, tuning each oscillator on its own and how the zoom scales what moves its tune, the filters' responses alone and together and their effect on a note, that every factory preset loads and plays, saving and loading presets and the edited dot, favorites, the LFOs, envelopes, velocity, MIDI controllers and Learn, all eight LFOs and envelopes and sounds saved when there were five, LFOs and envelopes moving LFOs' rates, with no loops, an LFO on a position sweeping about where its Position dial is set, envelopes and LFOs still shown moving a position when a host sends empty blocks between real ones, each new note starting the envelopes again from nothing (after a pause, with none, and overlapping), an envelope's Base in its editor in place of Phase, setting where its attack starts, the envelopes' attack, decay and release curves, the pointer starting off (in Init and every factory preset) while a preset saved with it on, or before it started off, keeps it on, an LFO's phase moved by another (a square jumping it, a saw running it faster or backwards, and no loops through rates and phases), a position that jumps crossfading so it doesn't click (a sample-following one too), (straight, convex and concave, each taking its time, and the defaults running as before), LFOs' amplitudes, centres and bases, and their phases, and resynthesis: that a short note and a burst of noise come back all but exactly, a long sound with its noise, cutting by slices and choosing a key, keeping a resynthesised table and bringing it back with a sound, that a note holds a place in it, that a saw LFO at the sample's own rate plays the sample back and a slower one stretches it, a ramp going back through it and slices played backwards, the sample's loudness going with its places, other keys, following switched off, a sound with too many cycles for a waveform each, sounds saved before there were these settings, and playing a sound for the loader (run `build/WavefrontsTests`) |
| `Tools/MakeIcon.cpp`, `Resources/Icon.png` | The app's icon, the four wavefronts as the Play screen draws them, and the tool that makes it (run `build/WavefrontsIcon` from the project's folder, then build again) |
| `Tools/Resynth.cpp` | For working on resynthesis: resynthesises a sound file, or one of thirteen sounds it makes up (a saw, a swell, vibrato, a glide, a pluck, a breathy note, a voice, hiss, a kick, a bell, a wash, tones and a long note), and says how much was kept, how close the table comes when it's swept through in the sample's own time, and how the same number of single cycles taken the Cycles way compare. Run `build/WavefrontsResynth` for how; `--made all` gives a line for each made-up sound, and `--out <folder>` writes the stretch and both versions as sound files to listen to |
| `Source/StandaloneApp.cpp` | The standalone app, which opens MIDI inputs as they're plugged in |

### Parameters

All of these can be automated from a host:

| Parameter | Range |
| --- | --- |
| Osc 1–4 On | on or off (1 and 2 on, 3 and 4 off, to begin with) |
| Osc 1–4 Shape | one of the 83 built-in tables, Custom 1–16 or Sample 1–16 (a host shows a sample table by its name) |
| Osc 1–4 Position | 0 – 100%, through the table |
| Osc 1–4 Level | 0 – 100% |
| Volume | 0 – 100% |
| Osc 1–4 Granularity | 8 – 128 steps, or Smooth |
| Osc 1–4 Tune | −24 – +24 semitones (0 to begin with) |
| Osc 1–4 Tune Zoom | ±24 – ±1 semitones shown either side |
| Osc 1–4 Replay | on or off (on to begin with): whether a table resynthesised from a sample plays each place in it as loud as the sample was there, with its pitch and noise |
| Osc 1–4 Replay Pitch | 0 – 100% of the sample's own movement in pitch (100% to begin with) |
| Osc 1–4 Replay Noise | 0 – 200% of the sample's noise (100% to begin with) |
| Filter 1–5 On, Osc 1–4 | on or off |
| Filter 1–5 Type | Low pass, Mid pass, High pass, Notch |
| Filter 1–5 Cutoff | 20 Hz – 20 kHz |
| Filter 1–5 Resonance | 0 – 100% |
| Filter 1–5 Width | 0.2 – 6 octaves |
| Filter 1–5 Q | 0.5 – 20 |
| Filter 1–5 Depth | 0 – 60 dB |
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
| Chorus, Delay and Reverb Mix | 0 – 100% (50% to begin with) |
| Chorus, Delay and Reverb Osc 1–4 Mix | 0 – 100% of the effect's Mix (100% to begin with) |
| LFO 1–8 Shape | Sine, Triangle, Saw, Ramp, Square, S&H, Random |
| LFO 1–8 Rate | 0.02 – 200 Hz |
| LFO 1–8 Retrigger, Unipolar, Sync, Start On Play | on or off |
| LFO 1–8 Beat Rate | 1/16 – 8 per beat, used when Sync is on |
| LFO 1–8 Phase | 0 – 359° |
| LFO 1–8 Amplitude | 1 – 100% |
| LFO 1–8 Centre | -100 – 100%, used when Unipolar is off |
| LFO 1–8 Base | 0 – 100%, used when Unipolar is on |
| Env 1–8 Attack | 1 ms – 10 s |
| Env 1–8 Decay, Release | 5 ms – 10 s |
| Env 1–8 Sustain | 0 – 100% |
| Env 1–8 Attack Curve, Decay Curve, Release Curve | Convex 100% – Linear – Concave 100% |

What the LFOs, envelopes, velocity and MIDI controllers move (and which controller moves each control) isn't a parameter, but it's saved with the plugin's state (and the standalone app's), so a host's project keeps it.

### Things to tweak

- **The size of the text:** `fontScale` in `Look` in `Source/WaveViewport.h`. Every font in the app, JUCE's own buttons, menus and boxes included, is drawn at that many times the size it's asked for.
- **The window's size:** the standalone app opens filling the screen, but for the menu bar and the Dock (in `initialise` in `Source/StandaloneApp.cpp`); in a host, the plugin opens at 1280 by 760 (in the `WavefrontsEditor` constructor). Either can be resized, down to 1060 by 600.
- **How long the ripples last:** `fadeSeconds` in `Trail::update` in `Source/WaveViewport.cpp`. It is the time a ripple takes to fade to about a third: bigger means longer ripples.
- **The note envelope:** fixed for now, in the `Voice` constructor in `Source/PluginProcessor.cpp`, as attack, decay, sustain and release.
- **The oscillators' colours:** `Look::oscColour` in `Source/WaveViewport.cpp`.
- **The icon:** `WaveViewport::paintIcon` in `Source/WaveViewport.cpp` (which tables, positions and sweeps it shows), then run `build/WavefrontsIcon` and build again.
- **How much of a sample a resynthesised table keeps:** the constants at the top of `Source/Resynthesis.cpp`. `cyclesKeptWhole` is how many cycles get a waveform each, `leastHeld` how little the waveforms may hold before each stands for many cycles instead, and `closerBy` how much closer one way must come to be chosen over the other. `build/WavefrontsResynth --made all` shows what a change does.
