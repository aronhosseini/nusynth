# Round 31

- COMPRESSOR: two modes only - SINGLE (analog compressor) and OTT. The OTT mode now has the three-band visualizer (level bars per band, drag the white marker of a band to set its GAIN,
  drag X-LOW / X-HIGH for the crossovers); the extra "Multiband" mode of the last round was removed.
- AI SOUND DESIGNER: the oscillator layout follows the kind of sound (one oscillator, two, or three; wavetable only, wavetable + sample / granular / spectral, sample only ...) instead of
  always one wavetable + one sample. LFOs use BOTH free (Hz) and tempo-synced rates: rhythmic sounds mostly synced, slow pads mostly free, and two or more LFOs always get a mix.
- MONO: no click between notes played one after the other. The old note is faded out over ~1.4 ms and the new one fades in from zero (before, the old note was cut in one sample).

# Round 30

- SAMPLE OSC: the start / end lines now exist in ONE-SHOT mode too (a one-shot plays the START..END region; SCAN moves the start inside it). The flag at the top of each line is dragged
  left / right to make the fade: start flag = fade-in, end flag = fade-out / loop cross-fade. The red handle was removed.
- POLYPHONY: exact. The number of sounding voices is limited to the knob value (1 = 1 note ... 32), enforced at every note and every audio block.
- INIT / preset load: the arp step grid, chord memory, clips and arp slots are reset too (nothing of the last sound stays).
- AI SOUND DESIGNER (offline + online): chord names in the prompt (maj7, m9, sus4, 13 ...) go into the chord memory (slot 1 = that chord, the other slots from the same family) and switch CHORD
  mode on; "chord", "riff / loop / melody", "arp / sequence" pick CHORD / CLIP / ARP (a clip with notes or an arp with an accent / mute step grid is generated); otherwise a random one
  of them is used for about 44 % of the sounds. Play mode (Poly / Mono / Legato) + porta follow the kind of sound, wavetable oscillators get warp 2 and unison. The online prompt describes the new features.
- COMPRESSOR: new MULTIBAND mode (Single | OTT | Multiband): 3 bands with X-LOW / X-HIGH crossovers, a threshold per band (drag the white marker on the band bar), shared ratio / attack / release /
  knee / makeup, live level + gain reduction per band (H / M / L). The band controls are not modulation destinations, so older routings keep working.

# Round 29

- POLYPHONY: the limit was ignored (an idle voice was "stolen" instead of the oldest sounding one), so polyphony 1 played every note. Now at the limit the oldest tail (then the oldest key)
  is taken over, and if the limit is lowered the excess voices are cut. Works for poly and legato chords.
- SAMPLE LOOP: the LS / LE / XFADE fields are gone; the loop start / end lines and the red cross-fade handle are dragged on the sample waveform.
- AI SOUND DESIGNER: LFO rates are randomised (slow for pads, fast for plucks / leads), most "LFO -> cut-off" routings go to other destinations, and every sound gets ONE filter modulation
  method (envelope, velocity, key tracking, mod wheel, LFO or none), never the same one twice in a row.

# Round 28

- SAMPLE OSC LOOP: with a loop mode the sample display shows two orange loop lines (drag them for loop start / end) and the loop cross-fade; new XFADE field (0-100 %).
- POLYPHONY 32 (was 16). Over the limit the quietest / oldest tail is taken first, then the oldest key.
- MONO: every key restarts the envelopes from zero (full attack, short 3 ms de-click); releasing the top key returns to the key still held and retriggers.
- LEGATO: keys pressed together (within 40 ms) are a chord with their own voices; a key pressed while others are held glides the last voice without retriggering the envelopes.
- PLAY PANEL: the options under ARP | CLIP | CHORD follow the selected mode (arp: pattern / rate / octaves ...; clip: clip, mode, rate, quant, trans, retrig ...; chord: chord bank, slot,
  inversion, keys) and ON switches the selected mode.
- ARP / CLIP / CHORD EDITORS: preset bar (< name > SAVE) with 10 factory presets each and your own presets (Documents/Aron H/NuSynth/Presets/Editor/<Arp|Clip|Chord>).
- ON-SCREEN KEYBOARD: pointer-aware stuck-note release (several fingers / drags are no longer cut), immediate release when the last pointer is lifted (glissando ends cleanly).
- AI SOUND DESIGNER: a repeated prompt never gets the same filter type again (history per prompt).

# Round 27

