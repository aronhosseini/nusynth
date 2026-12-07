#pragma once
#include "NoiseExtras.h"
#include <juce_audio_processors/juce_audio_processors.h>
#include <array>
#include <vector>
#include "EngineParams.h"
#include "EnvCurve.h"
#include "Filters.h"
#include "MicroTuning.h"
#include "ModDestinations.h"
#include "Wavetables.h"
#include "UserContent.h"
#include "OscSources.h"
#include "SampleOsc.h"
#include "SharedData.h"
#include "Parameters/WarpModes.h"

namespace nusynth
{
/** Polyphonic wavetable engine: 2 wavetable oscillators (unison / warp), sub, noise, 2 filters with per-source routing,
    3 envelopes, 3 LFOs, 16-slot modulation matrix, poly / mono / legato / glide. */
class Engine
{
public:
    Engine() = default;

    void prepare (double sampleRate);
    void bind (juce::AudioProcessorValueTreeState& apvts, const MicroTuning* tuning);
    void process (juce::AudioBuffer<float>& buffer, const juce::MidiBuffer& midi, double bpm);
    void allNotesOff();
    void killAll();      // panic: silence everything immediately
    void setNoiseSample (const NoiseSample* s) { nsample = s; }
    void setShared (SharedData* s) { shared = s; }
    void setOscSources (OscSourceSlot* s) { oscSources = s; }     // array of kNumOsc slots (Multisample / Sample / Granular / Spectral data)

    /** Called once per block BEFORE process(). While the arpeggiator is on, every arp step is a new MIDI note; RETRIG / ENVELOPE LFOs must not
        restart on each step (a slow LFO would never get past its first few milliseconds and seem dead while the keys are held).
        Instead they run from one shared phase that restarts only when a NEW key group is pressed (`restart`). */
    void setArp (bool on, bool restart) { arpOn = on; if (restart) arpRestartPending = true; }

private:
    static constexpr int kChunk = 32;

    struct Snap
    {
        float base[kNumDests] {}, norm[kNumDests] {};
        int tbl[kNumOsc] {}, warpMode[kNumOsc] {}, warpSrc[kNumOsc] {}, unison[kNumOsc] {};
        int oscType[kNumOsc] {}, loopMode[kNumOsc] {}, warp2Mode[kNumOsc] {}, warp2Src[kNumOsc] {}, specFilter[kNumOsc] {};
        float loopStart[kNumOsc] {}, loopEnd[kNumOsc] { 1.0f, 1.0f, 1.0f }, loopFade[kNumOsc] {}, loopFadeIn[kNumOsc] {}, routeMix[5] {};
        const sosc::Source* src[kNumOsc] {};
        float oscPhase[kNumOsc] {};
        int subWave = 0, subOct = 0, noiseType = 0;
        bool noiseHP = false, noiseLP = true;
        int route[5] {};
        bool oscOn[kNumOsc] {}, subOn = true, noiseOn = true, noiseLoop = true;
        bool fOn[2] {}, fKey[2] {}; int fType[2] {};
        float macro[kNumMacros] {}; int bendUp = 2, bendDown = 2;
        bool useF1 = false, useF2 = false, useSer = false;
        struct L { int shape = 1; int mode = 1; /* 0 Free, 1 Retrig, 2 Envelope */ bool sync = false; float beats = 1.0f, depth = 1.0f, phase = 0.0f, smooth = 0.0f; LfoCustom custom; } lfo[kNumLfos];
        struct E { float a = 0.005f, d = 0.3f, s = 0.8f, r = 0.2f, ea = 1.0f, ed = 1.0f, er = 1.0f; } env[kNumEnvs];
        struct Slot { int src = 0, dst = 0; float amount = 0.0f, expo = 1.0f; bool bipolar = true; } slots[kNumModSlots];
        int nSlots = 0;
        int playMode = 0, maxVoices = 16; float glideMs = 0.0f, glideCurve = 0.0f; float bpm = 120.0f; bool portaAlways = true;
    };

    struct EnvState
    {
        enum Stage { Idle, Attack, Decay, Sustain, Release };
        Stage stage = Idle;
        float level = 0.0f, t = 0.0f, startLevel = 0.0f, relStart = 0.0f;
        static constexpr float kInstantAttack = 0.0011f;      // attack at its minimum = a true instant attack
        void noteOn (const Snap::E& e)
        {
            startLevel = level; t = 0.0f; stage = Attack;
            if (e.a <= kInstantAttack) { level = 1.0f; stage = Decay; }          // no ramp at all: full level on the very first sample
        }
        void noteOff() { if (stage != Idle) { relStart = level; t = 0.0f; stage = Release; } }
        float tick (const Snap::E& e, float invSr);
    };

    struct LfoState { float phase = 0.0f, smooth = 0.0f, sh = 0.0f; bool primed = false; /* smoothing starts at the first value, not at 0 */ };

    struct NoiseState
    {
        float b[7] {}; float brown = 0.0f, lp = 0.0f, hp = 0.0f, tape = 0.0f, sh = 0.0f, prev = 0.0f;
        double acc = 0.0; float cur = 0.0f, last = 0.0f, tiltPrev = 0.0f;       // pitch: noise generator clock (resampling) + tilt
        noisex::State ex;                                                         // extra (Serum-style) noise types, index >= 6
    };

