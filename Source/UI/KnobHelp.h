#pragma once
// Descriptions shown after the mouse rests on a knob for one second.
#include <juce_core/juce_core.h>

namespace nusynth::ui
{
inline juce::String knobHelpText (const juce::String& idIn, const juce::String& label)
{
    const auto id = idIn;
    auto tail = [&id] (const char* prefix) { return id.startsWith (prefix) ? id.fromFirstOccurrenceOf ("_", false, false) : juce::String(); };
    juce::String d;

    auto any = [] (const juce::String& s, std::initializer_list<const char*> opts) { for (auto* o : opts) if (s == o) return true; return false; };

    if (id.startsWith ("osc"))                                                      // oscA_ / oscB_ / oscC_
    {
        const auto k = tail ("osc");
        if (k == "level")         d = "Output level of this oscillator.";
        else if (k == "pan")      d = "Stereo position of this oscillator (left - right).";
        else if (k == "position") d = "WT POS (wavetable) / SCAN (sample, granular, spectral): which part of the wavetable or sample is played. A favourite modulation target.";
        else if (k == "warp")     d = "Amount of warp slot 1 (the warp mode is chosen in its menu: sync, bend, FM, mirror, filter ...).";
        else if (k == "warp2")    d = "Amount of warp slot 2. Both slots work one after the other.";
        else if (k == "detune")   d = "How far the unison voices are spread in pitch (up to 75 cents).";
        else if (k == "blend")    d = "Level of the outer unison voices compared with the centre voice.";
        else if (k == "spread")   d = "Stereo width of the unison voices.";
        else if (k == "unison")   d = "Number of stacked voices of this oscillator (1 - 16). More voices = thicker and heavier on the CPU.";
        else if (k == "phase")    d = "Start phase of the oscillator in degrees when a note starts.";
        else if (k == "pitch")    d = "Pitch in semitones (octave + semitone fields).";
        else if (k == "fine")     d = "Fine tune in cents.";
        else if (k == "coarse")   d = "Coarse tune; a modulation target (e.g. for pitch drops).";
        else if (k == "specCut")  d = "Spectral filter cut-off: which part of the sample's spectrum is kept.";
        else if (k == "specMix")  d = "Dry / wet mix of the spectral filter.";
        else if (k == "gDens")    d = "Granular density: how many grains are started per second.";
        else if (k == "gLen")     d = "Length of one grain in milliseconds.";
        else if (k == "gOffset")  d = "Moves the grain start position away from SCAN.";
        else if (k == "gDir")     d = "Grain direction: forward (right) - mixed (centre) - reversed (left).";
        else if (k == "gPitch")   d = "Pitch of every grain in semitones.";
        else if (k == "gRand1")   d = "Random variation of the grain position.";
        else if (k == "gRand2")   d = "Random variation of the grain direction (reverse chance).";
        else if (k == "gRand3")   d = "Random variation of the grain pitch.";
    }
    else if (id.startsWith ("filt"))
    {
        const auto k = tail ("filt");
        if (k == "cutoff")        d = "Filter cut-off frequency: where the filter starts to act.";
        else if (k == "res")      d = "Resonance: emphasis around the cut-off. High values ring and can self-oscillate.";
        else if (k == "drive")    d = "Drive: saturation before the filter for a warmer, harder tone.";
        else if (k == "mix")      d = "Dry / wet mix of this filter.";
        else if (k == "pan")      d = "Stereo position after this filter.";
    }
    else if (id.startsWith ("env"))
    {
        const auto k = tail ("env");
        if (k == "attack")        d = "Attack: time to reach the full level after a key is pressed.";
        else if (k == "decay")    d = "Decay: time to fall from the peak to the sustain level.";
        else if (k == "sustain")  d = "Sustain: level that is held while the key stays down.";
        else if (k == "release")  d = "Release: time to fade out after the key is released.";
    }
    else if (id.startsWith ("lfo"))
    {
        const auto k = tail ("lfo");
        if (k == "rate")          d = "LFO speed (Hz, or note length when SYNC is on).";
        else if (k == "depth")    d = "How strong the LFO is (its output level).";
        else if (k == "phase")    d = "Start phase of the LFO.";
        else if (k == "smooth")   d = "Smooths the LFO: removes steps and edges.";
    }
    else if (id.startsWith ("noise"))
    {
        if (id == "noise_level")       d = "Level of the noise oscillator.";
        else if (id == "noise_pan")    d = "Stereo position of the noise.";
        else if (id == "noise_pitch" || id == "noise_fine") d = "Pitch of the noise / sample (semitones, cents).";
        else if (id == "noise_hp")     d = "High-pass cut-off of the noise.";
        else if (id == "noise_lp")     d = "Low-pass cut-off of the noise.";
        else if (id == "noise_cutoff") d = "Cut-off of the noise filter.";
    }
    else if (id.startsWith ("sub"))
    {
        if (id == "sub_level")         d = "Level of the sub oscillator.";
        else if (id == "sub_pan")      d = "Stereo position of the sub oscillator.";
    }
    else if (id == "glide_time")  d = "PORTA: time the pitch needs to slide from the last note to the new one. 0 = off.";
    else if (id == "glide_curve") d = "Curve of the glide: fast start or slow start.";
    else if (id == "max_voices")  d = "Polyphony: how many notes can sound at the same time.";
    else if (id == "master_gain_db") d = "Master volume of the whole synth.";
    else if (id == "master_tune") d = "Master tuning (A4 in Hz).";
    else if (id == "bend_up" || id == "bend_down") d = "Pitch-wheel range in semitones.";
    else if (id == "arp_octaves") d = "How many octaves the arpeggio climbs.";
    else if (id == "arp_gate")    d = "Gate: how long each arp note is held compared with the step length.";
    else if (id == "arp_swing")   d = "Swing: delays every second step for a shuffled feel.";
    else if (id == "arp_chance")  d = "Chance: probability (%) that a step plays.";
    else if (id == "arp_offset")  d = "Offset: starts the pattern this many steps later.";
    else if (id == "arp_velDecay")  d = "Velocity decay: how fast the velocity of the steps moves towards the target.";
    else if (id == "arp_velTarget") d = "Velocity target: the velocity the steps move towards.";
    else if (id.startsWith ("macro_")) d = "Macro: one knob that can move many destinations at once. Drag its handle onto knobs to assign.";
    else if (id.startsWith ("mod") && id.endsWith ("_amount")) d = "Amount of this modulation (negative values invert it).";
    else if (id.startsWith ("fx"))
    {
        const auto l = label.toLowerCase();
        if (l == "mix")                    d = "Dry / wet mix of this effect.";
        else if (l == "size")              d = "Size of the room or space.";
        else if (l == "damping")           d = "Damping: how quickly high frequencies die away.";
        else if (l == "width")             d = "Stereo width of the effect.";
        else if (l == "pre-delay" || l == "predelay") d = "Time before the effect starts (separates it from the dry sound).";
        else if (l == "low cut")           d = "Removes low frequencies from the effect.";
        else if (l == "high cut")          d = "Removes high frequencies from the effect.";
        else if (l == "decay")             d = "How long the effect tail lasts.";
        else if (l == "time")              d = "Delay time (ms or note length).";
        else if (l == "feedback")          d = "How much of the output is fed back into the input (more repeats).";
        else if (l == "rate")              d = "Speed of the internal modulation.";
        else if (l == "depth")             d = "Depth of the internal modulation.";
        else if (l == "drive" || l == "amount") d = "How hard the signal is driven / how strong the effect is.";
        else if (l == "tone")              d = "Tone control: dark to bright.";
        else if (l == "threshold")         d = "Level above which the effect starts working.";
        else if (l == "ratio")             d = "Compression ratio.";
        else if (l == "attack")            d = "How fast the effect reacts to a signal that gets louder.";
        else if (l == "release")           d = "How fast the effect lets go.";
        else if (l == "gain" || l == "input" || l == "output") d = "Level (gain) control.";
        else if (l == "cutoff" || l == "freq" || l == "frequency") d = "Frequency of the effect.";
        else if (l == "resonance" || l == "res") d = "Resonance: emphasis around the frequency.";
        else if (l == "spread")            d = "Spreads the effect over the stereo field.";
        else if (l == "voices")            d = "Number of voices of the effect.";
        else if (l == "detune")            d = "Detune between the voices.";
        else if (l == "phase")             d = "Phase offset of the modulation.";
    }
    (void) any;

    const auto name = label.isNotEmpty() ? label : idIn;
    if (d.isEmpty()) d = "Drag to change.";
    return name + ": " + d + "\nDouble-click: type a value.  Right-click: reset, MIDI learn, lock.  Drag a pink key onto it to modulate.";
}
}
