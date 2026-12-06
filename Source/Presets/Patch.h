#pragma once
#include <juce_audio_processors/juce_audio_processors.h>
#include <initializer_list>
#include <utility>
#include <vector>
#include "Parameters/ParameterIDs.h"
#include "Parameters/FxSpecs.h"
#include "DSP/SharedData.h"

namespace nusynth
{
/** A sound described as a list of parameter assignments (later entries override earlier ones).
    Used by the factory presets AND the offline "AI" sound designer. */
class Patch
{
public:
    void n (const juce::String& id, float v) { nums.push_back ({ id, v }); }
    void c (const juce::String& id, const juce::String& choice) { choices.push_back ({ id, choice }); }
    void c_set (const juce::String& id, const juce::String& choice) { c (id, choice); }

    float get (const juce::String& id, float fallback) const
    {
        for (auto it = nums.rbegin(); it != nums.rend(); ++it) if (it->first == id) return it->second;
        return fallback;
    }

    // ---------------------------------------------------------------- oscillators
    void osc (int o, const char* wavetable, float level, int semis = 0, float fine = 0.0f, int unison = 1,
              float detune = 0.25f, float spread = 0.5f, float position = 0.7f, float pan = 0.0f)
    {
        c (ids::osc (o, "wavetable"), wavetable);
        n (ids::osc (o, "on"), 1.0f);               // (B / C / sub / noise are off by default: a designed patch switches on what it uses)
        n (ids::osc (o, "level"), level);       n (ids::osc (o, "pitch"), (float) semis);   n (ids::osc (o, "fine"), fine);
        n (ids::osc (o, "unison"), (float) unison); n (ids::osc (o, "detune"), detune);    n (ids::osc (o, "spread"), spread);
        n (ids::osc (o, "position"), position); n (ids::osc (o, "pan"), pan);
    }
    void warp (int o, const char* mode, float amount) { c (ids::osc (o, "warpMode"), mode); n (ids::osc (o, "warp"), amount); }
    void oscOff (int o) { n (ids::osc (o, "level"), 0.0f); }

    void sub (const char* wave, float level, int octave = -1, float pan = 0.0f)
    { c (ids::subWave, wave); n (ids::subOn, 1.0f); n (ids::subLevel, level); n (ids::subOctave, (float) octave); n (ids::subPan, pan); }

    void noise (const char* type, float level, float cutoff = 8000.0f, bool lp = true, bool hp = false, int pitch = 0, float pan = 0.0f)
    {
        c (ids::noiseType, type); n (ids::noiseOn, 1.0f); n (ids::noiseLevel, level); n (ids::noiseCutoff, cutoff);
        n (ids::noiseLP, lp ? 1.0f : 0.0f); n (ids::noiseHP, hp ? 1.0f : 0.0f); n (ids::noisePitch, (float) pitch); n (ids::noisePan, pan);
    }

    // ---------------------------------------------------------------- filters / routing
    void filter (int f, const char* type, float cutoff, float res, float drive = 0.0f, float mix = 1.0f, bool on = true)
    {
        c (ids::filter (f, "type"), type); n (ids::filter (f, "cutoff"), cutoff); n (ids::filter (f, "res"), res);
        n (ids::filter (f, "drive"), drive); n (ids::filter (f, "mix"), mix); n (ids::filter (f, "on"), on ? 1.0f : 0.0f);
    }
    /** source: oscA, oscB, oscC, sub, noise ; routing: "Bypass", "Filter 1", "Filter 2", "Parallel (1+2)", "Series (1 > 2)" */
    void route (const char* source, const char* routing) { c (ids::route (source), routing); }
    void routeAll (const char* routing) { for (auto* s : { "oscA", "oscB", "oscC", "sub", "noise" }) route (s, routing); }

    // ---------------------------------------------------------------- modulators
    void env (int e, float a, float d, float s, float r)
    { n (ids::env (e, "attack"), a); n (ids::env (e, "decay"), d); n (ids::env (e, "sustain"), s); n (ids::env (e, "release"), r); }
    void envCurve (int e, float ac, float dc, float rc) { n (ids::env (e, "aCurve"), ac); n (ids::env (e, "dCurve"), dc); n (ids::env (e, "rCurve"), rc); }

