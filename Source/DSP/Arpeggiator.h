#pragma once
#include <juce_audio_processors/juce_audio_processors.h>
#include <vector>
#include <algorithm>
#include "Parameters/ParameterIDs.h"
#include "PatternOrder.h"
#include "ArpSteps.h"

namespace nusynth
{
/** MIDI-in -> MIDI-out arpeggiator, sample accurate, tempo from the host. */
class Arpeggiator
{
public:
    void prepare (double sr)
    {
        sampleRate = sr;
        held.reserve (64); seq.reserve (256); sounding.reserve (64); pass.reserve (128);
        reset();
    }

    void bind (juce::AudioProcessorValueTreeState& a)
    {
        auto g = [&a] (const juce::String& id) { return a.getRawParameterValue (id); };
        on = g (ids::arpOn);  pattern = g (ids::arpPattern);  octaves = g (ids::arpOctaves);  gate = g (ids::arpGate);  swing = g (ids::arpSwing);  rate = g (ids::arpRate);
        mode = g ("arp_mode");  trPattern = g ("arp_transpose");  shift = g ("arp_shift");  range = g ("arp_range");
        latch = g ("arp_latch");  thru = g ("arp_thru");  offset = g ("arp_offset");  repeats = g ("arp_repeats");  chance = g ("arp_chance");
        rtLaunch = g ("arp_retrigLaunch");  rtNote = g ("arp_retrigNote");  rtFirst = g ("arp_retrigFirst");  rtRate = g ("arp_retrigRate");
        velRetrig = g ("arp_velRetrig");  velDecay = g ("arp_velDecay");  velTarget = g ("arp_velTarget");
        launchQ = g ("arp_launchQ");  trip = g ("arp_trip");  dot = g ("arp_dot");
    }

    void setSteps (ArpSteps* s) { steps = s; }

    /** True while the arpeggiator is switched on and the ARP / CLIP switch is on ARP. */
    bool isActive() const noexcept { return on != nullptr && on->load() > 0.5f && (mode == nullptr || mode->load() < 0.5f); }

    /** True once after a NEW key group was pressed (first key while nothing was held, or the arp was switched on with keys down).
        The engine uses it to restart the LFOs once per key press instead of once per arp step. */
    bool consumeRestart() noexcept { const bool r = restartFlag; restartFlag = false; return r; }

    /** Switches the arpeggiator off without re-playing the held keys (used while the CLIP player is on): note-offs for what still sounds. */
    void silence (juce::MidiBuffer& out)
    {
        out.clear();
        for (int n : sounding) out.addEvent (juce::MidiMessage::noteOff (1, n), 0);
        sounding.clear(); held.clear(); pass.clear(); wasOn = false; physDown = 0;
    }

    void reset()
    {
        restartFlag = false;
        held.clear(); sounding.clear(); pass.clear();
        stepCountdown = 0.0; offCountdown = 0.0; stepCounter = 0; wasOn = false; physDown = 0; beatClock = 0.0; lastRetrigBlock = -1;
        order.reset(); trOrder.reset();
    }

