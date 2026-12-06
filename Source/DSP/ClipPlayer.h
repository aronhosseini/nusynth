#pragma once
// Clip player core (plain C++): the keys you hold trigger the active clip, transposed by the key. Sample accurate note on / off output.
#include <cstdint>
#include <vector>
#include "ClipData.h"

namespace nusynth
{
struct MidiEv { int sample; bool on; int note; int vel; };

struct ClipSettings
{
    int slot = 0;                // active clip 0..11
    bool mono = true, retrig = false, veloTrig = false, noteGate = true, fixedPitch = false;
    int trans = 0;               // semitones
    int mode = 0;                // 0 normal, 1 reverse, 2 ping-pong
    float rateMul = 1.0f;        // 0.25 .. 4
    double launchQ = 0.25;       // beats, 0 = off
};

struct KeyEv { int sample; bool on; int key; int vel; };

class ClipPlayer
{
public:
    void prepare (double sr) { sampleRate = sr; reset(); }
    void reset()
    {
        players.clear(); held.clear(); pending.clear();
        for (auto& c : counts) c = 0;
        clock = 0; gBeat = 0.0; uiPos = -1.0f;
    }
    float playhead() const noexcept { return uiPos; }                    // clip position of the first player in beats (-1 = idle)

    /** Plays a clip with a virtual key (the preview button of a clip slot). slot < 0 stops it. */
    void setPreview (int slot) { previewSlot = slot; previewChanged = true; }

    /** keys = key events of this block (sorted by sample). Appends the note events to `out`. */
    void process (int numSamples, double bpm, const ClipSet* set, const ClipSettings& s, const std::vector<KeyEv>& keys, std::vector<MidiEv>& out)
    {
        if (set == nullptr) return;
        const double bpsBase = std::max (20.0, bpm) / 60.0 / sampleRate;                // beats per sample at 1x
        int pos = 0;
        if (previewChanged)
        {
            previewChanged = false;
            keyOff (-1, 0, s, out);
            if (previewSlot >= 0) keyOn (-1, 100, 0, s, bpsBase);
        }
        for (const auto& k : keys)
        {
            const int t = std::min (std::max (k.sample, pos), numSamples);
            advance (pos, t, bpsBase, set, s, out);
            pos = t;
            if (k.on) keyOn (k.key, k.vel, t, s, bpsBase); else keyOff (k.key, t, s, out);
        }
        advance (pos, numSamples, bpsBase, set, s, out);
        flushPending (numSamples, out);
        clock += numSamples;
        gBeat += (double) numSamples * bpsBase;
        uiPos = players.empty() ? -1.0f : (float) players.front().pos;
    }

    void allNotesOff (int sample, std::vector<MidiEv>& out)
    {
        for (int n = 0; n < 128; ++n) if (counts[n] > 0) { out.push_back ({ sample, false, n, 0 }); counts[n] = 0; }
        pending.clear(); players.clear(); held.clear();
    }

private:
    struct Player { int key, vel; double pos = 0.0; int wait = 0; long loops = 0; };
    struct Pending { std::int64_t offAt; int note; int owner; };

    int activeSlot (const ClipSettings& s) const { return previewSlot >= 0 && keyIsPreview ? previewSlot : s.slot; }

    void keyOn (int key, int vel, int sample, const ClipSettings& s, double bps)
    {
        (void) sample;
        if (key < 0) keyIsPreview = true;
        int wait = 0;
        if (s.launchQ > 0.0)
        {
            const double r = std::fmod (gBeat, s.launchQ);
            if (r > 1.0e-6) wait = (int) std::ceil ((s.launchQ - r) / bps);
        }
        if (key >= 0) { held.erase (std::remove (held.begin(), held.end(), key), held.end()); held.push_back (key); }
        if (s.mono && key >= 0)
        {
            if (players.empty()) players.push_back ({ key, vel, 0.0, wait, 0 });
            else
            {
                auto& p = players.front();
                const int oldKey = p.key;
                p.key = key; p.vel = vel;
                if (s.retrig) { p.pos = 0.0; p.loops = 0; p.wait = wait; stopOwner (oldKey, sample, true); }
            }
            return;
        }
        for (auto& p : players) if (p.key == key) { p.pos = 0.0; p.loops = 0; p.wait = wait; p.vel = vel; return; }
        players.push_back ({ key, vel, 0.0, wait, 0 });
    }