- BUILD FIX (GitHub): `PluginEditor.h` now includes `UI/ArpClipEditor.h`; `PluginProcessor.cpp` uses `nusynth::ids::arpOn`.
- FX RACK: an effect that was only "on" in an old preset (no "added" flag) is now promoted to the rack, so muting it no longer makes it vanish.
- FILTER RESONANCE: high resonance made the filter peak 20+ dB louder and it overloaded everything behind it. Q range reduced, the input is compensated by a part of the
  resonance boost (two-stage filters too), the ladder / formant / comb make-up gains were reduced and a soft knee keeps the output below clipping.
- PLAY PANEL: Mono / Legato labels shrink to fit (every segmented list does), PORTA knob with an ALWAYS check (on = glide on every note, off = only while another key is held).
- KNOB HELP: every knob shows a description after the mouse rests on it for 1 second, and a value bubble while it is moved.
- MOD RINGS: the first modulation ring of a knob is pink, the second yellow, then green, orange, blue, violet, red, white.
- ARP EDITOR: the big bar graphic was replaced by a STEP GRID (up to 32 steps): velocity bars, a mute button per step, loop start / end markers and the tools DRAW, SELECT, RAND, COPY, PASTE, CLEAR.
  CHORD MEMORY with ON button: 16 slots, a chord bank (triads, 6, 7, maj7, m7 ..., 9, 11, 13 and 80+ jazz / open chords), inversion, clickable keys. With it on every key plays the chord
  of the selected slot (before arp / clip).
- CLIP EDITOR: the piano roll names its octaves like the keyboard (C4 = middle C; before it showed one octave lower), recording works together with a looping clip (press the play
  button of a clip, then play: notes are added at the loop position and you hear what you play), notes you click / drag in the roll and its left keys are audible.
- AI SOUND DESIGNER: any of the three oscillators (A, B or C) can now become the sample / granular / spectral one (and sometimes a second one).
- ON-SCREEN KEYBOARD: notes started with the mouse are released as soon as no mouse button is down (no more stuck notes).
- SAMPLES: the drums.zip samples (Drum/Kick, Snare, Hat, Clap, Cymbal, Perc, Tom, Rim, Shaker, Conga, Cowbell + SFX) were added; 772 samples in total. The first-start copy marker is v4, so
  existing installs receive the new files too.

# Round 26

- SAMPLES: the 93 new samples of Samples_8.zip were added to the 261 existing ones (nothing was removed; the new WAV files were converted to lossless FLAC to keep the package small).
  New folder: Wooden. Total 354 samples.