    void process (const juce::MidiBuffer& in, juce::MidiBuffer& out, int numSamples, double bpm)
    {
        out.clear();
        const bool isOn = isActive();

        if (! isOn)
        {
            if (wasOn)
            {
                for (int n : sounding) out.addEvent (juce::MidiMessage::noteOff (1, n), 0);
                sounding.clear();
                for (auto& h : held)
                {
                    out.addEvent (juce::MidiMessage::noteOn (1, h.note, (juce::uint8) h.vel), 0);
                    pass.push_back (h.note);
                }
                held.clear();
                wasOn = false;
            }
            for (const auto meta : in)
            {
                const auto m = meta.getMessage();
                if (m.isNoteOn()) pass.push_back (m.getNoteNumber());
                else if (m.isNoteOff()) pass.erase (std::remove (pass.begin(), pass.end(), m.getNoteNumber()), pass.end());
                out.addEvent (m, meta.samplePosition);
            }
            beatClock += (double) numSamples / sampleRate * std::max (20.0, bpm) / 60.0;
            return;
        }

        if (! wasOn)
        {
            for (int n : pass)
            {
                out.addEvent (juce::MidiMessage::noteOff (1, n), 0);
                held.push_back ({ n, 100, orderCounter++ });
            }
            physDown = (int) pass.size();
            pass.clear();
            stepCountdown = 0.0; stepCounter = 0;
            if (! held.empty()) restartFlag = true;
            wasOn = true;
        }

        const double beatsTable[9] = { 4.0, 2.0, 1.0, 0.5, 0.25, 0.125, 2.0 / 3.0, 1.0 / 3.0, 1.0 / 6.0 };
        double beats = beatsTable[std::min (8, std::max (0, (int) rate->load()))];
        if (trip != nullptr && trip->load() > 0.5f) beats *= 2.0 / 3.0;
        if (dot != nullptr && dot->load() > 0.5f)   beats *= 1.5;
        bps = std::max (20.0, bpm) / 60.0 / sampleRate;                                   // beats per sample
        baseStep = beats * 60.0 / std::max (20.0, bpm) * sampleRate;

        const bool latchOn = latch != nullptr && latch->load() > 0.5f;
        if (! latchOn && latchWas && physDown <= 0)                                        // latch switched off: let go
        {
            held.clear();
            for (int n : sounding) out.addEvent (juce::MidiMessage::noteOff (1, n), 0);
            sounding.clear();
        }
        latchWas = latchOn;
        const bool thruOn = thru != nullptr && thru->load() > 0.5f;

        int pos = 0;
        for (const auto meta : in)
        {
            const int t = std::min (std::max (meta.samplePosition, pos), numSamples);
            advance (pos, t, out);
            pos = t;
            const auto m = meta.getMessage();
            if (m.isNoteOn())
            {
                if (thruOn) out.addEvent (m, t);
                if (latchOn && physDown <= 0) held.clear();                                // a new chord replaces the latched one
                ++physDown;
                const bool wasEmpty = held.empty();
                held.push_back ({ m.getNoteNumber(), (int) m.getVelocity(), orderCounter++ });
                const bool launchRetrig = (rtLaunch == nullptr || rtLaunch->load() > 0.5f) && wasEmpty;
                const bool noteRetrig = rtNote != nullptr && rtNote->load() > 0.5f && (rtFirst == nullptr || rtFirst->load() < 0.5f || wasEmpty);
                if (launchRetrig || noteRetrig)
                {
                    stepCounter = 0; order.reset(); trOrder.reset(); velStep = 0;
                    stepCountdown = (wasEmpty ? quantWait() : 0.0);
                }
                if (wasEmpty) { if (launchRetrig) restartFlag = true; else if (stepCountdown <= 0.0) stepCountdown = 0.0; }
            }
            else if (m.isNoteOff())
            {
                if (thruOn) out.addEvent (m, t);
                physDown = std::max (0, physDown - 1);
                if (! latchOn)
                {
                    held.erase (std::remove_if (held.begin(), held.end(), [&m] (const Held& h) { return h.note == m.getNoteNumber(); }), held.end());
                    if (held.empty())
                    {
                        for (int n : sounding) out.addEvent (juce::MidiMessage::noteOff (1, n), t);
                        sounding.clear();
                    }
                }
            }
            else out.addEvent (m, t);
        }
        advance (pos, numSamples, out);
        beatClock += (double) numSamples * bps;
    }

private:
    struct Held { int note, vel; int order; };

    /** Samples until the next launch-quantize grid line (0 = start at once). */
    double quantWait() const
    {
        static const double q[6] = { 0.0, 0.25, 0.5, 1.0, 2.0, 4.0 };
        const double grid = launchQ != nullptr ? q[std::min (5, std::max (0, (int) launchQ->load()))] : 0.0;
        if (grid <= 0.0) return 0.0;
        const double r = std::fmod (beatClock, grid);
        return r < 1.0e-6 ? 0.0 : (grid - r) / bps;
    }