    void lfo (int l, const char* shape, float rate, float depth = 1.0f, bool sync = false, const char* div = "1/4", float smooth = 0.0f)
    {
        c (ids::lfo (l, "shape"), shape); n (ids::lfo (l, "rate"), rate); n (ids::lfo (l, "depth"), depth);
        n (ids::lfo (l, "sync"), sync ? 1.0f : 0.0f); c (ids::lfo (l, "div"), div); n (ids::lfo (l, "smooth"), smooth);
    }

    /** a named value stored in the plugin state (e.g. the names of the macros) */
    void stateProp (const juce::String& name, const juce::String& value) { shapes.push_back ({ name, value }); }
    void macroName (int index, const juce::String& name) { stateProp ("macroName" + juce::String (index + 1), name); }

    /** free-form LFO shape (the "Custom" shape of this LFO) */
    void lfoCustom (int l, const LfoCustom& c) { shapes.push_back ({ "lfoShape" + juce::String (l + 1), c.toString() }); c_set (ids::lfo (l, "shape"), "Custom"); }

    /** source names: "LFO 1".."LFO 3", "Env 1".."Env 3", "Velocity", "Key", "Mod Wheel", "Aftertouch", "Random".
        destination names: as listed in the MATRIX tab (e.g. "Filter 1 Cutoff", "Osc A Position"). */
    void mod (const char* source, const char* dest, float amount, bool bipolar, float curve = 0.0f)
    {
        if (slot >= kNumModSlots) return;
        c (ids::mod (slot, "src"), source); c (ids::mod (slot, "dst"), dest);
        n (ids::mod (slot, "amount"), amount); n (ids::mod (slot, "curve"), curve); n (ids::mod (slot, "type"), bipolar ? 1.0f : 0.0f);
        ++slot;
    }
    int freeSlots() const { return kNumModSlots - slot; }
    int slotsUsed() const { return slot; }

    // ---------------------------------------------------------------- effects
    static int fxParamIndex (int fxIdx, const char* name)
    {
        const auto& sp = fxSpecs (fxIdx);
        for (int k = 0; k < (int) sp.size(); ++k) if (sp[(size_t) k].name == name) return k;
        return -1;
    }
    /** Effect index as the presets / sound designer know it (0..10). Index 9 (the old analog compressor) is now the "Single" mode of the second
        Compressor slot (the first one is the OTT compressor, index 7). */
    static int fxSlot (int idx) { return idx == 9 ? 7 + kNumFxTypes : idx; }

    void fx (int idx, float mix, std::initializer_list<std::pair<const char*, float>> params = {})
    {
        const bool analog = idx == 9;
        const int slot = fxSlot (idx);
        n (ids::fx (slot, "on"), 1.0f); n (ids::fx (slot, "added"), 1.0f); n (ids::fx (slot, "mix"), mix);
        if (analog) c (ids::fxp (slot, 6), "Single");
        for (const auto& pr : params)
        {
            const char* nm = (analog && juce::String (pr.first) == "Gain") ? "Makeup" : pr.first;
            const int k = fxParamIndex (slot, nm);
            if (k >= 0) n (ids::fxp (slot, k), pr.second);
        }
    }
    void fxChoice (int idx, const char* param, const char* choice)
    {
        const int slot = fxSlot (idx);
        const int k = fxParamIndex (slot, param);
        if (k >= 0) c (ids::fxp (slot, k), choice);
    }
    /** dist -> eq -> ott -> phaser -> flanger -> chorus -> delay -> reverb -> limiter */
    void standardChain()
    {
        // fx index -> position:  dist, eq, analog comp, OTT, phaser, flanger, chorus, delay, reverb, limiter
        static const int order[10] = { 8, 7, 6, 5, 4, 0, 1, 3, 9, 2 };
        for (int i = 0; i < 10; ++i) n (ids::fx (fxSlot (i), "order"), (float) order[i]);
    }

