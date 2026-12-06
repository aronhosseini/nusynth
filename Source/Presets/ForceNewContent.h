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
#include "DSP/ChordMemory.h"
#include "DSP/ClipData.h"
#include "DSP/ArpSteps.h"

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

/** Chord named in a prompt ("c minor 7", "Fmaj9", "dim", "sus4", "a 13th chord" ...) -> index of the chord bank, or -1. */
inline int chordFromPrompt (const juce::String& promptIn)
{
    static const std::vector<std::pair<const char*, const char*>> aliases = {
        { "maj13", "maj13" }, { "maj11", "maj11" }, { "maj9", "maj9" }, { "major 9", "maj9" }, { "major ninth", "maj9" }, { "maj7#11", "maj7#11" }, { "maj7", "maj7" }, { "major 7", "maj7" }, { "major7", "maj7" },
        { "mmaj7", "mMaj7" }, { "m13", "m13" }, { "min13", "m13" }, { "m11", "m11" }, { "min11", "m11" }, { "m9", "m9" }, { "min9", "m9" }, { "minor 9", "m9" }, { "m7b5", "m7b5 (half dim)" },
        { "half dim", "m7b5 (half dim)" }, { "m7", "m7" }, { "min7", "m7" }, { "minor 7", "m7" }, { "minor7", "m7" }, { "dim7", "dim7" }, { "diminished", "Diminished" }, { "dim", "Diminished" },
        { "augmented", "Augmented" }, { "aug", "Augmented" }, { "7sus4", "7sus4" }, { "sus4", "Sus4" }, { "sus2", "Sus2" }, { "add9", "add9" }, { "6/9", "6/9" }, { "minor 6", "m6" }, { "m6", "m6" },
        { "13th", "13" }, { "13", "13" }, { "11th", "11" }, { "11", "11" }, { "9th", "9" }, { "ninth", "9" }, { "9", "9" }, { "dominant 7", "7" }, { "dominant", "7" }, { "7th", "7" }, { "seventh", "7" },
        { "7", "7" }, { "6", "6" }, { "major", "Major" }, { "minor", "Minor" }, { "power chord", "Power (5)" }, { "quartal", "Quartal (stacked 4ths)" } };
    const auto prompt = promptIn.toLowerCase();
    auto alnum = [] (juce::juce_wchar c) { return juce::CharacterFunctions::isLetterOrDigit (c); };
    for (const auto& a : aliases)
    {
        const juce::String alias (a.first);
        int pos = 0;
        while ((pos = prompt.indexOf (pos, alias)) >= 0)
        {
            const int end = pos + alias.length();
            const bool afterOk = end >= prompt.length() || ! alnum (prompt[end]);
            bool beforeOk = pos == 0 || ! alnum (prompt[pos - 1]);
            if (! beforeOk && juce::CharacterFunctions::isLetter (alias[0]) && pos >= 1 && juce::String ("abcdefg#").containsChar (prompt[pos - 1])
                && (pos == 1 || ! alnum (prompt[pos - 2]))) beforeOk = true;                       // a root note in front: "cm7", "f#dim"
            if (afterOk && beforeOk)
            {
                const auto& bank = chordBank();
                for (int i = 0; i < (int) bank.size(); ++i) if (juce::String (bank[(size_t) i].name) == juce::String (a.second)) return i;
            }
            ++pos;
        }
    }
    return -1;
}

/** Uses the features of the synth that a sound did not use: play mode + porta, ARP / CLIP / CHORD (a chord named in the prompt is put into the chord memory),
    second warp, unison. Exactly one of ARP / CLIP / CHORD is the key mode. */