- SAMPLE FOLDER: the plug-in now only uses Documents/Aron H/NuSynth/Samples (no longer the VST resources). The factory samples are kept inside the VST3 bundle only as a seed:
  on the first start they are copied to that folder (a marker file prevents re-copying after you delete / rename samples). Samples you load or drop are COPIED to
  Documents/Aron H/NuSynth/Samples/User samples and appear in the sample browser (also for the noise oscillator's sample menu).
- MULTISAMPLE REMOVED: oscillator types are Wavetable, Sample, Granular, Spectral (VEL TRACK / RAND of the old multisample panel are gone).
- AI SOUND DESIGNER (online AND offline): every generated sound now uses at least one of the NEW Serum-style wavetables (at least half of the active wavetable oscillators) and a
  Sample / Granular / Spectral oscillator with a sample chosen from the prompt (vox, bass, pluck, keys, flute, strings, brass, fx ...). The online prompt lists the new tables and all sample names.
- ARP + CLIP editor: the PLAY panel has an ARP | CLIP switch and an EDIT button that opens the editor.
  - ARP editor (like your arp.png): PATTERN (shape, rate knob, TRIP, DOT, octaves, swing), TRANSPOSE (pattern, shift, range), PLAYBACK (latch, thru, offset, repeats, gate, chance),
    RETRIGGER (launch, note, first, rate), VELOCITY (retrig, decay, target), launch quantize, 12 slots that store complete arp setups.
  - New arp types from arp_type.png were added (Pattern, Up+Down, Down+Up, Thumb UD, Pinky UD, Con+Diverge, Rand No Dup, Rand Drift, Rand Once); the old ones keep their index. The same
    list is used for the TRANSPOSE pattern (the transposition steps through shift x range, one step per arp cycle).
  - CLIP editor (like your clip.png): piano roll (click = new note, drag = move, right edge = length, right-click / double-click = delete, wheel = scroll, velocity lane), 12 clips,
    LENGTH, KB SPAN, TRANS, MODE (normal / reverse / ping-pong), RATE, launch quantize, RETRIG, VELO TRIG, NOTE GATE, MONO / POLY, RECORD (plays what you play into the clip, quantised
    to 1/16) and a preview button per clip. The held keys play the active clip, transposed by the key (C3 = as recorded). Clips are saved with the preset.

# Round 25

- OSCILLATOR TYPES: every oscillator (A / B / C) has a type menu in its header: Wavetable, Multisample, Sample, Granular, Spectral - with the panels of the Serum 2 screenshots:
  - Wavetable: WT POS, UNISON, DETUNE, BLEND, PAN, LEVEL, WARP 1 / WARP 2 (two warp slots, each with its own amount knob and menu), PHASE.
  - Multisample: TIMBRE (tone), VEL TRACK, RAND; instruments are built from the factory samples (files that differ only by a note name, e.g. "Egtr E1k Mid A1 / D2 ...", become ONE multi-zone instrument; every other file is a one-zone instrument).
  - Sample: SCAN (start position), loop mode ONE-SHOT / LOOP / PING-PONG, LS / LE (loop start / end in %), unison, warp.
  - Granular: SCAN, DENS, LENGTH, OFFSET, DIR, PITCH, 3 x RAND (position / direction / pitch), loop mode incl. HOLD, unison.
  - Spectral: SCAN, CUT, FILTER (low / high / band pass box) and MIX, unison, warp. The sample's spectrum is re-synthesised as harmonics (32 scan positions).
  - OCT / SEM / FIN / CRS number fields (drag, double-click to type, right-click to reset) and a sample browser with folders, < > buttons, "Load Sample..." and drag & drop.
  - All new knobs can be modulated (new destinations were appended at the END of the destination table: old saved routings are not touched).
- FILTER MIX: every oscillator has a "F1" button in its header. It opens the FILTER popup with the 1 <-> 2 knob (left = only filter 1, middle = both, right = only filter 2), plus Series / Bypass.
  New route "Filter Mix" (appended, old presets keep their routing); the filter panel's routing lists show it too.
- KNOB RIGHT-CLICK MENU: Edit Custom Curve... (curve editor of the modulation, only on modulated knobs), Show in Matrix (jumps to the MOD MATRIX and flashes the row), Reset Control,
  Type value..., MIDI Learn (move a controller; the CC is saved with the plug-in state), Lock Parameter (the value survives preset loads and AI sounds; padlock on the knob).
- FACTORY SAMPLES: the 261 Serum-2 factory samples from Samples.zip are in `Samples/` and are copied into the VST3 bundle (Contents/Resources/Samples) by CMake, so both installers carry them.
  The plug-in also scans ProgramData\NuSynth\Samples (macOS: /Library/Application Support/NuSynth/Samples) and Documents/Aron H/NuSynth/Samples (put your own samples there).
  The noise oscillator's LOAD button is now a sample menu: Attacks_Kick, Attacks_Misc, FP_Inharms (+ the other folders) and "Load Sample...".
- Note: when you switch the type, WT POS / TIMBRE / SCAN and the playback mode are put on sensible values for the new type (e.g. Granular starts in HOLD).

# Round 24

- Presets are stored in category folders again, exactly like your Presets zip: `Presets/ARP`, `BA`, `FX`, `LD`, `PD`, `PL`, `SY` (68 presets, `Presets/Main` is gone).
  CMake embeds `Presets/*/*.nsp` (GLOB_RECURSE).
- Preset menu folders: ARP = ARP, BA = BASS, FX = FX, LD = LEAD, PD = PAD, PL = PLUCKED (was "PLUCK"), SY = SYNTH. The prefix check is now case-insensitive
  and also accepts the long words, so no preset can fall into a "MAIN" folder because of its name.

# Round 23

- Noise osc: 16 new ORGANIC noises (AC hum1/2, Air Can 1-5, CymLoop, CymMicBleed, H-Breath, Paper Bag, S-Sound, Shush 1/2, Squeaky, WindChimes),
  synthesised in NoiseExtras.h (not samples). Appended at the end of the noise list, so old presets keep their noise type.
- Noise menu order: Analog (the old White / Pink / Brown / Analog Tape / Circuit Noise merged in, then the analog set), Organic, S2 Noises, Sample.
- Osc A / B / C wave menus: the "Serum 2 style" sections are gone; each category (Analog, Digital, Spectral, Vowel) is one merged alphabetical list.

# Round 22

- Main presets: all old presets removed and replaced by the 68 presets from Presets.zip (ARP 10, BA 10, FX 11, LD 10, PD 10, PL 9, SY 8).
  The category sub-folders were flattened into `Presets/Main` (spaces -> underscores, same naming as before) because the build embeds `Presets/Main/*.nsp`.

# Round 21

- LFO start delay (rare): the LFO smoother used to start at 0 and climb to the LFO value, which sounded like a long attack when Smooth > 0
  (voice LFOs and effect LFOs). It now starts AT the first LFO value on every note.
- ARP + LFO: with the arpeggiator on, every arp step is a new MIDI note, so RETRIG / ENVELOPE LFOs restarted on each step and a slow LFO never
  got going while keys were held (it only "worked" after release). While the arp is on these LFOs now use one shared phase that restarts only
  when a NEW key (group) is pressed. FREE-mode LFOs are unchanged. (Engine::setArp, Arpeggiator::consumeRestart)
- Micro tune: double-click any key to TYPE its value in cents (-100..+100; "12", "+12.5", "-30 ct" all work). Right-click a key: Type value / Reset to 0.
- Online AI generator: the prompt now makes 3-5 effects mandatory (with the effect numbers listed) and the reply is checked: an effect with a mix /
  parameter but no "on" is switched on, and if fewer than 3 effects are on the built-in designer adds fitting ones (the model's own effects are kept).

# Round 20

- Starting LFOs: every LFO now starts with the shape from your screenshot (Custom: 3 points, bottom-left -> top-centre -> bottom-right, straight lines).
  Used when the plugin is created, when a preset / AI sound has no stored shape, and by LFO reset.
- Main presets: added the new presets from Presets.zip to Presets/Main (BA Anyma STAB, BA Melodic Techno, LD Guitar Flanger KORON, PD Sea Wave Dream,
  PD Simple SAW, PL JUNO, PL Nylon Soft, PL Soft Trance, SY RAIN DROP, SY Rhodes) and updated LD NEY ANBOUN. 43 main presets now.
- AI sound designer: genre sounds keep their genre waveforms / warp / filter (only gentle movement is added); the random synthesis-method layer
  runs for non-genre prompts. All earlier knowledge (words, recipes, tone words, methods, anti-repeat) is still active.
- AI sound designer, new accuracy rules: clean focused bass (no wide reverb / chorus, narrow spread, centred sub); plucks / stabs with instant attack and
  ~zero sustain and a fast filter envelope; pads with slow attack, long release and gentle evolving filter movement; instrument families
  (strings, brass, winds, mallets, plucked strings, drums / percussion) get the right onset and decay.

# Round 19

- Knobs: right-click on the knob CIRCLE opens the menu (Reset to default, Type value, then modulation entries). Right-click anywhere else
  (label, empty cell, blank FX space) is "blank": in the FX rack it opens the "+ FX" menu.
- AI sound designer knows 40 electronic genres x 4 roles (Bass / Pad / Pluck / Synth) from the genre guide: House, Melodic House, Deep House,
  Tech House, Progressive House, Acid House, French House, Tropical House, UK Garage, Techno, Melodic / Detroit / Minimal / Industrial Techno,
  Hardstyle, Hardcore / Gabber, Trance, Uplifting Trance, Psytrance, DnB, Liquid DnB, Jungle, Dubstep, Breakbeat, UK Bass, Ambient, Downtempo,
  Chillwave, Trip Hop, Lo-Fi Beats, Synthwave, Darksynth, Electro, Electro House, IDM, Glitch, Dub, Footwork, Jersey Club, Hyperpop.
  Type e.g. "deep house bass", "psytrance pad", "synthwave lead", "dnb pluck", "liquid dnb pad"; a genre alone gives its synth sound.
  Tone words (bright, soft, warm, dark, harsh, reverb) still steer the result, and the synthesis-method layer still varies every generation.

# Round 18 - FL Studio hang when deleting the plugin

- Static knob-cap images (juce::Image in a function-local static) are now cleared when the editor closes; images that outlive JUCE's shutdown can hang the host on DLL unload.
- The modulation-pointer cache (keyed by the processor address) could hand out dangling pointers when FL re-created the plugin at the same address; it now validates and rebuilds itself.
- The AI thread is no longer started with every plugin instance (only on the first GENERATE); the localhost network bridge is off by default
  (set NUSYNTH_AI_ENDPOINT to use one), connection timeout shortened, and shutdown only joins the thread when it exists.
- Editor destructor tears down pages / children in a fixed order before the look-and-feel is released.

# Round 17

- Installers: last page now says "Follow Aron H on Instagram" with the link https://www.instagram.com/aronh.official/
  (Windows: ticked "Follow Aron H on Instagram" box that opens the page; macOS pkg: conclusion page; install.sh + Homebrew cask print it).
- Knobs (FX rack and everywhere): right-click anywhere on a knob cell, including its label, opens the menu with Reset to default / Type value...
  Right-click on empty FX space (not on a knob) still opens the "+ FX" menu.

# Round 16

- FX rack: right-click on ANY empty area (rack background, effect boxes, graphs, panel margins) opens the "+ FX" menu.
- AI sound designer: each generation now also picks a synthesis method (subtractive, FM, phase distortion, ring/AM, hard sync, PWM,
  wavefold, wavetable morph, additive, supersaw, comb/Karplus string, granular, formant) - waveforms, warp, filter and modulation all change.
  Wavetable choice has a much wider random spread, and instrument / recipe waves are varied too. The last 3 generations are avoided.

# Round 15

- FX page: the macro strip is now the same full box as on the MAIN page (full sentence, macros inside the same box).
- FX rack: right-click on empty space opens the "+ FX" menu.
- Reverb visualiser: removed the grey grid lines and early-reflection spikes; only the cyan decay curve remains.
- AI sound designer: every GENERATE starts fresh (new random seed, voices silenced, previous structure is avoided).
- AI sound designer: new recipes for Bass Analog Soft/Saw, Key Piano/Rhodes/Organ, Pad Space/Granular/Bright,
  Plucked Retro/80s, Synth Retro/80s (+ Pad/Key Retro/80s). Bright/soft/warm/dark/harsh/reverb words now steer recipes.
  New genre words (darkwave, industrial, phonk, afrobeat, new age ...).

# Changes in this revision

**Not compiled yet** – this revision was written without a JUCE toolchain at hand. Build it once (`cmake -B build && cmake --build build`) and send me the first compiler messages if there are any.

## Oscillators
* **Warp menu** (one button per oscillator) grouped like Serum 2: Off · Sync · Alt Warp ▸ · Filter ▸ · Distortion ▸ · FM ▸ · PD ▸ · AM ▸ · RM ▸
  * Alt Warp: Bend +/−/±, PWM, Asym +/−/±, Flip, Mirror, Remap 1-4, Quantize, Odd/Even
  * Filter: LPF, HPF (harmonic filters)
  * Distortion: Tube, Soft Clip, Hard Clip, Diode 1/2, Linear Fold, Sine Fold, Zero-Square, Asym, Rectify, Sine Shaper, Stomp Box, Tape Sat., Soft Sat.
  * FM / PD / AM / RM: sub-menu with the source – Osc A, B, C, Sub, Noise, **Filter 1, Filter 2** (new). PD (phase distortion) is new.
  * The first 16 warp modes keep their old indices, so old presets sound the same.
* New knobs per oscillator: **Coarse** (±48 st, continuous) and **Blend** (unison: 0 = centre voice only, 1 = all voices). Both are modulation destinations.
* **Drag & drop wavetable import** on every oscillator and on the harmonic editor: a menu offers Dynamic pitch (zero snap / follow), Frequency estimation, Pitch average and FFT 256/512/1024/2048 (`UserContent::importWave`).

## Noise oscillator
* The on/off button was hidden behind the LOOP button – LOAD / LOOP moved next to the type selector.
* **Pitch now works on every noise type** (the generator is re-clocked like a sample played at another speed; raising the pitch also tilts the spectrum so white noise gets brighter).

## Filter
* Two more ring-modulator filter types: *Ring Mod Square*, *Ring Mod Dual* (appended, old presets unchanged).

## FX rack (Serum 2 style)
* **+ FX** menu adds any effect, up to 8 copies of each type (`kFxCopies` in `ParameterIDs.h`) – several reverbs, several distortions … each with its own tail / state and its own modulation destinations ("Reverb #2 Size" …).
* Grip = re-order, × = remove (the slot is reset).
* **Compressor** = Analog + OTT in one effect, with a SINGLE | OTT toggle. Old presets are converted on load (`Presets/Migrate.h`).

## Presets
* Folders inside `Documents/Aron H/NuSynth/Presets` show up as nested sub-menus under USER (also empty ones); "New folder…" and "Show user presets folder" in the USER menu; the SAVE dialog has a folder chooser.
* Saving a preset also writes the user wavetables used by the oscillators to `NuSynth/User Wavetable` and the noise sample to `NuSynth/User Noise`.