    // ---------------------------------------------------------------- arp / play
    void arp (bool on, const char* pattern, const char* rate, int octaves, float gate, float swing)
    {
        n (ids::arpOn, on ? 1.0f : 0.0f); c (ids::arpPattern, pattern); c (ids::arpRate, rate);
        n (ids::arpOctaves, (float) octaves); n (ids::arpGate, gate); n (ids::arpSwing, swing);
    }
    void play (const char* mode, float glideMs = 0.0f, int voices = 16)
    { c (ids::playMode, mode); n (ids::glideTime, glideMs); n (ids::maxVoices, (float) voices); }

    // ---------------------------------------------------------------- export
    juce::var toVar() const
    {
        auto* params = new juce::DynamicObject();
        for (const auto& e : nums)    params->setProperty (juce::Identifier (e.first), e.second);
        for (const auto& e : choices) params->setProperty (juce::Identifier (e.first), e.second);
        auto* root = new juce::DynamicObject();
        root->setProperty ("params", juce::var (params));
        if (! shapes.empty())
        {
            auto* sh = new juce::DynamicObject();
            for (const auto& e : shapes) sh->setProperty (juce::Identifier (e.first), e.second);
            root->setProperty ("shapes", juce::var (sh));
        }
        return juce::var (root);
    }

private:
    std::vector<std::pair<juce::String, float>> nums;
    std::vector<std::pair<juce::String, juce::String>> choices;
    std::vector<std::pair<juce::String, juce::String>> shapes;
    int slot = 0;
};

/** Resets the synth to defaults (keeps master volume and master tune; micro-tuning and macro names are reset), then applies the payload. Message thread only. */
inline void applyPatchVar (juce::AudioProcessorValueTreeState& apvts, const juce::var& payload)
{
    auto* root = payload.getDynamicObject();
    if (root == nullptr) return;
    auto* params = root->getProperty ("params").getDynamicObject();
    if (params == nullptr) return;

    for (int l = 0; l < kNumLfos; ++l) apvts.state.removeProperty ("lfoShape" + juce::String (l + 1), nullptr);
    for (int m = 0; m < kNumMacros; ++m) apvts.state.removeProperty ("macroName" + juce::String (m + 1), nullptr);
    for (int o = 0; o < kNumOsc; ++o) apvts.state.removeProperty (ids::osc (o, "sampleId"), nullptr);      // (the AI / a preset picks its own sample)
    // INIT / a new sound starts blank: nothing of the editors survives (arp step grid, chord memory slots, clips, arp slots)
    for (const char* k : { "arpSteps", "chordMem", "clipData", "arpSlotCur", "editorPresetArp", "editorPresetClip", "editorPresetChord" }) apvts.state.removeProperty (k, nullptr);
    for (int i = 0; i < 12; ++i) apvts.state.removeProperty ("arpSlot" + juce::String (i), nullptr);

    for (auto* ap : apvts.processor.getParameters())
        if (auto* withId = dynamic_cast<juce::AudioProcessorParameterWithID*> (ap))
        {
            const auto& pid = withId->paramID;
            if (pid == ids::masterGainDb || pid == ids::masterTune) continue;      // (micro-tuning IS reset with every preset)
            ap->setValueNotifyingHost (ap->getDefaultValue());
        }

    for (const auto& nv : params->getProperties())
    {
        auto* param = apvts.getParameter (nv.name.toString());
        if (param == nullptr) continue;

        float real;
        if (nv.value.isString())
        {
            auto* choice = dynamic_cast<juce::AudioParameterChoice*> (param);
            if (choice == nullptr) continue;
            const int idx = choice->choices.indexOf (nv.value.toString());
            if (idx < 0) continue;
            real = (float) idx;
        }
        else real = (float) nv.value;

        param->setValueNotifyingHost (param->convertTo0to1 (real));
    }

    if (auto* sh = root->getProperty ("shapes").getDynamicObject())
        for (const auto& nv : sh->getProperties())
            apvts.state.setProperty (nv.name, nv.value, nullptr);
}
}