inline void forceFeatures (juce::var& payload, const juce::String& promptIn, juce::Random& rng)
{
    auto* root = payload.getDynamicObject();
    if (root == nullptr) return;
    auto* params = root->getProperty ("params").getDynamicObject();
    if (params == nullptr) return;
    juce::DynamicObject* shapes = root->getProperty ("shapes").getDynamicObject();
    if (shapes == nullptr) { shapes = new juce::DynamicObject(); root->setProperty ("shapes", juce::var (shapes)); }
    const auto prompt = promptIn.toLowerCase();
    using force::hasAny;

    // ---------------------------------------------------------------- 1. play mode + porta
    const bool glidey = hasAny (prompt, { "legato", "glide", "portamento", "slide", "porta" });
    const bool monoish = hasAny (prompt, { "bass", "lead", "solo", "mono", "growl", "acid", "sub" });
    const bool polyish = hasAny (prompt, { "pad", "chord", "piano", "keys", "pluck", "strings", "choir", "organ", "ensemble" });
    juce::String mode = "Poly";
    if (glidey) mode = "Legato";
    else if (monoish && ! polyish) mode = rng.nextFloat() < 0.6f ? "Mono" : "Legato";
    if (! params->hasProperty (ids::playMode) || glidey || monoish)
        params->setProperty (ids::playMode, mode);
    if (mode != "Poly" && ! params->hasProperty (ids::glideTime))
    {
        params->setProperty (ids::glideTime, 25.0f + 120.0f * rng.nextFloat());
        params->setProperty ("porta_always", rng.nextBool() ? 1.0f : 0.0f);
    }

    // ---------------------------------------------------------------- 2. ARP | CLIP | CHORD
    const int named = chordFromPrompt (prompt);
    const bool wantChord = named >= 0 || hasAny (prompt, { "chord", "chords", "harmony", "triad" });
    const bool wantClip = hasAny (prompt, { "clip", "riff", "loop", "groove", "melody", "phrase", "pattern" });
    const bool wantArp = hasAny (prompt, { "arp", "arpeggio", "arpeggiated", "sequence", "sequenced", "pulse" });
    int pick = 0;                                                      // 0 none, 1 arp, 2 clip, 3 chord
    if (wantChord) pick = 3; else if (wantClip) pick = 2; else if (wantArp) pick = 1;
    else if (params->hasProperty (ids::arpOn) && (double) params->getProperty (ids::arpOn) > 0.5) pick = 1;
    else { const float r = rng.nextFloat(); pick = r < 0.20f ? 1 : (r < 0.32f ? 2 : (r < 0.44f ? 3 : 0)); }

    if (pick == 3)
    {
        ChordMemory cm;
        const auto& bank = chordBank();
        int first = named;
        if (first < 0) first = rng.nextInt ((int) bank.size());
        const juce::String group (bank[(size_t) first].group);
        std::vector<int> family;
        for (int i = 0; i < (int) bank.size(); ++i) if (juce::String (bank[(size_t) i].group) == group && i != first) family.push_back (i);
        cm.mask[0].store (chordMask (bank[(size_t) first].iv));
        for (int s = 1; s < ChordMemory::kSlots; ++s)
        {
            const int idx = (! family.empty() && rng.nextFloat() < 0.7f) ? family[(size_t) rng.nextInt ((int) family.size())] : rng.nextInt ((int) bank.size());
            cm.mask[(size_t) s].store (chordMask (bank[(size_t) idx].iv));
            cm.inv[(size_t) s].store (rng.nextFloat() < 0.2f ? 1 : 0);
        }
        shapes->setProperty ("chordMem", juce::String (cm.toString()));
        params->setProperty ("arp_mode", "Chord");
        params->setProperty ("chord_on", 1.0f);
        params->setProperty ("chord_slot", 1.0f);
        params->setProperty (ids::arpOn, 0.0f);
    }
    else if (pick == 2)
    {
        const bool minor = hasAny (prompt, { "minor", "dark", "sad", "moody" }) || (! hasAny (prompt, { "major", "happy", "bright" }) && rng.nextBool());
        const std::vector<int> scale = minor ? std::vector<int> { 0, 3, 5, 7, 10, 12, 15 } : std::vector<int> { 0, 2, 4, 7, 9, 12, 14 };
        Clip c;
        c.length = 4.0f;
        const int root = hasAny (prompt, { "bass", "sub" }) ? 48 : 60;
        const int style = hasAny (prompt, { "bass", "sub" }) ? 0 : (hasAny (prompt, { "arp" }) ? 1 : rng.nextInt (3));
        for (int i = 0; i < 16; ++i)
        {
            ClipNote n;
            n.vel = 85 + rng.nextInt (35);
            if (style == 0)      { if (i % 4 == 2 || i % 8 == 7) { n.start = (float) i * 0.25f; n.len = 0.22f; n.pitch = root + scale[(size_t) rng.nextInt (3)]; c.notes.push_back (n); } }
            else if (style == 1) { n.start = (float) i * 0.25f; n.len = 0.22f; n.pitch = root + scale[(size_t) ((i * 2) % 5)]; c.notes.push_back (n); }
            else if (rng.nextFloat() < 0.6f) { n.start = (float) i * 0.25f; n.len = rng.nextBool() ? 0.22f : 0.47f; n.pitch = root + scale[(size_t) rng.nextInt ((int) scale.size())]; c.notes.push_back (n); }
        }
        if (c.notes.empty()) { ClipNote n; n.start = 0.0f; n.len = 0.5f; n.pitch = root; n.vel = 100; c.notes.push_back (n); }
        ClipSet cs;
        cs.clips[0] = c;
        shapes->setProperty ("clipData", juce::String (cs.toString()));
        params->setProperty ("arp_mode", "Clip");
        params->setProperty ("clip_on", 1.0f);
        params->setProperty ("clip_slot", 1.0f);
        params->setProperty ("clip_rate", rng.nextFloat() < 0.75f ? 2.0f : 3.0f);          // 1x / 2x
        params->setProperty (ids::arpOn, 0.0f);
    }
    else if (pick == 1)
    {
        static const int patterns[] = { 0, 1, 2, 4, 9, 7, 20, 24, 18, 22 };
        params->setProperty ("arp_mode", "Arp");
        params->setProperty (ids::arpOn, 1.0f);
        if (! params->hasProperty (ids::arpPattern)) params->setProperty (ids::arpPattern, (double) patterns[rng.nextInt (10)]);
        if (! params->hasProperty (ids::arpRate))    params->setProperty (ids::arpRate, (double) (rng.nextFloat() < 0.6f ? 4 : 3));
        params->setProperty (ids::arpOctaves, (double) (1 + rng.nextInt (3)));
        params->setProperty (ids::arpGate, 0.45f + 0.45f * rng.nextFloat());
        params->setProperty (ids::arpSwing, rng.nextFloat() < 0.3f ? 0.3f * rng.nextFloat() : 0.0f);
        if (rng.nextFloat() < 0.3f) { params->setProperty ("arp_range", (double) (1 + rng.nextInt (3))); params->setProperty ("arp_shift", (double) (rng.nextBool() ? 12 : 7)); }
        ArpSteps st;                                                 // accent / mute pattern of the step grid
        for (int i = 0; i < 16; ++i) { st.vel[(size_t) i].store (60 + rng.nextInt (68)); st.mute[(size_t) i].store (rng.nextFloat() < 0.12f); }
        st.vel[0].store (127); st.mute[0].store (false);
        shapes->setProperty ("arpSteps", juce::String (st.toString()));
    }
    else params->setProperty (ids::arpOn, 0.0f);

    // ---------------------------------------------------------------- 3. second warp slot and unison on the wavetable oscillators
    const auto warps = warpModeNames();
    for (int o = 0; o < 3; ++o)
    {
        const bool on = force::num (*params, ids::osc (o, "on"), o == 0 ? 1.0f : 0.0f) > 0.5f;
        if (! on) continue;
        const auto tv = params->getProperty (ids::osc (o, "type"));
        const int type = tv.isString() ? oscTypeNames().indexOf (tv.toString()) : (tv.isVoid() ? 0 : (int) tv);
        if (! params->hasProperty (ids::osc (o, "warp2Mode")) && warps.size() > 1 && rng.nextFloat() < 0.45f)
        {
            params->setProperty (ids::osc (o, "warp2Mode"), warps[1 + rng.nextInt (warps.size() - 1)]);
            params->setProperty (ids::osc (o, "warp2"), 0.1f + 0.4f * rng.nextFloat());
        }
        if (type == 0 && ! params->hasProperty (ids::osc (o, "unison")) && rng.nextFloat() < 0.6f)
        {
            params->setProperty (ids::osc (o, "unison"), (double) (2 + rng.nextInt (5)));
            params->setProperty (ids::osc (o, "detune"), 0.12f + 0.35f * rng.nextFloat());
        }
    }
}