    void keyOff (int key, int sample, const ClipSettings& s, std::vector<MidiEv>& out)
    {
        if (key < 0) { keyIsPreview = false; }
        held.erase (std::remove (held.begin(), held.end(), key), held.end());
        if (s.mono && key >= 0 && ! held.empty() && ! players.empty())               // mono: fall back to the key still held
        {
            if (players.front().key == key) players.front().key = held.back();
            return;
        }
        for (size_t i = 0; i < players.size(); ++i)
            if (players[i].key == key)
            {
                if (s.noteGate) stopOwnerOut (key, sample, out);
                players.erase (players.begin() + (long) i);
                break;
            }
    }

    void stopOwner (int owner, int sample, bool) { stopped.push_back ({ sample, owner }); }
    void stopOwnerOut (int owner, int sample, std::vector<MidiEv>& out)
    {
        for (size_t i = 0; i < pending.size();)
            if (pending[i].owner == owner) { emitOff (pending[i].note, sample, out); pending.erase (pending.begin() + (long) i); }
            else ++i;
    }

    void emitOn (int note, int vel, int sample, std::vector<MidiEv>& out)
    {
        ++counts[note];
        out.push_back ({ sample, true, note, vel });
    }
    void emitOff (int note, int sample, std::vector<MidiEv>& out)
    {
        if (counts[note] <= 0) return;
        if (--counts[note] == 0) out.push_back ({ sample, false, note, 0 });
    }

    void advance (int from, int to, double bpsBase, const ClipSet* set, const ClipSettings& s, std::vector<MidiEv>& out)
    {
        for (const auto& st : stopped) stopOwnerOut (st.second, st.first, out);
        stopped.clear();
        const int n = to - from;
        if (n <= 0) return;
        const double bps = bpsBase * (double) s.rateMul;
        for (auto& p : players)
        {
            const Clip& clip = set->clips[std::min (kNumClips - 1, std::max (0, p.key < 0 ? previewSlot : s.slot))];
            int avail = n, cursor = from;
            if (p.wait > 0) { const int w = std::min (p.wait, avail); p.wait -= w; avail -= w; cursor += w; }
            double remain = (double) avail * bps, t = p.pos;
            const double len = (double) clip.length;
            int guard = 0;
            while (remain > 1.0e-9 && guard++ < 64)
            {
                const bool reversed = s.mode == 1 || (s.mode == 2 && (p.loops % 2) == 1);
                const double segEnd = std::min (len, t + remain);
                for (const auto& note : clip.notes)
                {
                    const double ns = reversed ? std::max (0.0, len - (double) note.start - (double) note.len) : (double) note.start;
                    if (ns >= len - 1.0e-9 || ns < t - 1.0e-9 || ns >= segEnd - 1.0e-9) continue;
                    const int at = cursor + (int) ((ns - t) / bps);
                    int pitch = note.pitch + s.trans + ((s.fixedPitch || p.key < 0) ? 0 : (p.key - 60));
                    pitch = std::min (127, std::max (0, pitch));
                    int vel = note.vel;
                    if (s.veloTrig && p.key >= 0) vel = std::max (1, std::min (127, vel * p.vel / 127));
                    emitOn (pitch, vel, at, out);
                    const std::int64_t offAt = clock + at + std::max<std::int64_t> (1, (std::int64_t) ((double) note.len * 0.95 / bps));
                    pending.push_back ({ offAt, pitch, p.key });
                }
                const double used = segEnd - t;
                cursor += (int) (used / bps);
                remain -= used;
                t = segEnd;
                if (t >= len - 1.0e-9) { t = 0.0; ++p.loops; }
            }
            p.pos = t;
        }
    }

    void flushPending (int numSamples, std::vector<MidiEv>& out)
    {
        const std::int64_t end = clock + numSamples;
        for (size_t i = 0; i < pending.size();)
            if (pending[i].offAt < end) { emitOff (pending[i].note, (int) std::max<std::int64_t> (0, pending[i].offAt - clock), out); pending.erase (pending.begin() + (long) i); }
            else ++i;
    }

    double sampleRate = 44100.0, gBeat = 0.0;
    std::int64_t clock = 0;
    std::vector<Player> players;
    std::vector<int> held;
    std::vector<Pending> pending;
    std::vector<std::pair<int, int>> stopped;
    int counts[128] {};
    int previewSlot = -1;
    bool previewChanged = false, keyIsPreview = false;
    float uiPos = -1.0f;
};
}