    void advance (int from, int to, juce::MidiBuffer& out)
    {
        double pos = (double) from;
        const double end = (double) to;
        int guard = 0;
        while (guard++ < 256)
        {
            const double kInf = 1.0e30;
            const double nextStep = held.empty() ? kInf : pos + stepCountdown;
            const double nextOff = sounding.empty() ? kInf : pos + offCountdown;
            const double nxt = std::min (nextStep, nextOff);
            if (nxt >= end)
            {
                const double dt = end - pos;
                if (! held.empty()) stepCountdown -= dt;
                if (! sounding.empty()) offCountdown -= dt;
                break;
            }
            const double dt = nxt - pos;
            if (! held.empty()) stepCountdown -= dt;
            if (! sounding.empty()) offCountdown -= dt;
            pos = nxt;
            const int sp = std::min (std::max ((int) pos, from), std::max (from, to - 1));

            if (! sounding.empty() && offCountdown <= 1.0e-9)
            {
                for (int n : sounding) out.addEvent (juce::MidiMessage::noteOff (1, n), sp);
                sounding.clear();
            }
            if (! held.empty() && stepCountdown <= 1.0e-9)
            {
                for (int n : sounding) out.addEvent (juce::MidiMessage::noteOff (1, n), sp);
                sounding.clear();
                triggerStep (out, sp);
            }
        }
    }

