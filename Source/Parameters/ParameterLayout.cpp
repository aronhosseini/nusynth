#include "ParameterLayout.h"
#include "ParameterIDs.h"
#include "FxSpecs.h"
#include "DSP/ModDestinations.h"
#include "WarpModes.h"
#include "DSP/WavetableCatalog.h"
#include <cmath>

namespace nusynth
{
namespace
{
    constexpr int kVersion = 1;
    using Params = std::vector<std::unique_ptr<juce::RangedAudioParameter>>;

    /** All floats display with at most two decimals (e.g. 0.01), plus an optional unit suffix. */
    void addFloat (Params& p, const juce::String& id, const juce::String& name,
                   float lo, float hi, float def, float skewCentre = 0.0f, float interval = 0.0f,
                   const juce::String& unit = {})
    {
        juce::NormalisableRange<float> r (lo, hi, interval);
        if (skewCentre > 0.0f) r.setSkewForCentre (skewCentre);
        auto attrs = juce::AudioParameterFloatAttributes()
                         .withStringFromValueFunction ([unit] (float v, int) { return juce::String (v, 2) + unit; })
                         .withValueFromStringFunction ([] (const juce::String& t) { return t.getFloatValue(); });
        p.push_back (std::make_unique<juce::AudioParameterFloat> (juce::ParameterID { id, kVersion }, name, r, def, attrs));
    }

    void addInt (Params& p, const juce::String& id, const juce::String& name, int lo, int hi, int def)
    {
        p.push_back (std::make_unique<juce::AudioParameterInt> (juce::ParameterID { id, kVersion }, name, lo, hi, def));
    }

    void addChoice (Params& p, const juce::String& id, const juce::String& name,
                    const juce::StringArray& choices, int def = 0)
    {
        p.push_back (std::make_unique<juce::AudioParameterChoice> (juce::ParameterID { id, kVersion }, name, choices, def));
    }