/** Every generated sound used the same recipe: an LFO on the filter cut-off at a similar rate. This randomises the LFO rates (by the kind of sound), moves
    most LFO -> cut-off routings to other destinations (position, warp, pan, resonance ...) and picks ONE filter modulation method per sound
    (envelope, velocity, key tracking, mod wheel, LFO or none) - never the same method twice in a row. */
inline void forceModVariety (juce::var& payload, const juce::String& promptIn, juce::Random& rng)
{
    static int lastMethod = -1;
    static juce::CriticalSection cs;
    auto* root = payload.getDynamicObject();
    if (root == nullptr) return;
    auto* params = root->getProperty ("params").getDynamicObject();
    if (params == nullptr) return;
    const auto prompt = promptIn.toLowerCase();
    using force::hasAny;
    const auto srcNames = modSourceNames(), dstNames = modDestinationNames();

    auto indexOf = [] (const juce::var& v, const juce::StringArray& names) -> int
    {
        if (v.isString()) return names.indexOf (v.toString());
        return v.isVoid() ? 0 : (int) v;
    };
    auto isLfoSrc = [&] (int idx) { return idx > 0 && idx < srcNames.size() && srcNames[idx].startsWithIgnoreCase ("lfo"); };

    std::vector<int> cutoffDst, altDst;
    for (int i = 1; i < dstNames.size(); ++i)
    {
        const auto n = dstNames[i];
        if (n.containsIgnoreCase ("cutoff")) cutoffDst.push_back (i);
        else if ((n.startsWithIgnoreCase ("osc") || n.startsWithIgnoreCase ("filter") || n.startsWithIgnoreCase ("noise") || n.startsWithIgnoreCase ("sub"))
                 && (n.containsIgnoreCase ("position") || n.containsIgnoreCase ("warp") || n.containsIgnoreCase ("pan") || n.containsIgnoreCase ("resonance")
                     || n.containsIgnoreCase ("detune") || n.containsIgnoreCase ("spread") || n.containsIgnoreCase ("blend") || n.containsIgnoreCase ("drive")))
            altDst.push_back (i);
    }
    auto isCutoff = [&] (int d) { return std::find (cutoffDst.begin(), cutoffDst.end(), d) != cutoffDst.end(); };

    // ---- 1. LFO rates: different for every sound and every LFO
    const bool slow = hasAny (prompt, { "pad", "ambient", "drone", "slow", "evolving", "atmos", "soundscape", "cinematic", "texture", "lush" });
    const bool fast = hasAny (prompt, { "pluck", "lead", "arp", "stab", "wobble", "fast", "bass", "sequence", "rhythm" });
    const float lo = slow ? 0.06f : (fast ? 1.5f : 0.2f), hi = slow ? 1.4f : (fast ? 9.0f : 6.5f);
    bool lfoUsed[kNumLfos] {};
    for (int i = 0; i < kNumModSlots; ++i)
    {
        const int sIdx = indexOf (params->getProperty (ids::mod (i, "src")), srcNames);
        if (isLfoSrc (sIdx)) { const int n = srcNames[sIdx].getTrailingIntValue(); if (n >= 1 && n <= kNumLfos) lfoUsed[n - 1] = true; }
    }
    for (int l = 0; l < kNumLfos; ++l)
    {
        if (! lfoUsed[l] && ! params->hasProperty (ids::lfo (l, "rate")) && ! params->hasProperty (ids::lfo (l, "depth"))) continue;
        params->setProperty (ids::lfo (l, "rate"), lo * std::pow (hi / lo, rng.nextFloat()));
        params->setProperty (ids::lfo (l, "sync"), 0.0f);
    }

    // ---- 2. most "LFO -> filter cut-off" routings go somewhere else
    int free = -1;
    for (int i = 0; i < kNumModSlots; ++i)
    {
        const int s = indexOf (params->getProperty (ids::mod (i, "src")), srcNames);
        const int d = indexOf (params->getProperty (ids::mod (i, "dst")), dstNames);
        if (s <= 0 || d <= 0) { if (free < 0) free = i; continue; }
        if (isLfoSrc (s) && isCutoff (d) && ! altDst.empty() && rng.nextFloat() < 0.75f)
            params->setProperty (ids::mod (i, "dst"), dstNames[altDst[(size_t) rng.nextInt ((int) altDst.size())]]);
    }

    // ---- 3. ONE filter modulation method per sound, not the same as the sound before
    const juce::ScopedLock lock (cs);
    int method = rng.nextInt (6);
    if (method == lastMethod) method = (method + 1 + rng.nextInt (5)) % 6;
    lastMethod = method;                                      // 0 none, 1 envelope, 2 velocity, 3 key tracking, 4 mod wheel, 5 LFO
    if (cutoffDst.empty() || free < 0) return;
    auto findSrc = [&] (const char* key, int skip = 0)
    {
        std::vector<int> hits;
        for (int i = 1; i < srcNames.size(); ++i) if (srcNames[i].containsIgnoreCase (key)) hits.push_back (i);
        if (hits.empty()) return -1;
        if ((int) hits.size() <= skip) return hits.back();
        return hits[(size_t) (skip + rng.nextInt ((int) hits.size() - skip))];
    };
    int src = -1;
    float amount = 0.5f;
    switch (method)
    {
        case 1: src = findSrc ("env", 1); amount = 0.35f + 0.45f * rng.nextFloat(); break;          // (envelope 1 is the amp envelope, so 2..4)
        case 2: src = findSrc ("vel");    amount = 0.25f + 0.3f * rng.nextFloat(); break;
        case 3: src = findSrc ("key");    amount = 0.3f + 0.3f * rng.nextFloat(); break;
        case 4: src = findSrc ("wheel");  amount = 0.5f + 0.3f * rng.nextFloat(); break;
        case 5: src = findSrc ("lfo");    amount = 0.25f + 0.3f * rng.nextFloat(); break;
        default: break;
    }
    if (method == 0)                                           // none: a static cut-off, drop every modulation of it
    {
        for (int i = 0; i < kNumModSlots; ++i)
            if (isCutoff (indexOf (params->getProperty (ids::mod (i, "dst")), dstNames))) params->setProperty (ids::mod (i, "amount"), 0.0f);
        return;
    }
    if (src <= 0) return;
    params->setProperty (ids::mod (free, "src"), srcNames[src]);
    params->setProperty (ids::mod (free, "dst"), dstNames[cutoffDst[(size_t) rng.nextInt ((int) cutoffDst.size())]]);
    params->setProperty (ids::mod (free, "amount"), amount);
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