    struct Voice
    {
        bool active = false, held = false, sustained = false, monoVoice = false;
        bool pending = false;                 // MONO: a new note waits until the old one has faded out (no click)
        int pNote = 0;
        float pVel = 0.0f;
        float retrigGain = 1.0f;              // 0 -> 1 in ~3 ms after a hard retrigger (Mono): no click when the envelope restarts from zero
        int note = 60; float vel = 1.0f; uint64_t age = 0;
        double curSemis = 60.0, tgtSemis = 60.0;
        float phase[kNumOsc][16] {};
        double spos[kNumOsc][16] {};          // sample read positions (-1 = start of the note)
        float sdir[kNumOsc][16] {};
        float sfade[kNumOsc][16] {};          // start fade-in of a sample 0 -> 1
        float tilt[kNumOsc][2] {};            // multisample timbre filter state
        sosc::GranularState gran[kNumOsc];
        float subPhase = 0.0f, randVal = 0.0f;
        double samplePos = 0.0;
        float sCutLog[2] {}, sRes[2] {}, sDrv[2] {}, sMix[2] {};   // smoothed filter parameters (no zipper noise)
        bool fInit = false;
        float prevRaw[kNumOsc][kChunk] {};
        float prevFilt[2][kChunk] {};            // outputs of filter 1 / 2 in the previous chunk (FM / PD / AM / RM source)
        EnvState env[kNumEnvs];
        float envVal[kNumEnvs] {};
        LfoState lfo[kNumLfos];
        NoiseState noise;
        float prevDM[kNumDests] {};
        std::array<FilterUnit, 4> flt;   // 0: F1 (direct/parallel)  1: F2 (direct/parallel)  2: F1 (series)  3: F2 (series)
    };

    struct OscVals { float pitch, fine, coarse, blend, position, spread, detune, warp, level, pan;
                     float warp2, specCut, specMix, gDens, gLen, gOffset, gDir, gPitch, gRand1, gRand2, gRand3; };

    void snapshot (double bpm);
    void computeFxMod (int numSamples);
    void handleMidi (const juce::MidiMessage& m);
    void noteOn (int note, float vel);
    void noteOff (int note);
    void startVoice (Voice& v, int note, float vel, bool hardRetrig = false, bool immediate = false);
    Voice* allocVoice (int note);
    void enforcePolyphony();            // never more sounding voices than the POLYPHONY setting (exactly the number you set)
    void releaseVoice (Voice& v);
    Voice* findFree();
    Voice* steal();
    void renderRange (juce::AudioBuffer<float>& buf, int start, int end);
    void renderVoice (Voice& v, float* outL, float* outR, int len);
    void renderOsc (Voice& v, int o, const OscVals& p, double baseFreq, float* oL, float* oR, float* raw, const float* modSrc, const float* modSrc2, int len);
    void renderSampleOsc (Voice& v, int o, const OscVals& p, double baseFreq, float* oL, float* oR, float* raw, const float* modSrc, const float* modSrc2, int len);
    void renderGranular (Voice& v, int o, const OscVals& p, double baseFreq, float* oL, float* oR, float* raw, const float* modSrc, const float* modSrc2, int len);
    double freqForSemis (double semis) const;
    float noiseTick (NoiseState& n, int type);
    float pitchedNoise (NoiseState& n, int type, double rate, float tilt);
    uint32_t nextRand() { rng = rng * 1664525u + 1013904223u; return rng; }
    float rand01() { return (float) (nextRand() >> 8) / 16777216.0f; }

    double sampleRate = 44100.0;
    EngineParams params;
    const MicroTuning* tuning = nullptr;
    const NoiseSample* nsample = nullptr;
    SharedData* shared = nullptr;
    OscSourceSlot* oscSources = nullptr;
    bool glideNow = true;
    std::int64_t clockSamples = 0, lastNoteOnClock = -1000000;      // legato chord detection (notes within 40 ms count as one chord)
    int leadIdx = -1;                                                // legato: the voice the following keys glide on             // does the note that is starting glide? (PORTA ALWAYS, or another key is held)
    uint64_t liveTarget = 0;
    LfoState gLfo[kNumLfos];          // free-running LFOs used to modulate the effects
    double freePh[kNumLfos] {};       // shared phase for LFOs in FREE mode (keeps running between notes)
    float freeSh[kNumLfos] {};        // shared sample & hold value for FREE mode
    bool arpOn = false, arpRestartPending = false;
    double arpT[kNumLfos] {};         // ARP ON: elapsed LFO cycles since the last NEW key group was pressed (shared by all voices)
    float arpSh[kNumLfos] {};         // ARP ON: shared sample & hold value
    std::vector<int> voiceDestList, fxDestList;     // see isVoiceDest()
    std::array<std::atomic<float>*, kNumDests> destBase {};
    std::array<juce::NormalisableRange<float>, kNumDests> ranges;
    Snap snap;
    std::array<Voice, kNumVoices> voices;
    std::vector<int> monoStack;
    uint64_t ageCounter = 0;
    uint32_t rng = 12345u;
    double pitchBend = 0.0, pitchBendTarget = 0.0, lastSemis = 60.0;
    bool lastValid = false, sustainDown = false;
    float modWheel = 0.0f, aftertouch = 0.0f;
    std::atomic<float>* dummy = nullptr;
};
}
