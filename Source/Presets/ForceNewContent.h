#pragma once
// The AI sound designers (online model AND offline keyword designer) must use the NEW content: the Serum-style wavetables and the
// Sample / Granular / Spectral oscillators. This post-processes a finished payload ({"params": {...}, "shapes": {...}}) so that it always does.
#include <juce_core/juce_core.h>
#include <map>
#include <vector>
#include "Parameters/ParameterIDs.h"
#include "Parameters/ParameterLayout.h"
#include "DSP/Wavetables.h"
#include "DSP/WavetableCatalog.h"
#include "DSP/SampleLibrary.h"

namespace nusynth
{
namespace force
{
inline bool hasAny (const juce::String& s, std::initializer_list<const char*> words)
{
    for (auto* w : words) if (s.contains (w)) return true;
    return false;
}

inline float num (juce::DynamicObject& p, const juce::String& id, float fallback)
{
    const auto v = p.getProperty (id);
    return v.isVoid() || v.isString() ? fallback : (float) v;
}
}

/** Generating the same prompt again must not give the same filter: the filter types used for a prompt are remembered (this session) and a repeat is replaced
    by another type that fits the kind of sound. Changes `payload` in place. */
inline void forceVariety (juce::var& payload, const juce::String& promptIn, juce::Random& rng)
{
    static std::map<juce::String, std::vector<int>> used;
    static juce::CriticalSection cs;
    auto* root = payload.getDynamicObject();
    if (root == nullptr) return;
    auto* params = root->getProperty ("params").getDynamicObject();
    if (params == nullptr) return;
    const auto prompt = promptIn.toLowerCase().trim();
    using force::hasAny;
    const auto names = filterTypeNames();

    std::vector<int> pool;
    if (hasAny (prompt, { "vocal", "voice", "choir", "vox", "vowel", "speak", "talk" }))             pool = { 18, 19, 20, 29, 5, 2, 10, 12 };
    else if (hasAny (prompt, { "pluck", "bell", "metal", "harp", "glass", "string", "kalimba" }))   pool = { 0, 1, 5, 21, 22, 23, 27, 10, 14, 24 };
    else if (hasAny (prompt, { "bass", "sub", "808", "growl", "wobble" }))                           pool = { 0, 1, 2, 3, 4, 5, 26, 27, 11, 13 };
    else                                                                                            pool = { 0, 1, 2, 3, 4, 5, 26, 10, 11, 12, 13, 14, 24, 25, 6, 9, 21, 22, 23, 27 };

    auto current = [&]
    {
        const auto v = params->getProperty (ids::filter (0, "type"));
        if (v.isString()) return names.indexOf (v.toString());
        return v.isVoid() ? 0 : (int) v;
    };

    const juce::ScopedLock lock (cs);
    auto& hist = used[prompt];
    int t = current();
    if (std::find (hist.begin(), hist.end(), t) != hist.end())            // the same filter as an earlier generation of this prompt -> take another one
    {
        std::vector<int> free;
        for (int c : pool) if (std::find (hist.begin(), hist.end(), c) == hist.end()) free.push_back (c);
        if (free.empty()) { hist.clear(); for (int c : pool) if (c != t) free.push_back (c); }
        if (! free.empty()) t = free[(size_t) rng.nextInt ((int) free.size())];
        params->setProperty (ids::filter (0, "type"), names[t]);
        params->setProperty (ids::filter (0, "on"), 1.0f);
    }
    hist.push_back (t);
    if (hist.size() > 12) hist.erase (hist.begin());
}

/** Changes `payload` in place. Safe to call from any thread. */
inline void forceNewContent (juce::var& payload, const juce::String& promptIn, juce::Random& rng)
{
    auto* root = payload.getDynamicObject();
    if (root == nullptr) return;
    auto* params = root->getProperty ("params").getDynamicObject();
    if (params == nullptr) return;
    const auto prompt = promptIn.toLowerCase();
    using force::hasAny;

    juce::DynamicObject* shapes = root->getProperty ("shapes").getDynamicObject();
    if (shapes == nullptr) { shapes = new juce::DynamicObject(); root->setProperty ("shapes", juce::var (shapes)); }

    const auto names = wavetableNames();
    auto tableIndexOf = [&names] (const juce::var& v) -> int
    {
        if (v.isString()) return names.indexOf (v.toString());
        return v.isVoid() ? 0 : (int) v;
    };
    auto isOn = [&] (int o) { return force::num (*params, ids::osc (o, "on"), o == 0 ? 1.0f : 0.0f) > 0.5f; };
    auto typeOf = [&] (int o)
    {
        const auto v = params->getProperty (ids::osc (o, "type"));
        if (v.isString()) return oscTypeNames().indexOf (v.toString());
        return v.isVoid() ? 0 : (int) v;
    };

    // ------------------------------------------------------------------ 1. new wavetables
    const bool vowelish = hasAny (prompt, { "vocal", "vowel", "choir", "voice", "vox", "speak", "talk", "formant", "human" });
    const bool spectralish = hasAny (prompt, { "glass", "bell", "metal", "spectral", "airy", "ethereal", "shimmer", "texture", "crystal", "ice" });
    const bool digitalish = hasAny (prompt, { "digital", "bright", "lead", "fm", "hard", "aggressive", "edm", "dubstep", "growl", "pluck" });
    int wantGroup = vowelish ? 3 : (spectralish ? 2 : (digitalish ? 1 : 0));          // catalog groups: 0 Analog+, 1 Digital+, 2 Spectral+, 3 Vowel+

    auto randomNewTable = [&] (int group) -> juce::String
    {
        const int from = catalog::waveGroupStart[group], to = catalog::waveGroupStart[group + 1];
        if (to <= from) return names[WavetableBank::kFirstExtra + rng.nextInt (catalog::kExtraWaves)];
        return names[WavetableBank::kFirstExtra + from + rng.nextInt (to - from)];
    };

    std::vector<std::pair<float, int>> wtOscs;                       // (level, osc) of the active wavetable oscillators
    int newCount = 0;
    for (int o = 0; o < 3; ++o)
    {
        if (! isOn (o) || typeOf (o) != 0) continue;
        wtOscs.push_back ({ force::num (*params, ids::osc (o, "level"), 0.8f), o });
        if (tableIndexOf (params->getProperty (ids::osc (o, "wavetable"))) >= WavetableBank::kFirstExtra) ++newCount;
    }
    std::sort (wtOscs.begin(), wtOscs.end(), [] (const auto& a, const auto& b) { return a.first > b.first; });
    const int wantNew = (int) (wtOscs.size() + 1) / 2;               // at least half of the wavetable oscillators use a NEW table
    for (const auto& e : wtOscs)
    {
        if (newCount >= wantNew) break;
        if (tableIndexOf (params->getProperty (ids::osc (e.second, "wavetable"))) >= WavetableBank::kFirstExtra) continue;
        params->setProperty (ids::osc (e.second, "wavetable"), randomNewTable (wantGroup));
        wantGroup = (wantGroup + 1 + rng.nextInt (3)) % catalog::kNumWaveGroups;           // the next one comes from another family
        ++newCount;
    }

    // ------------------------------------------------------------------ 2. Sample / Granular / Spectral oscillator
    const auto samples = SampleLibrary::get().samples();
    if (samples.empty()) return;

    auto already = [&]
    {
        for (int o = 0; o < 3; ++o) if (isOn (o) && typeOf (o) >= 1) return true;
        return false;
    };
    // the model may already have chosen sample oscillators: only make sure each has a sample
    auto pickSample = [&] () -> const SampleLibrary::Sample&
    {
        std::vector<const SampleLibrary::Sample*> pool;
        auto cat = [&] (std::initializer_list<const char*> cats)
        {
            for (const auto& s : samples) for (auto* c : cats) if (s.category.equalsIgnoreCase (c)) { pool.push_back (&s); break; }
        };
        if (hasAny (prompt, { "vocal", "voice", "choir", "vox", "aah", "ooh", "human" }))                        cat ({ "Vox" });
        else if (hasAny (prompt, { "bass", "sub", "808", "303" }))                                                cat ({ "Bass" });
        else if (hasAny (prompt, { "pluck", "guitar", "harp", "saz", "oud", "string", "banjo" }))                 cat ({ "Plucked" });
        else if (hasAny (prompt, { "piano", "key", "rhodes", "organ", "epiano" }))                                cat ({ "Keys", "Piano" });
        else if (hasAny (prompt, { "flute", "wind", "ney", "reed", "duduk", "woody", "wooden" }))                 cat ({ "Flute", "Wooden" });
        else if (hasAny (prompt, { "violin", "cello", "bowed", "orchestra", "strings" }))                         cat ({ "Bowed" });
        else if (hasAny (prompt, { "brass", "trumpet", "horn", "clarinet" }))                                     cat ({ "Brass" });
        else if (hasAny (prompt, { "fx", "sfx", "riser", "noise", "texture", "ambient", "atmos", "space", "drone" })) cat ({ "SFX", "Spatial", "Noises" });
        if (pool.empty()) for (const auto& s : samples) if (! s.category.equalsIgnoreCase ("Noises")) pool.push_back (&s);
        if (pool.empty()) for (const auto& s : samples) pool.push_back (&s);
        return *pool[(size_t) rng.nextInt ((int) pool.size())];
    };

    auto chooseType = [&] () -> int
    {
        if (hasAny (prompt, { "pad", "ambient", "texture", "atmos", "cloud", "drone", "granular", "soundscape", "evolving", "cinematic" })) return rng.nextFloat() < 0.65f ? 2 : 3;
        if (hasAny (prompt, { "vocal", "choir", "glass", "spectral", "bell", "airy", "ethereal", "whisper", "shimmer" }))                   return rng.nextFloat() < 0.65f ? 3 : 2;
        if (hasAny (prompt, { "pluck", "piano", "key", "guitar", "bass", "flute", "stab", "pitched", "lead", "brass" }))                     return rng.nextFloat() < 0.7f ? 1 : 3;
        const float r = rng.nextFloat();
        return r < 0.34f ? 1 : (r < 0.67f ? 2 : 3);
    };

    auto configure = [&] (int o, int type, bool newlyAdded)
    {
        params->setProperty (ids::osc (o, "type"), oscTypeNames()[type]);
        if (shapes->getProperty (ids::osc (o, "sampleId")).toString().isEmpty())
            shapes->setProperty (ids::osc (o, "sampleId"), pickSample().id);
        const bool sustained = hasAny (prompt, { "pad", "ambient", "drone", "string", "choir", "sustain", "evolving", "atmos", "lush" });
        if (! params->hasProperty (ids::osc (o, "loopMode")))
            params->setProperty (ids::osc (o, "loopMode"), type == 2 ? "Hold" : (sustained ? "Loop" : "One-Shot"));
        if (! params->hasProperty (ids::osc (o, "position")))
            params->setProperty (ids::osc (o, "position"), type == 2 ? 0.1f + 0.6f * rng.nextFloat() : (type == 3 ? 0.5f * rng.nextFloat() : 0.0f));
        if (type == 2)
        {
            if (! params->hasProperty (ids::osc (o, "gDens")))  params->setProperty (ids::osc (o, "gDens"), 14.0f + 60.0f * rng.nextFloat());
            if (! params->hasProperty (ids::osc (o, "gLen")))   params->setProperty (ids::osc (o, "gLen"), 60.0f + 220.0f * rng.nextFloat());
            if (! params->hasProperty (ids::osc (o, "gRand1"))) params->setProperty (ids::osc (o, "gRand1"), 0.1f + 0.35f * rng.nextFloat());
        }
        if (type == 3 && ! params->hasProperty (ids::osc (o, "specFilter"))) params->setProperty (ids::osc (o, "specFilter"), rng.nextBool() ? "Low Pass" : "Band Pass");
        if (newlyAdded)
        {
            params->setProperty (ids::osc (o, "on"), 1.0f);
            params->setProperty (ids::osc (o, "level"), 0.4f + 0.2f * rng.nextFloat());
            params->setProperty (ids::osc (o, "pan"), (o == 1 ? -0.25f : 0.25f) * rng.nextFloat());
        }
    };

    bool any = false;
    for (int o = 0; o < 3; ++o)
        if (isOn (o) && typeOf (o) >= 1) { configure (o, typeOf (o), false); any = true; }
    if (any) return;

    // none yet: ANY of the three oscillators can become the sample / granular / spectral one (A, B or C, chosen at random).
    // An oscillator that is off is switched on; one that is already on keeps its level and changes its type.
    int order[3] = { 0, 1, 2 };
    for (int i = 2; i > 0; --i) std::swap (order[i], order[rng.nextInt (i + 1)]);
    const int firstType = chooseType();
    configure (order[0], firstType, ! isOn (order[0]));
    if (rng.nextFloat() < 0.45f)                                     // sometimes a second one, with another type
    {
        int t2 = chooseType();
        if (t2 == firstType) t2 = 1 + (t2 % 3);
        configure (order[1], t2, ! isOn (order[1]));
    }
}
}