    void addBool (Params& p, const juce::String& id, const juce::String& name, bool def)
    {
        p.push_back (std::make_unique<juce::AudioParameterBool> (juce::ParameterID { id, kVersion }, name, def));
    }
}

// ------------------------------------------------------------------ name tables
juce::StringArray wavetableNames()
{
    juce::StringArray n {
        // Classic Analog (0-11)
        "Basic Saw", "Basic Square", "Basic Triangle", "Basic Sine", "Pulse 25", "Pulse 12",
        "Super Saw Stack", "Analog Brass", "Analog Pad", "Analog Strings", "Vintage PWM", "Soft Saw",
        // Digital / Additive (12-23)
        "Digital Bell", "Additive Organ", "Additive Choir", "Harmonic Sweep", "Odd Harmonics", "Even Harmonics",
        "Glass Harmonic", "Spectral Pad", "Digital Edge", "Vocal Formant A", "Vocal Formant B", "Piano Partials",
        // FM (24-35)
        "FM Bell", "FM EP", "FM Bass", "FM Metallic", "FM Clang", "FM Sweep",
        "FM Ratio 1:2", "FM Ratio 1:3", "FM Growl", "FM Pluck", "FM Stack", "FM Chaos",
        // Harsh / Spectral (36-45)
        "Spectral Shred", "Harsh Fold", "Bit Crush", "Aliased Edge", "Rasp",
        "Comb Tear", "Spectral Freeze", "Noise Burst", "Metal Scrape", "Distorted Digital",
        // Wavetable morphs (46-55)
        "Sine to Saw", "Saw to Square", "Square to Pulse", "Tri to Saw", "Organ to Bell",
        "Vowel Morph", "Analog to Digital", "Glass to Metal", "Pad Evolve", "Custom Wave",
        // Vowels (56-64)
        "Vowel A", "Vowel E", "Vowel I", "Vowel O", "Vowel U", "Vowel AEIOU", "Vowel Female", "Vowel Growl", "Vowel Choir Oh",
        // User slots (65-72)
        "User 1", "User 2", "User 3", "User 4", "User 5", "User 6", "User 7", "User 8" };
    // Serum-style extras (73..216) are appended after the user slots so presets saved before they existed keep their meaning
    for (int i = 0; i < catalog::kExtraWaves; ++i) n.add (catalog::extraWaveNames[i]);
    return n;
}

/** 0 Analog, 1 Digital, 2 Vowel, 3 User, 4 Analog+, 5 Digital+, 6 Spectral+, 7 Vowel+ (the "+" groups are the appended Serum-style tables) */
int wavetableCategory (int idx)
{
    if (idx >= 73) return 4 + catalog::waveGroupOf (idx - 73);
    if (idx >= 65) return 3;
    if (idx <= 11) return 0;
    if (idx == 14 || idx == 21 || idx == 22 || idx == 51 || (idx >= 56 && idx <= 64)) return 2;
    return 1;
}

juce::StringArray filterTypeNames()
{
    return { "Low Pass 12", "Low Pass 24", "Ladder LP 24", "Ladder LP 12", "MG Low", "SVF Low Pass",
             "High Pass 12", "High Pass 24", "Ladder HP", "SVF High Pass",
             "Band Pass 12", "Band Pass 24", "SVF Band Pass", "Notch 12", "Notch 24", "Peak",
             "Low Shelf", "High Shelf", "Formant I", "Formant II", "Formant III",
             "Comb +", "Comb -", "Flanger Comb", "Phaser 4", "Phaser 8", "Diode Ladder",
             "Dist Comb", "Ring Mod Filter", "Vowel Morph", "Ring Mod Square", "Ring Mod Dual" };
}

juce::StringArray warpModeNames() { return warpModeNameList(); }

juce::StringArray routeNames()       { return { "Bypass", "Filter 1", "Filter 2", "Parallel (1+2)", "Series (1 > 2)", "Filter Mix (1 <> 2)" }; }   // "Filter Mix" is appended: older presets keep their routing
juce::StringArray oscTypeNames()     { return { "Wavetable", "Sample", "Granular", "Spectral" }; }
juce::StringArray loopModeNames()    { return { "One-Shot", "Loop", "Ping-Pong", "Hold" }; }
juce::StringArray specFilterNames()  { return { "Low Pass", "High Pass", "Band Pass" }; }
juce::StringArray noiseTypeNames()
{
    juce::StringArray n { "White", "Pink", "Brown", "Analog Tape", "Circuit Noise", "Sample" };
    for (int i = 0; i < catalog::kExtraNoises; ++i) n.add (catalog::extraNoiseNames[i]);       // appended after "Sample" (index 5) to keep old presets valid
    return n;
}

juce::StringArray modSourceNames()
{
    return { "None", "LFO 1", "LFO 2", "LFO 3", "LFO 4", "LFO 5", "LFO 6", "Env 1", "Env 2", "Env 3", "Env 4",
             "Velocity", "Key", "Mod Wheel", "Aftertouch", "Random",
             "Macro 1", "Macro 2", "Macro 3", "Macro 4", "Macro 5", "Macro 6", "Macro 7", "Macro 8" };
}

juce::StringArray modDestinationNames()
{
    juce::StringArray s;
    s.add ("None");
    for (int i = 0; i < usedDests(); ++i) s.add (destTable()[(size_t) i].name);
    return s;
}

juce::StringArray fxNames()
{
    return { "Reverb", "Delay", "Chorus", "Flanger", "Phaser", "Distortion",
             "Multiband EQ", "Compressor", "Limiter", "(retired)", "Filter", "Hyper/Dimension" };
}

// ------------------------------------------------------------------ layout
juce::AudioProcessorValueTreeState::ParameterLayout createParameterLayout()
{
    Params p;

    // ---- Global / play modes ----
    addFloat  (p, ids::masterGainDb, "Master", -60.0f, 6.0f, 0.0f, -12.0f, 0.0f, " dB");
    addChoice (p, ids::playMode,  "Play Mode", { "Poly", "Mono", "Legato" });
    addFloat  (p, ids::glideTime, "Glide Time", 0.0f, 5000.0f, 0.0f, 250.0f, 0.0f, " ms");
    addFloat  (p, ids::glideCurve, "Glide Curve", -1.0f, 1.0f, 0.0f);
    addBool   (p, "porta_always", "Porta Always", true);            // true: glide on every note, false: only while another key is held (legato)
    addFloat  (p, ids::masterTune, "Master Tune", 400.0f, 480.0f, 440.0f, 0.0f, 0.01f, " Hz");
    addInt    (p, ids::maxVoices, "Polyphony", 1, 32, 16);
    addInt    (p, ids::octaveShift, "Octave", -3, 3, 0);
    addInt    (p, ids::bendUp,   "Pitch Bend Up", 0, 24, 2);
    addInt    (p, ids::bendDown, "Pitch Bend Down", 0, 24, 2);
    for (int m = 0; m < kNumMacros; ++m) addFloat (p, ids::macro (m), "Macro " + juce::String (m + 1), 0.0f, 1.0f, 0.0f);

    // ---- Oscillators A, B & C ----
    for (int o = 0; o < 3; ++o)
    {
        const juce::String n = (o == 0 ? "Osc A " : (o == 1 ? "Osc B " : "Osc C "));
        addInt    (p, ids::osc (o, "pitch"),    n + "Semitones", -48, 48, 0);
        addFloat  (p, ids::osc (o, "fine"),     n + "Fine",     -100.0f, 100.0f, 0.0f, 0.0f, 0.0f, " ct");
        addFloat  (p, ids::osc (o, "coarse"),   n + "Coarse",   -48.0f, 48.0f, 0.0f, 0.0f, 0.0f, " st");
        addFloat  (p, ids::osc (o, "blend"),    n + "Blend",    0.0f, 1.0f, 1.0f);
        addInt    (p, ids::osc (o, "unison"),   n + "Unison Voices", 1, 16, 1);
        addFloat  (p, ids::osc (o, "spread"),   n + "Unison Spread", 0.0f, 1.0f, 0.5f);
        addFloat  (p, ids::osc (o, "detune"),   n + "Unison Detune", 0.0f, 1.0f, 0.25f);
        addChoice (p, ids::osc (o, "wavetable"),n + "Wavetable", wavetableNames(), 0);
        addFloat  (p, ids::osc (o, "position"), n + "WT Position", 0.0f, 1.0f, 1.0f);
        addChoice (p, ids::osc (o, "warpMode"), n + "Warp Mode", warpModeNames());
        addFloat  (p, ids::osc (o, "warp"),     n + "Warp",  0.0f, 1.0f, 0.0f);
        addChoice (p, ids::osc (o, "warpSrc"),  n + "Warp Source", warpSourceNames(), o == 0 ? 1 : 0);
        addFloat  (p, ids::osc (o, "phase"),    n + "Phase", 0.0f, 360.0f, 0.0f, 0.0f, 0.0f, " deg");
        addBool   (p, ids::osc (o, "on"),       n + "On", o == 0);            // start-up: only Osc A is on
        addFloat  (p, ids::osc (o, "level"),    n + "Level", 0.0f, 1.0f, o == 0 ? 0.8f : 0.0f);
        addFloat  (p, ids::osc (o, "pan"),      n + "Pan", -1.0f, 1.0f, 0.0f);
    }

    // ---- Sub oscillator ----
    addChoice (p, ids::subWave,   "Sub Waveform", { "SIN", "TRI", "SQ", "SAW", "PULSE" });
    addInt    (p, ids::subOctave, "Sub Octave", -4, 4, -1);
    addBool   (p, ids::subOn,     "Sub On", false);
    addFloat  (p, ids::subLevel,  "Sub Level", 0.0f, 1.0f, 0.0f);
    addFloat  (p, ids::subPan,    "Sub Pan", -1.0f, 1.0f, 0.0f);

    // ---- Noise oscillator ----
    addChoice (p, ids::noiseType,   "Noise Type", noiseTypeNames(), 0);
    addFloat  (p, ids::noiseCutoff, "Noise Filter", 20.0f, 20000.0f, 8000.0f, 1000.0f, 0.0f, " Hz");
    addBool   (p, ids::noiseHP,     "Noise HP", false);
    addBool   (p, ids::noiseLP,     "Noise LP", false);
    addFloat  (p, ids::noiseLevel,  "Noise Level", 0.0f, 1.0f, 0.0f);
    addBool   (p, ids::noiseOn,   "Noise On", false);
    addBool   (p, ids::noiseLoop, "Noise Sample Loop", true);
    addInt    (p, ids::noisePitch,  "Noise Pitch", -48, 48, 0);
    addFloat  (p, ids::noiseFine,   "Noise Fine", -100.0f, 100.0f, 0.0f, 0.0f, 0.0f, " ct");
    addFloat  (p, ids::noisePan,    "Noise Pan", -1.0f, 1.0f, 0.0f);

    // ---- Per-source routing matrix ----
    addChoice (p, ids::route ("oscA"),  "Route Osc A", routeNames(), 1);
    addChoice (p, ids::route ("oscB"),  "Route Osc B", routeNames(), 1);
    addChoice (p, ids::route ("oscC"),  "Route Osc C", routeNames(), 1);
    addChoice (p, ids::route ("sub"),   "Route Sub",   routeNames(), 1);
    addChoice (p, ids::route ("noise"), "Route Noise", routeNames(), 1);

    // ---- Dual DSP filters ----
    for (int f = 0; f < 2; ++f)
    {
        const juce::String n = "Filter " + juce::String (f + 1) + " ";
        addBool   (p, ids::filter (f, "on"),   n + "On", f == 0);
        addBool   (p, ids::filter (f, "keytrack"), n + "Key Track", false);
        addChoice (p, ids::filter (f, "type"), n + "Type", filterTypeNames(), 0);
        addFloat  (p, ids::filter (f, "cutoff"), n + "Cutoff", 20.0f, 20000.0f, 20000.0f, 1000.0f, 0.0f, " Hz");
        addFloat  (p, ids::filter (f, "res"),    n + "Resonance", 0.0f, 1.0f, 0.1f);
        addFloat  (p, ids::filter (f, "drive"),  n + "Drive", 0.0f, 1.0f, 0.0f);
        addFloat  (p, ids::filter (f, "mix"),    n + "Mix", 0.0f, 1.0f, 1.0f);
    }

    // ---- LFOs ----
    for (int i = 0; i < kNumLfos; ++i)
    {
        const juce::String n = "LFO " + juce::String (i + 1) + " ";
        addChoice (p, ids::lfo (i, "shape"), n + "Shape", { "Custom", "Sine", "Triangle", "Saw", "Square", "S&H" }, 0);   // default: Custom (draggable points; starts as a triangle) - also what Init uses
        addChoice (p, ids::lfo (i, "mode"),  n + "Mode",  { "Free", "Retrig", "Envelope" }, 1);
        addFloat  (p, ids::lfo (i, "rate"),  n + "Rate", 0.01f, 50.0f, 1.0f, 2.0f, 0.0f, " Hz");
        addFloat  (p, ids::lfo (i, "depth"), n + "Depth", 0.0f, 1.0f, 1.0f);
        addFloat  (p, ids::lfo (i, "phase"), n + "Phase", 0.0f, 1.0f, 0.0f);
        addBool   (p, ids::lfo (i, "sync"),  n + "Sync", false);
        addChoice (p, ids::lfo (i, "div"),   n + "Division", { "32 bar", "16 bar", "8 bar", "4 bar", "2 bar", "1/1", "1/2", "1/4", "1/8", "1/16", "1/32", "1/64" }, 7);
        addFloat  (p, ids::lfo (i, "smooth"),n + "Smooth", 0.0f, 1.0f, 0.0f);
    }

    // ---- Envelopes ----
    for (int i = 0; i < kNumEnvs; ++i)
    {
        const juce::String n = "Env " + juce::String (i + 1) + " ";
        addFloat (p, ids::env (i, "attack"),  n + "Attack",  0.0005f, 10.0f, 0.005f, 0.1f, 0.0f, " s");
        addFloat (p, ids::env (i, "decay"),   n + "Decay",   0.0005f, 10.0f, 0.3f,   0.3f, 0.0f, " s");
        addFloat (p, ids::env (i, "sustain"), n + "Sustain", 0.0f, 1.0f, 0.8f);
        addFloat (p, ids::env (i, "release"), n + "Release", 0.0005f, 10.0f, 0.2f,   0.3f, 0.0f, " s");
        addFloat (p, ids::env (i, "aCurve"),  n + "Attack Curve",  -1.0f, 1.0f, 0.0f);
        addFloat (p, ids::env (i, "dCurve"),  n + "Decay Curve",   -1.0f, 1.0f, 0.0f);
        addFloat (p, ids::env (i, "rCurve"),  n + "Release Curve", -1.0f, 1.0f, 0.0f);
    }

    // ---- Arpeggiator ----
    addBool   (p, ids::arpOn,      "Arp On", false);
    addChoice (p, ids::arpPattern, "Arp Pattern", { "Up", "Down", "Up/Down", "Down/Up", "Random", "As Played", "Chord", "Converge", "Diverge", "Pinky Up", "Thumb Up", "Double Up", "Double Down", "Zigzag", "Random Walk", "Octave Jump", "Cascade",
                                                 "Pattern", "Up+Down", "Down+Up", "Thumb UD", "Pinky UD", "Con+Diverge", "Rand No Dup", "Rand Drift", "Rand Once" });    // (the last 9 were appended: older presets keep their pattern)
    addInt    (p, ids::arpOctaves, "Arp Octaves", 1, 4, 1);
    addFloat  (p, ids::arpGate,    "Arp Gate",  0.05f, 1.0f, 0.8f);
    addFloat  (p, ids::arpSwing,   "Arp Swing", 0.0f, 1.0f, 0.0f);
    addChoice (p, ids::arpRate,    "Arp Rate", { "1/1", "1/2", "1/4", "1/8", "1/16", "1/32", "1/4T", "1/8T", "1/16T" }, 4);

    // ---- Mod matrix: kNumModSlots connections. The first kLegacyModSlots stay here; the others are appended at the end of the layout ----
    auto addModSlot = [&p] (int i)
    {
        const juce::String n = "Mod " + juce::String (i + 1) + " ";
        addChoice (p, ids::mod (i, "src"),    n + "Source", modSourceNames(), 0);
        addChoice (p, ids::mod (i, "dst"),    n + "Destination", modDestinationNames(), 0);
        addFloat  (p, ids::mod (i, "amount"), n + "Amount", -1.0f, 1.0f, 0.0f);
        addFloat  (p, ids::mod (i, "curve"),  n + "Curve",  -1.0f, 1.0f, 0.0f);
        addChoice (p, ids::mod (i, "type"),   n + "Type", { "Unipolar", "Bipolar" }, 1);
    };
    for (int i = 0; i < kLegacyModSlots; ++i) addModSlot (i);

    // ---- FX rack: kFxCopies instances of every effect type (slot = type + 12 * copy). A slot is part of the rack when "added" or "on" is set.
    const auto fxn = fxNames();
    for (int i = 0; i < kNumFxSlots; ++i)
    {
        const int type = fxTypeOf (i), copy = fxCopyOf (i);
        const juce::String label = fxn[type] + (copy > 0 ? " " + juce::String (copy + 1) : juce::String());
        addBool  (p, ids::fx (i, "on"),    label + " On", false);
        addFloat (p, ids::fx (i, "mix"),   label + " Mix", 0.0f, 1.0f, fxDefaultMix (i));
        addInt   (p, ids::fx (i, "order"), label + " Order", 0, kNumFxSlots - 1, i);
        addBool  (p, ids::fx (i, "added"), label + " In Rack", false);

        const auto& specs = fxSpecs (i);
        for (int k = 0; k < (int) specs.size(); ++k)
        {
            const auto& s = specs[(size_t) k];
            const juce::String id = ids::fxp (i, k), nm = label + " " + s.name;
            if (s.kind == FxParamSpec::Float)       addFloat (p, id, nm, s.lo, s.hi, s.def, s.skew, 0.0f, s.unit);
            else if (s.kind == FxParamSpec::Choice) addChoice (p, id, nm, s.choices, (int) s.def);
            else                                    addBool (p, id, nm, s.def > 0.5f);
        }
    }

    // ---- Per-key microtuning (one octave, propagated to all octaves) ----
    static const char* noteNames[] = { "C", "C#", "D", "D#", "E", "F", "F#", "G", "G#", "A", "A#", "B" };
    for (int i = 0; i < kNumMicroKeys; ++i)
        addFloat (p, ids::micro (i), juce::String ("Tune ") + noteNames[i], -100.0f, 100.0f, 0.0f, 0.0f, 1.0f, " ct");

    // ---- Mod matrix connections beyond the first kLegacyModSlots ----
    for (int i = kLegacyModSlots; i < kNumModSlots; ++i) addModSlot (i);

    // ---- Oscillator types (Wavetable / Multisample / Sample / Granular / Spectral) - appended last so older presets and host automation stay valid ----
    for (int o = 0; o < kNumOsc; ++o)
    {
        const juce::String n = juce::String ("Osc ") + juce::String::charToString ((juce::juce_wchar) ('A' + o)) + " ";
        addChoice (p, ids::osc (o, "type"),      n + "Type", oscTypeNames(), 0);
        addChoice (p, ids::osc (o, "loopMode"),  n + "Playback", loopModeNames(), 0);
        addFloat  (p, ids::osc (o, "loopStart"), n + "Loop Start", 0.0f, 100.0f, 0.0f, 0.0f, 0.0f, " %");
        addFloat  (p, ids::osc (o, "loopEnd"),   n + "Loop End",   0.0f, 100.0f, 100.0f, 0.0f, 0.0f, " %");
        addFloat  (p, ids::osc (o, "loopFade"),  n + "Loop / End Fade", 0.0f, 100.0f, 10.0f, 0.0f, 0.0f, " %");
        addFloat  (p, ids::osc (o, "loopFadeIn"), n + "Start Fade", 0.0f, 100.0f, 0.0f, 0.0f, 0.0f, " %");
        addChoice (p, ids::osc (o, "warp2Mode"), n + "Warp 2 Mode", warpModeNames(), 0);
        addFloat  (p, ids::osc (o, "warp2"),     n + "Warp 2", 0.0f, 1.0f, 0.0f);
        addChoice (p, ids::osc (o, "warp2Src"),  n + "Warp 2 Source", warpSourceNames(), o == 0 ? 1 : 0);
        addChoice (p, ids::osc (o, "specFilter"),n + "Spectral Filter", specFilterNames(), 0);
        addFloat  (p, ids::osc (o, "specCut"),   n + "Spectral Cut", 0.0f, 1.0f, 1.0f);
        addFloat  (p, ids::osc (o, "specMix"),   n + "Spectral Mix", 0.0f, 1.0f, 1.0f);
        addFloat  (p, ids::osc (o, "gDens"),     n + "Grain Density", 1.0f, 200.0f, 24.0f, 30.0f, 0.0f, " /s");
        addFloat  (p, ids::osc (o, "gLen"),      n + "Grain Length", 5.0f, 500.0f, 120.0f, 100.0f, 0.0f, " ms");
        addFloat  (p, ids::osc (o, "gOffset"),   n + "Grain Offset", -1.0f, 1.0f, 0.0f);
        addFloat  (p, ids::osc (o, "gDir"),      n + "Grain Direction", -1.0f, 1.0f, 1.0f);
        addFloat  (p, ids::osc (o, "gPitch"),    n + "Grain Pitch", -24.0f, 24.0f, 0.0f, 0.0f, 0.0f, " st");
        addFloat  (p, ids::osc (o, "gRand1"),    n + "Grain Rand Pos", 0.0f, 1.0f, 0.15f);
        addFloat  (p, ids::osc (o, "gRand2"),    n + "Grain Rand Dir", 0.0f, 1.0f, 0.0f);
        addFloat  (p, ids::osc (o, "gRand3"),    n + "Grain Rand Pitch", 0.0f, 1.0f, 0.0f);
    }
    // ---- ARP editor (transpose, playback, retrigger, velocity) and CLIP player settings - appended last ----
    addChoice (p, "arp_mode",       "Arp Mode", { "Arp", "Clip", "Chord" }, 0);      // what the held keys trigger: arpeggiator, clip player or chord memory (ON switches the selected one)
    addBool   (p, "clip_on",        "Clip On", false);
    addChoice (p, "arp_transpose",  "Arp Transpose Pattern", { "Up", "Down", "Up/Down", "Down/Up", "Random", "As Played", "Chord", "Converge", "Diverge", "Pinky Up", "Thumb Up", "Double Up", "Double Down", "Zigzag", "Random Walk", "Octave Jump", "Cascade",
                                                                 "Pattern", "Up+Down", "Down+Up", "Thumb UD", "Pinky UD", "Con+Diverge", "Rand No Dup", "Rand Drift", "Rand Once" }, 0);
    addInt    (p, "arp_shift",      "Arp Transpose Shift", -24, 24, 0);
    addInt    (p, "arp_range",      "Arp Transpose Range", 0, 12, 0);
    addBool   (p, "arp_latch",      "Arp Latch", false);
    addBool   (p, "arp_thru",       "Arp Thru", false);
    addInt    (p, "arp_offset",     "Arp Offset", 0, 15, 0);
    addInt    (p, "arp_repeats",    "Arp Repeats", 1, 33, 33);
    addInt    (p, "arp_chance",     "Arp Chance", 0, 100, 100);
    addBool   (p, "arp_retrigLaunch", "Arp Retrigger On Launch", true);
    addBool   (p, "arp_retrigNote", "Arp Retrigger On Note", false);
    addBool   (p, "arp_retrigFirst","Arp Retrigger First Note Only", false);
    addChoice (p, "arp_retrigRate", "Arp Retrigger Rate", { "Off", "1 Bar", "1/2", "1/4", "1/8", "1/16" }, 0);
    addBool   (p, "arp_velRetrig",  "Arp Velocity Ramp", false);
    addFloat  (p, "arp_velDecay",   "Arp Velocity Decay", 0.0f, 100.0f, 30.0f, 0.0f, 0.0f, " %");
    addFloat  (p, "arp_velTarget",  "Arp Velocity Target", 0.0f, 100.0f, 100.0f, 0.0f, 0.0f, " %");
    addChoice (p, "arp_launchQ",    "Arp Launch Quantize", { "Off", "1/16", "1/8", "1/4", "1/2", "1 Bar" }, 1);
    addBool   (p, "arp_trip",       "Arp Triplet", false);
    addBool   (p, "arp_dot",        "Arp Dotted", false);
    addInt    (p, "clip_slot",      "Clip", 1, 12, 1);
    addBool   (p, "clip_mono",      "Clip Mono", true);
    addInt    (p, "clip_trans",     "Clip Transpose", -24, 24, 0);
    addChoice (p, "clip_mode",      "Clip Mode", { "Normal", "Reverse", "Ping-Pong" }, 0);
    addChoice (p, "clip_rate",      "Clip Rate", { "1/4x", "1/2x", "1x", "2x", "4x" }, 2);
    addChoice (p, "clip_launchQ",   "Clip Launch Quantize", { "Off", "1/16", "1/8", "1/4", "1/2", "1 Bar" }, 1);
    addChoice (p, "clip_kbSpan",    "Clip Key Span", { "Off", "Fixed pitch" }, 0);
    addBool   (p, "clip_retrig",    "Clip Retrig", false);
    addBool   (p, "clip_veloTrig",  "Clip Velo Trig", false);
    addBool   (p, "clip_noteGate",  "Clip Note Gate", true);
    addBool   (p, "clip_recReplace","Clip Record Replace", false);    // false = overdub (add notes), true = replace the notes the loop passes while recording
    addBool   (p, "chord_on",       "Chord Memory", false);
    addInt    (p, "chord_slot",     "Chord Memory Slot", 1, 16, 1);

    // ---- Filter mix of every source: 0 = only Filter 1, 0.5 = both, 1 = only Filter 2 (used by the route "Filter Mix") ----
    for (const char* src : { "oscA", "oscB", "oscC", "sub", "noise" })
        addFloat (p, ids::route (juce::String (src) + "_mix"), juce::String ("Filter Mix ") + src, 0.0f, 1.0f, 0.5f);

    return { p.begin(), p.end() };
}

} // namespace nusynth
