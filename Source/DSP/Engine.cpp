#include "Engine.h"
#include "LfoShape.h"
#include <cmath>
#include <algorithm>

namespace nusynth
{
namespace
{
inline float shp (float t, float c) { return envCurve (t, c); }      // balanced curve shared with the envelope display

inline float triFold (float x)
{
    float m = (x + 1.0f) * 0.25f;
    m -= std::floor (m);
    m *= 4.0f;
    return 1.0f - std::abs (m - 2.0f);
}

// 32 bar, 16 bar, 8 bar, 4 bar, 2 bar, 1/1, 1/2, 1/4, 1/8, 1/16, 1/32, 1/64   (in beats; a bar = 4 beats)
const float kBeats[12] = { 128.0f, 64.0f, 32.0f, 16.0f, 8.0f, 4.0f, 2.0f, 1.0f, 0.5f, 0.25f, 0.125f, 0.0625f };
}

float Engine::EnvState::tick (const Snap::E& e, float invSr)
{
    switch (stage)
    {
        case Attack:
            if (e.a <= kInstantAttack) { level = 1.0f; stage = Decay; t = 0.0f; break; }
            t += invSr / e.a;
            if (t >= 1.0f) { level = 1.0f; stage = Decay; t = 0.0f; }
            else level = startLevel + (1.0f - startLevel) * shp (t, e.ea);
            break;
        case Decay:
            t += invSr / std::max (e.d, 0.0005f);
            if (t >= 1.0f) { level = e.s; stage = Sustain; }
            else level = 1.0f - (1.0f - e.s) * shp (t, e.ed);
            break;
        case Sustain:
            level = e.s;
            break;
        case Release:
            t += invSr / std::max (e.r, 0.0005f);
            if (t >= 1.0f) { level = 0.0f; stage = Idle; }
            else level = relStart * (1.0f - shp (t, e.er));
            break;
        default:
            level = 0.0f;
            break;
    }
    return level;
}

void Engine::prepare (double sr)
{
    sampleRate = sr;
    WavetableBank::get();   // make sure tables exist before audio starts
    for (auto& v : voices)
    {
        v = Voice();
        for (auto& f : v.flt) f.prepare (sr);
    }
    monoStack.clear();
    monoStack.reserve (128);
}

void Engine::bind (juce::AudioProcessorValueTreeState& apvts, const MicroTuning* t)
{
    tuning = t;
    params.bind (apvts);
    voiceDestList.clear(); fxDestList.clear();
    for (int i = 0; i < kNumDests; ++i) (isVoiceDest (i) ? voiceDestList : fxDestList).push_back (i);
    for (int i = 0; i < kNumDests; ++i)
    {
        const auto& id = destTable()[(size_t) i].id;
        if (id.isEmpty()) { destBase[(size_t) i] = nullptr; continue; }
        destBase[(size_t) i] = apvts.getRawParameterValue (id);
        ranges[(size_t) i] = apvts.getParameter (id)->getNormalisableRange();
    }
}

void Engine::allNotesOff()
{
    for (auto& v : voices)
        if (v.active) { v.sustained = false; releaseVoice (v); }
    monoStack.clear();
    leadIdx = -1;
    sustainDown = false;
}

void Engine::killAll()
{
    for (auto& v : voices)
    {
        v.active = false; v.held = false; v.sustained = false;
        for (auto& e : v.env) e = EnvState();
    }
    monoStack.clear();
    sustainDown = false;
}

double Engine::freqForSemis (double semis) const
{
    semis = std::min (127.0, std::max (0.0, semis));
    int i0 = (int) std::floor (semis);
    i0 = std::min (i0, 126);
    const double fr = semis - (double) i0;
    const double f0 = tuning->frequencyForNote (i0), f1 = tuning->frequencyForNote (i0 + 1);
    return f0 * std::pow (f1 / f0, fr);
}

// ------------------------------------------------------------------ snapshot of all block-rate params
void Engine::snapshot (double bpm)
{
    Snap& s = snap;
    s.bpm = (float) bpm;

    for (int d = 0; d < kNumDests; ++d)
    {
        if (destBase[(size_t) d] == nullptr) { s.base[d] = 0.0f; s.norm[d] = 0.0f; continue; }
        s.base[d] = ld (destBase[(size_t) d]);
        s.norm[d] = ranges[(size_t) d].convertTo0to1 (s.base[d]);
    }
    for (int o = 0; o < kNumOsc; ++o)
    {
        const auto& p = params.osc[o];
        s.tbl[o] = std::min (WavetableBank::kTables - 1, std::max (0, (int) ld (p.wavetable)));
        s.warpMode[o] = (int) ld (p.warpMode);
        s.warpSrc[o] = std::min (kNumWarpSources - 1, std::max (0, (int) ld (p.warpSrc)));
        s.unison[o] = std::min (16, std::max (1, (int) ld (p.unison)));
        s.oscPhase[o] = ld (p.phase) / 360.0f;
        s.oscType[o] = std::min (3, std::max (0, (int) ld (p.type)));          // 0 wavetable, 1 sample, 2 granular, 3 spectral
        s.loopMode[o] = std::min (3, std::max (0, (int) ld (p.loopMode)));
        s.warp2Mode[o] = std::min (kNumWarpModes - 1, std::max (0, (int) ld (p.warp2Mode)));
        s.warp2Src[o] = std::min (kNumWarpSources - 1, std::max (0, (int) ld (p.warp2Src)));
        s.specFilter[o] = std::min (2, std::max (0, (int) ld (p.specFilter)));
        s.loopStart[o] = std::min (1.0f, std::max (0.0f, ld (p.loopStart) * 0.01f));
        s.loopEnd[o] = std::min (1.0f, std::max (0.0f, ld (p.loopEnd) * 0.01f));
        s.loopFade[o] = std::min (1.0f, std::max (0.0f, ld (p.loopFade) * 0.01f));
        s.loopFadeIn[o] = std::min (1.0f, std::max (0.0f, ld (p.loopFadeIn) * 0.01f));
        s.src[o] = oscSources != nullptr ? oscSources[o].get() : nullptr;
    }
    for (int o = 0; o < kNumOsc; ++o) s.oscOn[o] = ld (params.osc[o].on) > 0.5f;
    s.subOn = ld (params.subOn) > 0.5f; s.noiseOn = ld (params.noiseOn) > 0.5f; s.noiseLoop = ld (params.noiseLoop) > 0.5f;
    s.subWave = (int) ld (params.subWave);
    s.subOct = (int) ld (params.subOct);
    s.noiseType = (int) ld (params.noiseType);
    s.noiseHP = ld (params.noiseHP) > 0.5f;
    s.noiseLP = ld (params.noiseLP) > 0.5f;

    s.useF1 = s.useF2 = s.useSer = false;
    for (int i = 0; i < 5; ++i)
    {
        s.route[i] = (int) ld (params.route[i]);
        s.routeMix[i] = std::min (1.0f, std::max (0.0f, ld (params.routeMix[i])));
        if (s.route[i] == 1 || s.route[i] == 3) s.useF1 = true;
        if (s.route[i] == 2 || s.route[i] == 3) s.useF2 = true;
        if (s.route[i] == 5) { if (s.routeMix[i] < 0.999f) s.useF1 = true; if (s.routeMix[i] > 0.001f) s.useF2 = true; }     // Filter Mix: 0 = F1, 0.5 = both, 1 = F2
        if (s.route[i] == 4) s.useSer = true;
    }
    for (int f = 0; f < 2; ++f)
    {
        s.fOn[f] = ld (params.filt[f].on) > 0.5f;
        s.fType[f] = (int) ld (params.filt[f].type);
        s.fKey[f] = ld (params.filt[f].keytrack) > 0.5f;
    }
    for (int l = 0; l < kNumLfos; ++l)
    {
        auto& L = s.lfo[l]; const auto& p = params.lfo[l];
        L.shape = (int) ld (p.shape);
        L.mode = std::min (2, std::max (0, (int) ld (p.mode)));
        L.sync = ld (p.sync) > 0.5f;
        L.beats = kBeats[std::min (11, std::max (0, (int) ld (p.div)))];
        L.depth = ld (p.depth); L.phase = ld (p.phase); L.smooth = ld (p.smooth);
        if (shared != nullptr) L.custom = shared->lfo.get (l);
    }
    for (int e = 0; e < kNumEnvs; ++e)
    {
        auto& E = s.env[e]; const auto& p = params.env[e];
        E.a = ld (p.attack); E.d = ld (p.decay); E.s = ld (p.sustain); E.r = ld (p.release);
        E.ea = ld (p.aCurve); E.ed = ld (p.dCurve); E.er = ld (p.rCurve);        // raw -1..1 curve amounts (see EnvCurve.h)
    }
    s.nSlots = 0;
    for (int i = 0; i < kNumModSlots; ++i)
    {
        const auto& p = params.slot[i];
        const int src = (int) ld (p.src), dst = (int) ld (p.dst);
        const float amt = ld (p.amount);
        if (src <= 0 || dst <= 0 || amt == 0.0f) continue;
        auto& sl = s.slots[s.nSlots++];
        sl.src = src; sl.dst = dst - 1; sl.amount = amt;
        sl.expo = std::pow (4.0f, ld (p.curve));
        sl.bipolar = ((int) ld (p.type)) == 1;
    }
    s.playMode = (int) ld (params.playMode);
    s.maxVoices = std::min (kNumVoices, std::max (1, (int) ld (params.maxVoices)));
    s.glideMs = ld (params.glideTime);
    s.portaAlways = ld (params.portaAlways) > 0.5f;
    s.glideCurve = ld (params.glideCurve);
    for (int m = 0; m < kNumMacros; ++m) s.macro[m] = ld (params.macro[m]);
    s.bendUp = (int) ld (params.bendUp); s.bendDown = (int) ld (params.bendDown);
}

// ------------------------------------------------------------------ modulation of the effects (global, once per block)
void Engine::computeFxMod (int n)
{
    if (shared == nullptr) return;
    const float sr = (float) sampleRate;
    float lfoV[kNumLfos];
    for (int l = 0; l < kNumLfos; ++l)
    {
        auto& L = gLfo[l];
        const auto& s = snap.lfo[l];
        const float rate = s.sync ? (snap.bpm / 60.0f) / s.beats : snap.base[D_Lfo1Rate + l];
        L.phase += rate * (float) n / sr;
        if (L.phase >= 1.0f)
        {
            L.phase -= std::floor (L.phase);
            if (s.shape == 5) L.sh = rand01() * 2.0f - 1.0f;
        }
        const float raw = lfoWave (s.shape, L.phase, s.custom, L.sh) * s.depth;
        if (s.smooth > 0.001f)
        {
            if (! L.primed) { L.smooth = raw; L.primed = true; }          // the smoother starts AT the first value (no slow fade-in from 0)
            const float tau = s.smooth * s.smooth * 0.25f + 1.0e-4f;
            L.smooth += (raw - L.smooth) * (1.0f - std::exp (-(float) n / sr / tau));
            lfoV[l] = L.smooth;
        }
        else { L.smooth = raw; L.primed = true; lfoV[l] = raw; }
    }

    const Voice* nv = nullptr;
    for (const auto& v : voices) if (v.active && (nv == nullptr || v.age > nv->age)) nv = &v;

    float src[kNumModSources] = {};
    for (int l = 0; l < kNumLfos; ++l) src[MS_Lfo1 + l] = lfoV[l];
    for (int e = 0; e < kNumEnvs; ++e) src[MS_Env1 + e] = nv != nullptr ? nv->envVal[e] : 0.0f;
    src[MS_Velocity] = nv != nullptr ? nv->vel : 0.0f;
    src[MS_Key] = nv != nullptr ? (float) nv->note / 127.0f : 0.5f;
    src[MS_ModWheel] = modWheel;
    src[MS_Aftertouch] = aftertouch;
    src[MS_Random] = nv != nullptr ? nv->randVal : 0.0f;
    for (int m = 0; m < kNumMacros; ++m) src[MS_Macro1 + m] = snap.macro[m];

    float dmx[kNumDests] = {};
    for (int i = 0; i < snap.nSlots; ++i)
    {
        const auto& sl = snap.slots[i];
        if (isVoiceDest (sl.dst)) continue;
        const float sv = src[sl.src];
        const float x01 = (sl.src >= MS_Lfo1 && sl.src <= MS_Lfo6) ? (sv + 1.0f) * 0.5f : sv;
        float x = sl.bipolar ? x01 * 2.0f - 1.0f : x01;
        if (sl.expo != 1.0f) x = std::copysign (std::pow (std::abs (x), sl.expo), x);
        dmx[sl.dst] += x * sl.amount;
    }
    for (int d : fxDestList) shared->live.mod[(size_t) d].store (dmx[d], std::memory_order_relaxed);
}

// ------------------------------------------------------------------ MIDI / voices
void Engine::handleMidi (const juce::MidiMessage& m)
{
    if (m.isNoteOn())                         noteOn (m.getNoteNumber(), m.getFloatVelocity());
    else if (m.isNoteOff())                   noteOff (m.getNoteNumber());
    else if (m.isAllNotesOff() || m.isAllSoundOff()) allNotesOff();
    else if (m.isPitchWheel())                pitchBendTarget = std::max (-1.0, std::min (1.0, ((double) m.getPitchWheelValue() - 8192.0) / 8192.0));
    else if (m.isChannelPressure())           aftertouch = (float) m.getChannelPressureValue() / 127.0f;
    else if (m.isController())
    {
        if (m.getControllerNumber() == 1) modWheel = (float) m.getControllerValue() / 127.0f;
        else if (m.getControllerNumber() == 64)
        {
            const bool down = m.getControllerValue() >= 64;
            if (sustainDown && ! down)
                for (auto& v : voices)
                    if (v.active && v.sustained) { v.sustained = false; releaseVoice (v); }
            sustainDown = down;
        }
    }
}

Engine::Voice* Engine::findFree()
{
    for (auto& v : voices) if (! v.active) return &v;
    return nullptr;
}

Engine::Voice* Engine::steal()
{
    // only voices that are really sounding can be taken (an idle voice is not "stolen", it is simply free): first the oldest tail, then the oldest held key
    Voice* best = nullptr;
    for (auto& v : voices)
        if (v.active && ! v.held && (best == nullptr || v.age < best->age)) best = &v;
    if (best != nullptr) return best;
    for (auto& v : voices)
        if (v.active && (best == nullptr || v.age < best->age)) best = &v;
    return best;
}

void Engine::startVoice (Voice& v, int note, float vel, bool hardRetrig, bool immediate)
{
    const bool wasActive = v.active;
    if (wasActive && hardRetrig && ! immediate && v.env[0].level > 0.0005f)
    {
        // MONO, the previous note still sounds (held or in its release): fade it out over ~1.4 ms FIRST, the new note starts when that is done.
        // (Cutting the old note off in one sample was the click between two notes played one after the other.)
        v.pending = true; v.pNote = note; v.pVel = vel;
        v.note = note; v.vel = vel; v.held = true; v.sustained = false;
        return;
    }
    v.pending = false;
    if (wasActive && hardRetrig)                              // MONO: every new key restarts the envelopes from zero (a full attack, not a soft re-start from the sustain level)
    {
        for (auto& e : v.env) e = EnvState();
        v.retrigGain = 0.0f;
    }
    else v.retrigGain = 1.0f;
    v.note = note; v.vel = vel; v.held = true; v.sustained = false; v.age = ++ageCounter;
    v.monoVoice = snap.playMode != 0;
    v.samplePos = 0.0;
    v.tgtSemis = (double) note;

    if (wasActive && ! glideNow) v.curSemis = (double) note;         // PORTA ALWAYS is off and no key was held: no glide
    if (! wasActive)
    {
        const double keepCur = (snap.glideMs >= 1.0f && lastValid && glideNow) ? lastSemis : (double) note;
        v.curSemis = keepCur;
        for (auto& e : v.env) e = EnvState();
        for (auto& f : v.flt) f.reset();
        v.noise = NoiseState();
        v.fInit = false;
        for (auto& d : v.prevDM) d = 0.0f;
        for (int o = 0; o < kNumOsc; ++o)
            for (int u = 0; u < 16; ++u)
            {
                float p = snap.oscPhase[o] + (u == 0 ? 0.0f : rand01());
                p -= std::floor (p);
                v.phase[o][u] = p;
            }
        v.subPhase = 0.0f;
        for (int l = 0; l < kNumLfos; ++l)
        {
            v.lfo[l] = LfoState();
            v.lfo[l].phase = snap.lfo[l].phase;
            v.lfo[l].sh = rand01() * 2.0f - 1.0f;
        }
    }
    v.randVal = rand01();
    for (int o = 0; o < kNumOsc; ++o)                       // sample based oscillators: every note starts the sample / grains from the beginning
    {
        for (int u = 0; u < 16; ++u) { v.spos[o][u] = -1.0; v.sdir[o][u] = 1.0f; v.sfade[o][u] = 0.0f; }
        v.tilt[o][0] = v.tilt[o][1] = 0.0f;
        v.gran[o].reset();
    }
    for (int l = 0; l < kNumLfos; ++l)                      // RETRIG / ENVELOPE: restart on every note, even when the voice is re-used
    {
        auto& L = v.lfo[l]; const auto& s = snap.lfo[l];
        if (s.mode != 0)
        {
            L.primed = false;                                  // smoothing restarts AT the first LFO value instead of climbing up from 0 (that felt like a long attack)
            if (! arpOn)                                       // ARP ON: the LFO follows the shared key-group phase (see setArp), not each arp step
            {
                L.phase = s.phase; L.smooth = 0.0f;
                if (wasActive) L.sh = rand01() * 2.0f - 1.0f;
            }
        }
    }
    for (int k = 0; k < kNumEnvs; ++k)
    {
        v.env[k].noteOn (snap.env[k]);
        v.envVal[k] = v.env[k].level;                       // modulation sees the correct start level at once (no filter sweep at attack 0)
    }
    v.active = true;
}

void Engine::releaseVoice (Voice& v)
{
    if (v.pending) { v.pending = false; v.retrigGain = 1.0f; }       // (a note released before its start: it stays the old one)
    v.held = false;
    for (auto& e : v.env) e.noteOff();
}

void Engine::enforcePolyphony()
{
    const int limit = std::max (1, std::min (kNumVoices, snap.maxVoices));
    int n = 0;
    for (auto& x : voices) if (x.active) ++n;
    while (n > limit)
    {
        Voice* victim = nullptr;
        for (auto& x : voices) if (x.active && ! x.held && (victim == nullptr || x.age < victim->age)) victim = &x;      // fading tails first
        if (victim == nullptr) for (auto& x : voices) if (x.active && (victim == nullptr || x.age < victim->age)) victim = &x;   // then the oldest key
        if (victim == nullptr) break;
        victim->active = false; victim->held = false; victim->sustained = false;
        --n;
    }
}

Engine::Voice* Engine::allocVoice (int note)
{
    Voice* v = nullptr;
    for (auto& x : voices) if (x.active && x.held && x.note == note) { v = &x; break; }      // the same key again: re-use its voice
    if (v == nullptr)
    {
        int activeCount = 0;
        for (auto& x : voices) if (x.active) ++activeCount;
        if (activeCount >= snap.maxVoices) v = steal();                                      // POLYPHONY: at the limit the oldest tail (then the oldest key) is taken over
        if (v == nullptr) v = findFree();
        if (v == nullptr) v = steal();
    }
    if (v != nullptr)                                                                        // the limit may have been lowered while more voices sound: cut the excess (oldest first)
    {
        int n = 0;
        for (auto& x : voices) if (x.active && &x != v) ++n;
        while (n >= snap.maxVoices)
        {
            Voice* victim = nullptr;
            for (auto& x : voices) if (x.active && &x != v && ! x.held && (victim == nullptr || x.age < victim->age)) victim = &x;
            if (victim == nullptr) for (auto& x : voices) if (x.active && &x != v && (victim == nullptr || x.age < victim->age)) victim = &x;
            if (victim == nullptr) break;
            victim->active = false; victim->held = false; victim->sustained = false;
            --n;
        }
    }
    return v;
}

void Engine::noteOn (int note, float vel)
{
    {
        bool overlap = false;
        for (auto& x : voices) if (x.active && x.held) { overlap = true; break; }
        glideNow = snap.portaAlways || overlap;
    }
    if (snap.playMode == 0)                                   // POLY
    {
        startVoice (*allocVoice (note), note, vel);
    }
    else if (snap.playMode == 1)                              // MONO: one voice, every key retriggers the envelopes (full attack)
    {
        monoStack.erase (std::remove (monoStack.begin(), monoStack.end(), note), monoStack.end());
        monoStack.push_back (note);
        startVoice (voices[0], note, vel, true);
    }
    else                                                      // LEGATO: keys played together are a chord (own voices); a key played while others are held glides the last voice (no retrigger)
    {
        const bool chord = (clockSamples - lastNoteOnClock) <= (std::int64_t) (0.04 * sampleRate);
        lastNoteOnClock = clockSamples;
        Voice* lead = (leadIdx >= 0 && voices[(size_t) leadIdx].active && voices[(size_t) leadIdx].held) ? &voices[(size_t) leadIdx] : nullptr;
        if (lead != nullptr && ! chord)
        {
            monoStack.erase (std::remove (monoStack.begin(), monoStack.end(), note), monoStack.end());
            monoStack.push_back (note);
            lead->tgtSemis = (double) note; lead->note = note; lead->vel = vel;
        }
        else
        {
            Voice* v = allocVoice (note);
            startVoice (*v, note, vel);
            v->monoVoice = false;
            leadIdx = (int) (v - &voices[0]);
            monoStack.clear();
            monoStack.push_back (note);
        }
    }
    enforcePolyphony();
    lastSemis = (double) note;
    lastValid = true;
}

void Engine::noteOff (int note)
{
    monoStack.erase (std::remove (monoStack.begin(), monoStack.end(), note), monoStack.end());

    for (auto& v : voices)
    {
        if (! v.active || ! v.held) continue;
        if (snap.playMode == 1)                               // MONO: back to the key that is still held (retriggered), else release
        {
            if (! monoStack.empty())
            {
                if (v.note == note) startVoice (v, monoStack.back(), v.vel, true);
                continue;
            }
        }
        else if (snap.playMode == 2 && (int) (&v - &voices[0]) == leadIdx)     // LEGATO lead voice
        {
            if (v.note != note) continue;                     // an earlier key of the legato chain was let go
            if (! monoStack.empty()) { v.tgtSemis = (double) monoStack.back(); v.note = monoStack.back(); continue; }
        }
        else if (v.note != note) continue;                    // poly voice (and legato chord notes): match its key
        if (sustainDown) v.sustained = true;
        else releaseVoice (v);
    }
}

// ------------------------------------------------------------------ rendering
void Engine::process (juce::AudioBuffer<float>& buffer, const juce::MidiBuffer& midi, double bpm)
{
    snapshot (bpm);
    enforcePolyphony();                                       // (also when the polyphony knob was lowered while notes ring)
    const int n = buffer.getNumSamples();
    if (arpRestartPending)                                    // a NEW key group was pressed while the arpeggiator is on: restart the shared LFO phase once
    {
        arpRestartPending = false;
        for (int l = 0; l < kNumLfos; ++l) { arpT[l] = 0.0; arpSh[l] = rand01() * 2.0f - 1.0f; }
    }
    computeFxMod (n);
    int pos = 0;
    for (const auto meta : midi)
    {
        const int t = std::min (std::max (meta.samplePosition, pos), n);
        renderRange (buffer, pos, t);
        pos = t;
        handleMidi (meta.getMessage());
    }
    renderRange (buffer, pos, n);

    if (shared != nullptr && liveTarget == 0)          // nothing playing: show the plain parameter values
        for (int d : voiceDestList) shared->live.v[(size_t) d].store (snap.base[d], std::memory_order_relaxed);
}

void Engine::renderRange (juce::AudioBuffer<float>& buf, int start, int end)
{
    float* L = buf.getWritePointer (0);
    float* R = buf.getNumChannels() > 1 ? buf.getWritePointer (1) : buf.getWritePointer (0);
    liveTarget = 0;
    clockSamples += (std::int64_t) (end - start);
    for (auto& v : voices) if (v.active) liveTarget = std::max (liveTarget, v.age);
    while (start < end)
    {
        const int len = std::min (kChunk, end - start);
        // glide the pitch bend towards its target so wheel moves are smooth (no stair-stepping)
        {
            const double diff = pitchBendTarget - pitchBend;
            if (std::abs (diff) < 1.0e-5) pitchBend = pitchBendTarget;
            else pitchBend += diff * (1.0 - std::exp (-(double) len / (sampleRate * 0.012)));
        }
        for (int l = 0; l < kNumLfos; ++l)                     // shared phase of the FREE-mode LFOs
        {
            const auto& s = snap.lfo[l];
            const float rate = s.sync ? (snap.bpm / 60.0f) / s.beats : snap.base[D_Lfo1Rate + l];
            freePh[l] += (double) rate * (double) len / sampleRate;
            if (freePh[l] >= 1.0)
            {
                freePh[l] -= std::floor (freePh[l]);
                if (s.shape == 5) freeSh[l] = rand01() * 2.0f - 1.0f;
            }
            if (arpOn)                                         // shared phase for RETRIG / ENVELOPE LFOs while the arpeggiator runs
            {
                const double before = std::floor (arpT[l]);
                arpT[l] += (double) rate * (double) len / sampleRate;
                if (s.shape == 5 && std::floor (arpT[l]) > before) arpSh[l] = rand01() * 2.0f - 1.0f;
            }
        }
        for (auto& v : voices)
            if (v.active) renderVoice (v, L + start, R + start, len);
        start += len;
    }
}

float Engine::noiseTick (NoiseState& n, int type)
{
    const float w = rand01() * 2.0f - 1.0f;
    if (type >= 6) return noisex::tick (n.ex, type - 6, w);
    auto pink = [&n, w]
    {
        n.b[0] = 0.99886f * n.b[0] + w * 0.0555179f;
        n.b[1] = 0.99332f * n.b[1] + w * 0.0750759f;
        n.b[2] = 0.96900f * n.b[2] + w * 0.1538520f;
        n.b[3] = 0.86650f * n.b[3] + w * 0.3104856f;
        n.b[4] = 0.55000f * n.b[4] + w * 0.5329522f;
        n.b[5] = -0.7616f * n.b[5] - w * 0.0168980f;
        const float p = n.b[0] + n.b[1] + n.b[2] + n.b[3] + n.b[4] + n.b[5] + n.b[6] + w * 0.5362f;
        n.b[6] = w * 0.115926f;
        return p * 0.11f;
    };
    switch (type)
    {
        case 1:  return pink();
        case 2:  n.brown = (n.brown + 0.02f * w) / 1.02f; return n.brown * 3.5f;
        case 3:  { const float p = pink(); n.tape += 0.25f * (w - n.tape); const float hiss = n.tape - n.prev; n.prev = n.tape; return 0.7f * p + 0.5f * hiss; }
        case 4:  { if (rand01() < 0.004f) n.sh = rand01() * 2.0f - 1.0f; return 0.6f * n.sh + 0.25f * w; }
        default: return w;
    }
}

float Engine::pitchedNoise (NoiseState& n, int type, double rate, float tilt)
{
    float out;
    if (rate <= 1.0)
    {
        n.acc += rate;
        while (n.acc >= 1.0) { n.acc -= 1.0; n.last = n.cur; n.cur = noiseTick (n, type); }
        out = n.last + (n.cur - n.last) * (float) n.acc;
    }
    else
    {
        // clocked faster than the sample rate: skip generator steps (coloured noises get brighter, white noise stays white)
        const int ticks = (type == 0 || type == 4) ? 1 : std::min (8, (int) rate);
        for (int t = 0; t < ticks; ++t) n.cur = noiseTick (n, type);
        n.last = n.cur; n.acc = 0.0;
        out = n.cur;
    }
    const float d = out - n.tiltPrev;
    n.tiltPrev = out;
    return tilt > 0.0f ? (out + tilt * d) / (1.0f + tilt * 0.5f) : out;
}

namespace
{
inline float pivotMap (float t, float p) { return t < p ? 0.5f * t / p : 0.5f + 0.5f * (t - p) / (1.0f - p); }
}

namespace
{
/** Phase part of one warp slot (the part applied to the read position). x = oscillator phase 0..1. */
inline float warpPhase (int m, float w, float wmul, float bendExp, float x, float ms)
{
    float rp = x;
    switch (m)
    {
        case WM_Sync:   rp = x * wmul; rp -= std::floor (rp); break;
        case WM_Remap:  rp = x + (x * x * (3.0f - 2.0f * x) - x) * w; break;
        case WM_Remap2: rp = x - w * 0.15f * std::sin (6.28318531f * x); break;
        case WM_Remap3: rp = x + w * 0.10f * std::sin (12.5663706f * x); break;
        case WM_Remap4: { const float stair = (std::floor (x * 4.0f) + 0.5f) * 0.25f; rp = x + (stair - x) * w * 0.9f; break; }
        case WM_BendP:  rp = std::pow (x, bendExp); break;
        case WM_BendM:  rp = 1.0f - std::pow (1.0f - x, bendExp); break;
        case WM_BendPM: rp = x < 0.5f ? 0.5f * std::pow (2.0f * x, bendExp) : 1.0f - 0.5f * std::pow (2.0f - 2.0f * x, bendExp); break;
        case WM_PWM:    rp = pivotMap (x, 0.5f - 0.45f * w); break;
        case WM_Mirror: rp = x + ((x < 0.5f ? 2.0f * x : 2.0f - 2.0f * x) - x) * w; break;
        case WM_FM:     rp = x + w * 1.5f * ms; rp -= std::floor (rp); break;
        case WM_PD:     rp = x + w * 2.0f * ms * x * (1.0f - x); rp -= std::floor (rp); break;
        default: break;
    }
    return rp;
}

struct OscCommon
{
    float gL[16], gR[16], uw[16];
    float norm = 1.0f;
    double fBase = 0.0;
};

/** Unison gains / pan shared by every oscillator type. */
inline void unisonGains (OscCommon& c, int nUni, float blend, float spread, float detune, float level, float pan)
{
    const float panA = (std::min (1.0f, std::max (-1.0f, pan)) + 1.0f) * 0.78539816f;
    const float panL = std::cos (panA) * 1.41421356f, panR = std::sin (panA) * 1.41421356f;
    float sumSq = 0.0f;
    for (int u = 0; u < nUni; ++u)
    {
        const float t = nUni > 1 ? (2.0f * (float) u / (float) (nUni - 1) - 1.0f) : 0.0f;
        const float centreDist = (nUni & 1) ? 0.0001f : 1.0f / (float) std::max (1, nUni - 1) + 0.0001f;
        c.uw[u] = (nUni <= 1 || std::abs (t) <= centreDist) ? 1.0f : blend;
        sumSq += c.uw[u] * c.uw[u];
        const float ang = (t * spread * 0.5f + 0.5f) * 1.57079632679f;
        c.gL[u] = std::cos (ang) * 1.41421356f * level * panL;
        c.gR[u] = std::sin (ang) * 1.41421356f * level * panR;
    }
    c.norm = 1.0f / std::sqrt (std::max (0.0001f, sumSq));
    for (int u = 0; u < nUni; ++u) { c.gL[u] *= c.norm * c.uw[u]; c.gR[u] *= c.norm * c.uw[u]; }
    (void) detune;
}
}

void Engine::renderOsc (Voice& v, int o, const OscVals& p, double baseFreq, float* oL, float* oR, float* raw, const float* modSrc, const float* modSrc2, int len)
{
    const int type = snap.oscType[o];
    if (type == 1) { renderSampleOsc (v, o, p, baseFreq, oL, oR, raw, modSrc, modSrc2, len); return; }
    if (type == 2) { renderGranular  (v, o, p, baseFreq, oL, oR, raw, modSrc, modSrc2, len); return; }

    const auto& bank = WavetableBank::get();
    const bool spectral = type == 3;
    const sosc::Source* spSrc = spectral ? snap.src[o] : nullptr;
    if (spectral && (spSrc == nullptr || spSrc->specFrames < 2))
    {
        for (int i = 0; i < len; ++i) oL[i] = oR[i] = raw[i] = 0.0f;
        return;
    }
    const int tbl = snap.tbl[o], nUni = snap.unison[o];
    const int mode = snap.warpMode[o], mode2 = snap.warp2Mode[o];
    const float sr = (float) sampleRate;
    const float w  = std::min (1.0f, std::max (0.0f, p.warp));
    const float w2 = std::min (1.0f, std::max (0.0f, p.warp2));
    const float blend = std::min (1.0f, std::max (0.0f, p.blend));

    const int nFrames = spectral ? spSrc->specFrames : WavetableBank::kFrames;
    auto frameAt = [&] (int lvl, int fi) -> const float* { return spectral ? spSrc->specFrame (lvl, fi) : bank.frame (tbl, lvl, fi); };

    const float frameF = std::min (1.0f, std::max (0.0f, p.position)) * (float) (nFrames - 1);
    const int f0 = std::min ((int) frameF, nFrames - 2);
    const float fw = frameF - (float) f0;

    const double fBase = baseFreq * std::pow (2.0, ((double) p.pitch + (double) p.coarse + (double) p.fine / 100.0) / 12.0);
    const float wm1 = (mode == WM_Sync) ? 1.0f + w * 7.0f : 1.0f;
    const float wm2 = (mode2 == WM_Sync) ? 1.0f + w2 * 7.0f : 1.0f;
    const float warpMul = wm1 * wm2;
    const int L9 = WavetableBank::kLevels - 1;

    // the (single) harmonic-filter warp of this oscillator: slot 1 wins, otherwise slot 2
    auto isFilt = [] (int m) { return m == WM_FiltLP || m == WM_FiltHP; };
    int fmode = -1; float fwAmt = 0.0f;
    if (isFilt (mode)) { fmode = mode; fwAmt = w; } else if (isFilt (mode2)) { fmode = mode2; fwAmt = w2; }
    const bool filtMode = fmode >= 0;
    float oddAmt = -1.0f;                                   // Odd/Even warp (either slot)
    if (mode == WM_OddEven) oddAmt = w; else if (mode2 == WM_OddEven) oddAmt = w2;

    // spectral filter (Spectral type only)
    const int sfType = std::min (2, std::max (0, snap.specFilter[o]));
    const float sfCut = std::min (1.0f, std::max (0.0f, p.specCut)), sfMix = std::min (1.0f, std::max (0.0f, p.specMix));
    const bool sfOn = spectral && sfMix > 0.001f && (sfType != 0 || sfCut < 0.999f);

    OscCommon cm;
    float inc[16], ff[16] = {}, lv[16] = {};
    const float* fr0[16];
    const float* fr1[16];
    const float* fb0[16];       // second mip level (Filter warp modes only)
    const float* fb1[16];
    const float* fq0[16];       // the plain (un-filtered) mip level
    const float* fq1[16];
    for (int u = 0; u < nUni; ++u)
    {
        const float t = nUni > 1 ? (2.0f * (float) u / (float) (nUni - 1) - 1.0f) : 0.0f;
        const double fu = fBase * std::pow (2.0, (double) (t * p.detune * 75.0f) / 1200.0);
        inc[u] = (float) (fu / sampleRate);
        const int lvl = WavetableBank::levelFor ((float) fu * warpMul, sr);
        lv[u] = (float) lvl;
        fr0[u] = frameAt (lvl, f0);
        fr1[u] = frameAt (lvl, f0 + 1);
        fb0[u] = fr0[u]; fb1[u] = fr1[u];
        fq0[u] = fr0[u]; fq1[u] = fr1[u];
        if (filtMode)
        {
            // a harmonic low-pass = a coarser (more band-limited) mip level; blend between two levels for a smooth sweep
            const float lc = fmode == WM_FiltLP ? (float) lvl + fwAmt * (float) (L9 - lvl) : (float) L9 - fwAmt * (float) (L9 - lvl);
            const int lA = std::min (L9, std::max (0, (int) lc)), lB = std::min (L9, lA + 1);
            ff[u] = lc - (float) lA;
            fr0[u] = frameAt (lA, f0); fr1[u] = frameAt (lA, f0 + 1);
            fb0[u] = frameAt (lB, f0); fb1[u] = frameAt (lB, f0 + 1);
        }
    }
    unisonGains (cm, nUni, blend, p.spread, p.detune, p.level, p.pan);

    const float bendExp = 1.0f + w * 3.0f, bendExp2 = 1.0f + w2 * 3.0f;
    float* ph = v.phase[o];
    const float kSize = (float) WavetableBank::kSize;
    auto sampleAt = [kSize, fw] (const float* a, const float* c, float rp)
    {
        rp -= std::floor (rp);
        const float idx = rp * kSize;
        const int ii = std::min ((int) idx, WavetableBank::kSize - 1);
        const float fr = idx - (float) ii;
        const float va = a[ii] + (a[ii + 1] - a[ii]) * fr;
        const float vc = c[ii] + (c[ii + 1] - c[ii]) * fr;
        return va + (vc - va) * fw;
    };
    // low-passed read of the cycle at a (fractional) mip level
    auto lpAt = [&] (float lc, float rp)
    {
        const int lA = std::min (L9, std::max (0, (int) lc)), lB = std::min (L9, lA + 1);
        const float fr = std::min (1.0f, std::max (0.0f, lc - (float) lA));
        return sampleAt (frameAt (lA, f0), frameAt (lA, f0 + 1), rp) * (1.0f - fr) + sampleAt (frameAt (lB, f0), frameAt (lB, f0 + 1), rp) * fr;
    };

    for (int i = 0; i < len; ++i)
    {
        float sl = 0.0f, sr2 = 0.0f, sRaw = 0.0f;
        const float ms = modSrc != nullptr ? modSrc[i] : 0.0f;
        const float ms2 = modSrc2 != nullptr ? modSrc2[i] : 0.0f;
        for (int u = 0; u < nUni; ++u)
        {
            float x = ph[u];
            float rp = warpPhase (mode, w, wm1, bendExp, x, ms);
            rp = warpPhase (mode2, w2, wm2, bendExp2, rp, ms2);
            if (rp < 0.0f) rp = 0.0f;
            if (rp >= 1.0f) rp = 0.99999f;

            float val;
            if (filtMode)
            {
                const float lp = sampleAt (fr0[u], fr1[u], rp) * (1.0f - ff[u]) + sampleAt (fb0[u], fb1[u], rp) * ff[u];
                if (fmode == WM_FiltLP) val = lp;
                else
                {
                    const float full = sampleAt (fq0[u], fq1[u], rp);
                    val = full - std::min (1.0f, fwAmt * 6.0f) * lp;
                }
            }
            else if (oddAmt >= 0.0f)
            {
                const float v0 = sampleAt (fr0[u], fr1[u], rp), v1 = sampleAt (fr0[u], fr1[u], rp + 0.5f);
                const float tt = oddAmt * 2.0f - 1.0f, at = std::abs (tt);
                val = v0 * (1.0f - at) + at * (tt < 0.0f ? 0.5f * (v0 - v1) : 0.5f * (v0 + v1));
            }
            else val = sampleAt (fr0[u], fr1[u], rp);

            if (sfOn)                                            // spectral filter: low / high / band pass of the harmonics, mixed with the dry cycle
            {
                const float lvf = lv[u], span = (float) L9 - lvf;
                float valF;
                if (sfType == 0)      valF = lpAt (lvf + (1.0f - sfCut) * span, rp);
                else if (sfType == 1) valF = val - lpAt ((float) L9 - sfCut * span, rp);
                else                  valF = lpAt (lvf + (1.0f - std::min (1.0f, sfCut + 0.2f)) * span, rp) - lpAt (lvf + (1.0f - std::max (0.0f, sfCut - 0.35f)) * span, rp);
                val += (valF - val) * sfMix;
            }

            val = warpValue (mode, val, w, x, ms);
            val = warpValue (mode2, val, w2, x, ms2);

            sRaw += val * cm.uw[u];
            sl += val * cm.gL[u];
            sr2 += val * cm.gR[u];
            x += inc[u];
            if (x >= 1.0f) x -= 1.0f;
            ph[u] = x;
        }
        raw[i] = sRaw * cm.norm;
        oL[i] = sl;
        oR[i] = sr2;
    }
}

// ------------------------------------------------------------------ Multisample / Sample
void Engine::renderSampleOsc (Voice& v, int o, const OscVals& p, double baseFreq, float* oL, float* oR, float* raw, const float* modSrc, const float* modSrc2, int len)
{
    const sosc::Source* src = snap.src[o];
    const sosc::Zone* z = nullptr;
    if (src != nullptr && ! src->zones.empty()) z = &src->zones[0];
    if (z == nullptr || z->length < 2)
    {
        for (int i = 0; i < len; ++i) oL[i] = oR[i] = raw[i] = 0.0f;
        return;
    }
    const int nUni = snap.unison[o], mode = snap.warpMode[o], mode2 = snap.warp2Mode[o];
    const float w  = std::min (1.0f, std::max (0.0f, p.warp)), w2 = std::min (1.0f, std::max (0.0f, p.warp2));
    const float blend = std::min (1.0f, std::max (0.0f, p.blend));
    const double fBase = baseFreq * std::pow (2.0, ((double) p.pitch + (double) p.coarse + (double) p.fine / 100.0) / 12.0);
    const double rootHz = std::max (1.0, freqForSemis ((double) z->root));
    const double srRatio = z->sr / sampleRate;
    const int loopMode = std::min (2, std::max (0, snap.loopMode[o]));        // (Hold is a granular mode)
    const float ls = snap.loopStart[o], le = snap.loopEnd[o];
    const double len1 = (double) (z->length - 1);
    const double fadeInFrames = (double) snap.loopFadeIn[o] * std::max (0.0, (double) std::abs (le - ls)) * len1 * 0.5;

    OscCommon cm;
    unisonGains (cm, nUni, blend, p.spread, p.detune, p.level, p.pan);
    double step[16];
    for (int u = 0; u < nUni; ++u)
    {
        const float t = nUni > 1 ? (2.0f * (float) u / (float) (nUni - 1) - 1.0f) : 0.0f;
        const double fu = fBase * std::pow (2.0, (double) (t * p.detune * 75.0f) / 1200.0);
        step[u] = fu / rootHz * srRatio;
        if (v.spos[o][u] < 0.0)                                              // start of the note
        {
            const double lsP = (double) std::min (ls, le) * len1, leP = (double) std::max (ls, le) * len1;
            const double start = lsP + (double) std::min (1.0f, std::max (0.0f, p.position)) * (leP - lsP);     // SCAN = where inside the START .. END region the sample starts
            v.spos[o][u] = std::min (len1, std::max (0.0, start));
            v.sdir[o][u] = 1.0f;
        }
    }
    const bool warpOn = mode != WM_Off || mode2 != WM_Off;

    for (int i = 0; i < len; ++i)
    {
        float sl = 0.0f, sr2 = 0.0f, sRaw = 0.0f;
        const float ms = modSrc != nullptr ? modSrc[i] : 0.0f;
        const float ms2 = modSrc2 != nullptr ? modSrc2[i] : 0.0f;
        for (int u = 0; u < nUni; ++u)
        {
            float l = 0.0f, r = 0.0f;
            sosc::samplePlay (*z, v.spos[o][u], v.sdir[o][u], step[u], loopMode, ls, le, snap.loopFade[o], l, r);
            if (fadeInFrames > 1.0 && v.sfade[o][u] < 1.0f)                       // START fade (flag on the start line)
            {
                const float gIn = v.sfade[o][u];
                l *= gIn; r *= gIn;
                v.sfade[o][u] = (float) std::min (1.0, (double) gIn + step[u] / fadeInFrames);
            }
            if (warpOn)
            {
                l = warpValue (mode2, warpValue (mode, l, w, 0.0f, ms), w2, 0.0f, ms2);
                r = warpValue (mode2, warpValue (mode, r, w, 0.0f, ms), w2, 0.0f, ms2);
            }
            sRaw += 0.5f * (l + r) * cm.uw[u];
            sl += l * cm.gL[u];
            sr2 += r * cm.gR[u];
        }
        raw[i] = sRaw * cm.norm;
        oL[i] = sl;
        oR[i] = sr2;
    }
}

// ------------------------------------------------------------------ Granular
void Engine::renderGranular (Voice& v, int o, const OscVals& p, double baseFreq, float* oL, float* oR, float* raw, const float* modSrc, const float* modSrc2, int len)
{
    const sosc::Source* src = snap.src[o];
    const sosc::Zone* z = (src != nullptr && ! src->zones.empty()) ? &src->zones[0] : nullptr;
    if (z == nullptr || z->length < 2)
    {
        for (int i = 0; i < len; ++i) oL[i] = oR[i] = raw[i] = 0.0f;
        return;
    }
    const int mode = snap.warpMode[o], mode2 = snap.warp2Mode[o];
    const float w  = std::min (1.0f, std::max (0.0f, p.warp)), w2 = std::min (1.0f, std::max (0.0f, p.warp2));
    const double fBase = baseFreq * std::pow (2.0, ((double) p.pitch + (double) p.coarse + (double) p.fine / 100.0) / 12.0);
    const double rootHz = std::max (1.0, freqForSemis ((double) z->root));

    sosc::GranularParams gp;
    gp.dens = std::max (1.0f, p.gDens);
    gp.lenSec = std::max (0.005f, p.gLen * 0.001f);
    gp.offset = p.gOffset; gp.dir = p.gDir; gp.pitchSt = p.gPitch;
    gp.r1 = std::min (1.0f, std::max (0.0f, p.gRand1)); gp.r2 = std::min (1.0f, std::max (0.0f, p.gRand2)); gp.r3 = std::min (1.0f, std::max (0.0f, p.gRand3));
    gp.nUni = snap.unison[o];
    gp.detuneCents = p.detune * 75.0f;
    gp.spread = std::min (1.0f, std::max (0.0f, p.spread));
    gp.scan = (double) std::min (1.0f, std::max (0.0f, p.position));
    gp.ratio = (z->sr / sampleRate) * (fBase / rootHz);
    gp.hostSr = sampleRate;
    gp.loopMode = std::min (3, std::max (0, snap.loopMode[o]));
    gp.ls = snap.loopStart[o]; gp.le = snap.loopEnd[o];

    const float panA = (std::min (1.0f, std::max (-1.0f, p.pan)) + 1.0f) * 0.78539816f;
    const float gl = std::cos (panA) * 1.41421356f * p.level, gr = std::sin (panA) * 1.41421356f * p.level;
    const bool warpOn = mode != WM_Off || mode2 != WM_Off;
    auto rnd = [this] { return rand01(); };
    auto& st = v.gran[o];
    for (int i = 0; i < len; ++i)
    {
        float l = 0.0f, r = 0.0f;
        sosc::granularTick (st, *z, gp, rnd, l, r);
        if (warpOn)
        {
            const float ms = modSrc != nullptr ? modSrc[i] : 0.0f, ms2 = modSrc2 != nullptr ? modSrc2[i] : 0.0f;
            l = warpValue (mode2, warpValue (mode, l, w, 0.0f, ms), w2, 0.0f, ms2);
            r = warpValue (mode2, warpValue (mode, r, w, 0.0f, ms), w2, 0.0f, ms2);
        }
        raw[i] = 0.5f * (l + r);
        oL[i] = l * gl;
        oR[i] = r * gr;
    }
}

void Engine::renderVoice (Voice& v, float* outL, float* outR, int len)
{
    if (v.pending && v.retrigGain <= 0.0f)                          // MONO: the old note has faded out, now the new one starts (from zero, fading in)
    {
        v.pending = false;
        startVoice (v, v.pNote, v.pVel, true, true);
    }
    const Snap& b = snap;
    const float sr = (float) sampleRate, invSr = 1.0f / sr;

    // ---- glide (portamento)
    {
        const double diff = v.tgtSemis - v.curSemis;
        if (b.glideMs < 1.0f || std::abs (diff) < 1.0e-4) v.curSemis = v.tgtSemis;
        else
        {
            const float c = b.glideCurve;
            const float tc = (b.glideMs * 0.001f) * (c < 0.0f ? 1.0f - c * 1.5f : 1.0f / (1.0f + c * 3.0f)) / 3.0f;
            v.curSemis += diff * (1.0 - std::exp (-(double) len / ((double) sr * (double) std::max (tc, 0.001f))));
        }
    }

    // ---- LFOs (control rate)
    float src[kNumModSources] = {};
    for (int l = 0; l < kNumLfos; ++l)
    {
        auto& L = v.lfo[l];
        const auto& s = b.lfo[l];
        const int di = D_Lfo1Rate + l;
        float rate;
        if (s.sync) rate = (b.bpm / 60.0f) / s.beats;
        else rate = v.prevDM[di] == 0.0f ? b.base[di]
                                         : ranges[(size_t) di].convertFrom0to1 (std::min (1.0f, std::max (0.0f, b.norm[di] + v.prevDM[di])));
        float ph;
        if (s.mode == 0)                                      // FREE: one shared, always-running phase (+ the Phase knob as an offset)
        {
            ph = (float) (freePh[l] + (double) s.phase);
            ph -= std::floor (ph);
            L.sh = freeSh[l];
        }
        else if (arpOn)                                       // ARP ON: RETRIG / ENVELOPE follow ONE phase that restarts only with a new key group
        {
            const double t = arpT[l] + (double) s.phase;
            ph = s.mode == 2 ? (float) std::min (t, 0.99999) : (float) (t - std::floor (t));
            L.sh = arpSh[l];
        }
        else
        {
            L.phase += rate * (float) len * invSr;
            if (s.mode == 2)                                  // ENVELOPE: play the shape once, then hold its last value
                L.phase = std::min (L.phase, 0.99999f);
            else if (L.phase >= 1.0f)                         // RETRIG: loops, restarted by every note
            {
                L.phase -= std::floor (L.phase);
                if (s.shape == 5) L.sh = rand01() * 2.0f - 1.0f;
            }
            ph = L.phase;
        }
        const float raw = lfoWave (s.shape, ph, s.custom, L.sh) * s.depth;
        if (s.smooth > 0.001f)
        {
            if (! L.primed) { L.smooth = raw; L.primed = true; }      // start AT the first value: no slow fade-in at the beginning of a note
            const float tau = s.smooth * s.smooth * 0.25f + 1.0e-4f;
            L.smooth += (raw - L.smooth) * (1.0f - std::exp (-(float) len * invSr / tau));
            src[MS_Lfo1 + l] = L.smooth;
        }
        else
        {
            L.smooth = raw;
            L.primed = true;
            src[MS_Lfo1 + l] = raw;
        }
    }
    for (int e = 0; e < kNumEnvs; ++e) src[MS_Env1 + e] = v.envVal[e];
    src[MS_Velocity] = v.vel;
    src[MS_Key] = (float) v.note / 127.0f;
    src[MS_ModWheel] = modWheel;
    src[MS_Aftertouch] = aftertouch;
    src[MS_Random] = v.randVal;
    for (int m = 0; m < kNumMacros; ++m) src[MS_Macro1 + m] = b.macro[m];

    // ---- modulation matrix
    float dm[kNumDests] = {};
    for (int i = 0; i < b.nSlots; ++i)
    {
        const auto& sl = b.slots[i];
        const float s = src[sl.src];
        const float x01 = (sl.src >= MS_Lfo1 && sl.src <= MS_Lfo6) ? (s + 1.0f) * 0.5f : s;
        float x = sl.bipolar ? x01 * 2.0f - 1.0f : x01;
        if (sl.expo != 1.0f) x = std::copysign (std::pow (std::abs (x), sl.expo), x);
        dm[sl.dst] += x * sl.amount;
    }
    for (int d : voiceDestList) v.prevDM[d] = dm[d];

    auto M = [&] (int d) -> float
    {
        const float m = dm[d];
        if (m == 0.0f) return b.base[d];
        return ranges[(size_t) d].convertFrom0to1 (std::min (1.0f, std::max (0.0f, b.norm[d] + m)));
    };

    if (shared != nullptr && v.age == liveTarget)
        for (int d : voiceDestList) shared->live.v[(size_t) d].store (M (d), std::memory_order_relaxed);

    // ---- pitch (with configurable pitch-bend range)
    const double bendSemis = pitchBend * (double) (pitchBend >= 0.0 ? b.bendUp : b.bendDown);
    const double baseFreq = freqForSemis (v.curSemis) * std::pow (2.0, bendSemis / 12.0);

    // ---- which signals are needed as FM / AM / RM sources?
    bool srcUsed[kNumWarpSources] = {};
    for (int o = 0; o < kNumOsc; ++o)
    {
        if (b.oscOn[o] && warpUsesSource (b.warpMode[o]) && b.warpSrc[o] != o) srcUsed[std::min (kNumWarpSources - 1, std::max (0, b.warpSrc[o]))] = true;
        if (b.oscOn[o] && warpUsesSource (b.warp2Mode[o]) && b.warp2Src[o] != o) srcUsed[std::min (kNumWarpSources - 1, std::max (0, b.warp2Src[o]))] = true;
    }

    const float subLevel = b.subOn ? M (D_SubLevel) : 0.0f;
    const float noiseLevel = b.noiseOn ? M (D_NoiseLevel) : 0.0f;

    // ---- sub oscillator (unit amplitude buffer)
    float subBuf[kChunk];
    {
        const float subInc = (float) (baseFreq * std::pow (2.0, (double) b.subOct) / (double) sr);
        const bool needSub = b.subOn && (subLevel > 0.0005f || srcUsed[3]);
        for (int i = 0; i < len; ++i)
        {
            float sub = 0.0f;
            if (needSub)
            {
                if (b.subWave == 0)      sub = std::sin (6.28318530718f * v.subPhase);
                else if (b.subWave == 1) sub = 1.0f - 4.0f * std::abs (std::fmod (v.subPhase + 0.25f, 1.0f) - 0.5f);
                else if (b.subWave == 2) sub = v.subPhase < 0.5f ? 0.7f : -0.7f;
                else if (b.subWave == 3) sub = 2.0f * v.subPhase - 1.0f;
                else                     sub = v.subPhase < 0.25f ? 0.7f : -0.7f;
            }
            subBuf[i] = sub;
            v.subPhase += subInc;
            if (v.subPhase >= 1.0f) v.subPhase -= 1.0f;
        }
    }

    // ---- noise / sample (unit amplitude buffer)
    float nzBuf[kChunk];
    {
        const float pitchSemis = M (D_NoisePitch) + M (D_NoiseFine) / 100.0f;
        const bool isSample = b.noiseType == 5;
        const float cutBase = M (D_NoiseCutoff);
        const float nA = 1.0f - std::exp (-6.28318530718f * std::min (cutBase, 0.45f * sr) * invSr);
        const float nAhp = 1.0f - std::exp (-6.28318530718f * std::min (cutBase * 0.5f, 0.45f * sr) * invSr);
        const bool needNoise = b.noiseOn && (noiseLevel > 0.0005f || srcUsed[4]);

        int sampLen = 0;
        const float* sampData = (isSample && nsample != nullptr) ? nsample->data (sampLen) : nullptr;
        const double sampRate = sampData != nullptr ? (double) nsample->sampleRate.load() / (double) sr * std::pow (2.0, ((double) pitchSemis + bendSemis) / 12.0) : 1.0;

        // Pitch for the generated noises (white / pink / brown / tape / circuit): the generator is re-clocked, exactly like a sample played at another speed.
        // Lower = darker and slower, higher = brighter (white noise cannot get any brighter, so a tilt boosts its top end instead).
        const double nrate = std::pow (2.0, ((double) pitchSemis + bendSemis) / 12.0);
        const float tilt = (float) std::min (3.0, std::max (0.0, (nrate - 1.0) * 0.35));

        for (int i = 0; i < len; ++i)
        {
            float nz = 0.0f;
            if (needNoise)
            {
                if (isSample)
                {
                    if (sampData != nullptr && sampLen > 1 && (b.noiseLoop || v.samplePos < (double) sampLen - 1.0))
                    {
                        const int i0 = (int) v.samplePos;
                        const float fr = (float) (v.samplePos - (double) i0);
                        nz = sampData[i0 % sampLen] + (sampData[(i0 + 1) % sampLen] - sampData[i0 % sampLen]) * fr;
                        v.samplePos += sampRate;
                        if (b.noiseLoop && v.samplePos >= (double) sampLen) v.samplePos -= (double) sampLen;
                    }
                }
                else { v.noise.ex.loop = b.noiseLoop; nz = pitchedNoise (v.noise, b.noiseType, nrate, tilt); }
                if (b.noiseLP) { v.noise.lp += nA * (nz - v.noise.lp); nz = v.noise.lp; }
                if (b.noiseHP) { v.noise.hp += nAhp * (nz - v.noise.hp); nz -= v.noise.hp; }
                nz *= 0.5f;
            }
            nzBuf[i] = nz;
        }
    }

    // ---- oscillators (A, B, C) - cross modulation sources read earlier oscillators of this chunk or the previous chunk
    float oL[kNumOsc][kChunk], oR[kNumOsc][kChunk], raw[kNumOsc][kChunk];
    for (int o = 0; o < kNumOsc; ++o)
    {
        const int d0 = D_OscA + o * 8;
        OscVals pv { M (d0 + OD_Pitch), M (d0 + OD_Fine), M (destCoarse (o)), M (destBlend (o)), M (d0 + OD_Position), M (d0 + OD_Spread),
                     M (d0 + OD_Detune), M (d0 + OD_Warp), M (d0 + OD_Level), M (d0 + OD_Pan),
                     M (destOscExtra (o, OX_Warp2)), M (destOscExtra (o, OX_SpecCut)), M (destOscExtra (o, OX_SpecMix)), M (destOscExtra (o, OX_GDens)),
                     M (destOscExtra (o, OX_GLen)), M (destOscExtra (o, OX_GOffset)), M (destOscExtra (o, OX_GDir)), M (destOscExtra (o, OX_GPitch)),
                     M (destOscExtra (o, OX_GRand1)), M (destOscExtra (o, OX_GRand2)), M (destOscExtra (o, OX_GRand3)) };
        if (! b.oscOn[o] || (pv.level < 0.0005f && ! srcUsed[o]))
        {
            for (int i = 0; i < len; ++i) oL[o][i] = oR[o][i] = raw[o][i] = 0.0f;
            continue;
        }
        const float* modSrc = nullptr;
        const float* modSrc2 = nullptr;
        auto sourceOf = [&] (int si) -> const float*
        {
            si = std::min (kNumWarpSources - 1, std::max (0, si));
            if (si == o) return nullptr;
            return si < 3 ? (si < o ? raw[si] : v.prevRaw[si]) : (si == 3 ? subBuf : (si == 4 ? nzBuf : v.prevFilt[si - 5]));
        };
        if (warpUsesSource (b.warpMode[o]))  modSrc  = sourceOf (b.warpSrc[o]);
        if (warpUsesSource (b.warp2Mode[o])) modSrc2 = sourceOf (b.warp2Src[o]);
        renderOsc (v, o, pv, baseFreq, oL[o], oR[o], raw[o], modSrc, modSrc2, len);
    }
    for (int o = 0; o < kNumOsc; ++o)
        for (int i = 0; i < len; ++i) v.prevRaw[o][i] = raw[o][i];

    // ---- pan for sub / noise
    const float subPanA = (std::min (1.0f, std::max (-1.0f, M (D_SubPan))) + 1.0f) * 0.78539816f;
    const float subGL = std::cos (subPanA) * 1.41421356f, subGR = std::sin (subPanA) * 1.41421356f;
    const float noisePanA = (std::min (1.0f, std::max (-1.0f, M (D_NoisePan))) + 1.0f) * 0.78539816f;
    const float noiseGL = std::cos (noisePanA) * 1.41421356f, noiseGR = std::sin (noisePanA) * 1.41421356f;

    // ---- filters (with optional key tracking)
    const bool wantF1 = b.useF1, wantF2 = b.useF2, wantSer = b.useSer;
    const float keyMul = std::pow (2.0f, ((float) v.curSemis - 60.0f) / 12.0f);
    float tCut[2], tRes[2], tDrv[2], tMix[2];
    for (int f = 0; f < 2; ++f)
    {
        const int base = D_F1 + f * 4;
        tCut[f] = std::max (20.0f, M (base + FD_Cutoff) * (b.fKey[f] ? keyMul : 1.0f));
        tRes[f] = M (base + FD_Res); tDrv[f] = M (base + FD_Drive); tMix[f] = M (base + FD_Mix);
    }
    if (! v.fInit)
    {
        for (int f = 0; f < 2; ++f) { v.sCutLog[f] = std::log2 (tCut[f]); v.sRes[f] = tRes[f]; v.sDrv[f] = tDrv[f]; v.sMix[f] = tMix[f]; }
        v.fInit = true;
    }
    // Smooth the filter parameters (12 ms) and re-design the filters every 8 samples: moving a cutoff knob is click- and stair-free.
    const float smoothA = 1.0f - std::exp (-8.0f / (sr * 0.012f));
    auto updateFilters = [&]
    {
        for (int f = 0; f < 2; ++f)
        {
            v.sCutLog[f] += (std::log2 (tCut[f]) - v.sCutLog[f]) * smoothA;
            v.sRes[f] += (tRes[f] - v.sRes[f]) * smoothA;
            v.sDrv[f] += (tDrv[f] - v.sDrv[f]) * smoothA;
            v.sMix[f] += (tMix[f] - v.sMix[f]) * smoothA;
            const float cut = std::exp2 (v.sCutLog[f]);
            const bool direct = f == 0 ? wantF1 : wantF2;
            if (direct) v.flt[(size_t) f].setParams (b.fType[f], cut, v.sRes[f], v.sDrv[f], v.sMix[f]);
            if (wantSer) v.flt[(size_t) f + 2].setParams (b.fType[f], cut, v.sRes[f], v.sDrv[f], v.sMix[f]);
        }
    };

    // ---- per-sample mix / routing / amp
    float fOut[2][kChunk] = {};                       // filter 1 / 2 outputs (mono), used by the NEXT chunk as an FM / PD / AM / RM source
    for (int i = 0; i < len; ++i)
    {
        if ((i & 7) == 0) updateFilters();
        float sL[5], sR[5];
        for (int o = 0; o < kNumOsc; ++o) { sL[o] = oL[o][i]; sR[o] = oR[o][i]; }
        sL[3] = subBuf[i] * subLevel * subGL; sR[3] = subBuf[i] * subLevel * subGR;
        sL[4] = nzBuf[i] * noiseLevel * noiseGL; sR[4] = nzBuf[i] * noiseLevel * noiseGR;

        float byL = 0, byR = 0, f1L = 0, f1R = 0, f2L = 0, f2R = 0, paL = 0, paR = 0, seL = 0, seR = 0;
        for (int s = 0; s < 5; ++s)
        {
            switch (b.route[s])
            {
                case 0:  byL += sL[s]; byR += sR[s]; break;
                case 1:  f1L += sL[s]; f1R += sR[s]; break;
                case 2:  f2L += sL[s]; f2R += sR[s]; break;
                case 3:  paL += sL[s]; paR += sR[s]; break;
                case 5:  {   // Filter Mix: 0 = only filter 1, 0.5 = both, 1 = only filter 2
                    const float m = b.routeMix[s];
                    const float g1 = std::min (1.0f, 2.0f * (1.0f - m)), g2 = std::min (1.0f, 2.0f * m);
                    f1L += sL[s] * g1; f1R += sR[s] * g1; f2L += sL[s] * g2; f2R += sR[s] * g2;
                    break; }
                default: seL += sL[s]; seR += sR[s]; break;
            }
        }

        float totL = byL, totR = byR;
        if (wantF1)
        {
            float l = f1L + paL, r = f1R + paR;
            if (b.fOn[0]) v.flt[0].process (l, r);
            fOut[0][i] = 0.5f * (l + r);
            totL += l; totR += r;
        }
        if (wantF2)
        {
            float l = f2L + paL, r = f2R + paR;
            if (b.fOn[1]) v.flt[1].process (l, r);
            fOut[1][i] = 0.5f * (l + r);
            totL += l; totR += r;
        }
        if (wantSer)
        {
            float l = seL, r = seR;
            if (b.fOn[0]) v.flt[2].process (l, r);
            if (! wantF1) fOut[0][i] = 0.5f * (l + r);
            if (b.fOn[1]) v.flt[3].process (l, r);
            if (! wantF2) fOut[1][i] = 0.5f * (l + r);
            totL += l; totR += r;
        }

        const float e1 = v.env[0].tick (b.env[0], invSr);
        for (int k = 1; k < kNumEnvs; ++k) v.env[k].tick (b.env[k], invSr);
        float amp = e1 * v.vel * 0.5f;
        if (v.pending) { amp *= v.retrigGain; v.retrigGain = std::max (0.0f, v.retrigGain - 1.0f / 64.0f); }          // fading the old note out
        else if (v.retrigGain < 1.0f) { amp *= v.retrigGain; v.retrigGain = std::min (1.0f, v.retrigGain + 1.0f / 128.0f); }      // fading the new note in
        outL[i] += totL * amp;
        outR[i] += totR * amp;
    }

    for (int f = 0; f < 2; ++f)
        for (int i = 0; i < len; ++i) v.prevFilt[f][i] = fOut[f][i];
    for (int e = 0; e < kNumEnvs; ++e) v.envVal[e] = v.env[e].level;
    if (v.env[0].stage == EnvState::Idle) v.active = false;
}
}