    void triggerStep (juce::MidiBuffer& out, int sp)
    {
        const int pat = (int) pattern->load();
        std::vector<Held> sorted (held.begin(), held.end());
        if (pat == 5) std::sort (sorted.begin(), sorted.end(), [] (const Held& a, const Held& b) { return a.order < b.order; });
        else          std::sort (sorted.begin(), sorted.end(), [] (const Held& a, const Held& b) { return a.note < b.note; });

        seq.clear();
        const int oct = std::max (1, (int) octaves->load());
        for (int o = 0; o < oct; ++o)
            for (const auto& h : sorted)
                if (h.note + 12 * o <= 127) seq.push_back ({ h.note + 12 * o, h.vel, h.order });
        if (seq.empty()) return;
        const int n = (int) seq.size();

        // restart every N beats (RETRIGGER > RATE)
        if (rtRate != nullptr)
        {
            static const double rb[6] = { 0.0, 4.0, 2.0, 1.0, 0.5, 0.25 };
            const double r = rb[std::min (5, std::max (0, (int) rtRate->load()))];
            if (r > 0.0)
            {
                const int blk = (int) std::floor ((beatClock + (double) sp * bps) / r);
                if (blk != lastRetrigBlock) { if (lastRetrigBlock >= 0) { stepCounter = 0; order.reset(); trOrder.reset(); velStep = 0; } lastRetrigBlock = blk; }
            }
            else lastRetrigBlock = -1;
        }

        auto rnd = [this] { return rng(); };
        const int k0 = stepCounter;
        const int cyc = PatternOrder::cycleLength (pat, n);
        const int cycles = k0 / std::max (1, cyc);
        const int rep = repeats != nullptr ? (int) repeats->load() : 33;
        const bool finished = rep < 33 && k0 >= rep * cyc;                                  // REPEATS reached: silent until the next retrigger
        const bool skip = chance != nullptr && (int) (rnd() % 100u) >= (int) chance->load();

        if (k0 % std::max (1, cyc) == 0)                                                   // transpose pattern: one transposition step per pattern cycle
        {
            const int R = range != nullptr ? (int) range->load() : 0;
            trCache = R > 0 ? trOrder.index ((int) trPattern->load(), cycles, R + 1, rnd) * (shift != nullptr ? (int) shift->load() : 0) : 0;
        }
        const int tr = trCache;
        const int off = offset != nullptr ? (int) offset->load() : 0;

        float velScale = 1.0f; int velAbs = -1;
        if (velRetrig != nullptr && velRetrig->load() > 0.5f)
        {
            const float f = 1.0f - 0.35f * (velDecay != nullptr ? velDecay->load() : 0.0f) * 0.01f;
            velAbs = (int) std::round ((velTarget != nullptr ? velTarget->load() : 100.0f) * 0.01f * 127.0f);
            velScale = std::pow (f, (float) velStep);
        }
        // step grid of the editor: each step has a velocity bar and can be muted (loop markers choose the repeating part)
        int stepVel = 127;
        bool stepMute = false;
        if (steps != nullptr)
        {
            const int ls = steps->loopStart.load(), le = std::max (ls, steps->loopEnd.load());
            const int idx = ls + ((k0 + std::max (0, off)) % (le - ls + 1));
            steps->current.store (idx);
            stepVel = steps->vel[(size_t) idx].load();
            stepMute = steps->mute[(size_t) idx].load();
        }
        auto velocityOf = [&] (int v0)
        {
            const int v = velAbs < 0 ? v0 : std::max (1, std::min (127, (int) std::round ((float) velAbs + ((float) v0 - (float) velAbs) * velScale)));
            return std::max (1, std::min (127, v * stepVel / 127));
        };

        if (! finished && ! skip && ! stepMute)
        {
            if (pat == 6)   // chord
            {
                for (const auto& h : seq)
                {
                    const int note = std::min (127, std::max (0, h.note + tr));
                    out.addEvent (juce::MidiMessage::noteOn (1, note, (juce::uint8) velocityOf (h.vel)), sp);
                    sounding.push_back (note);
                }
            }
            else
            {
                const int idx = order.index (pat, k0 + off, n, rnd);
                auto h = seq[(size_t) idx];
                if (pat == 15 && ((k0 + off) % 2) == 1 && h.note + 12 <= 127) h.note += 12;                // octave jump
                const int note = std::min (127, std::max (0, h.note + tr));
                out.addEvent (juce::MidiMessage::noteOn (1, note, (juce::uint8) velocityOf (h.vel)), sp);
                sounding.push_back (note);
            }
            ++velStep;
        }

        const double sw = (double) swing->load() * 0.5;
        const double len = baseStep * ((stepCounter % 2 == 0) ? (1.0 + sw) : (1.0 - sw));
        stepCountdown += len;
        offCountdown = std::max (1.0, baseStep * (double) gate->load());
        ++stepCounter;
    }

    unsigned rng() { seed = seed * 1664525u + 1013904223u; return seed >> 8; }

    std::atomic<float> *on = nullptr, *pattern = nullptr, *octaves = nullptr, *gate = nullptr, *swing = nullptr, *rate = nullptr;
    std::atomic<float> *mode = nullptr, *trPattern = nullptr, *shift = nullptr, *range = nullptr, *latch = nullptr, *thru = nullptr, *offset = nullptr, *repeats = nullptr, *chance = nullptr;
    std::atomic<float> *rtLaunch = nullptr, *rtNote = nullptr, *rtFirst = nullptr, *rtRate = nullptr, *velRetrig = nullptr, *velDecay = nullptr, *velTarget = nullptr;
    std::atomic<float> *launchQ = nullptr, *trip = nullptr, *dot = nullptr;
    double sampleRate = 44100.0, baseStep = 11025.0, stepCountdown = 0.0, offCountdown = 0.0, bps = 1.0e-5, beatClock = 0.0;
    std::vector<Held> held, seq;
    std::vector<int> sounding, pass;
    int stepCounter = 0, orderCounter = 0, physDown = 0, velStep = 0, lastRetrigBlock = -1, trCache = 0;
    bool wasOn = false, restartFlag = false, latchWas = false;
    unsigned seed = 7u;
    ArpSteps* steps = nullptr;
    PatternOrder order, trOrder;
};
}
