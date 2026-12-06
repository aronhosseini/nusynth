#pragma once
#include <juce_audio_processors/juce_audio_processors.h>
#include "ArpSteps.h"
#include "ChordMemory.h"

namespace nusynth
{
/** Keeps the step grid of the arp editor and the chord memory slots (kept in the plug-in state as text, so presets carry them) in sync with the
    atomics the audio thread reads. The editor changes the atomics and calls commit...(); loading a preset / the host state is picked up by the timer. */
class ArpChordSync : private juce::Timer
{
public:
    ArpChordSync (juce::AudioProcessorValueTreeState& a, ArpSteps& s, ChordMemory& c) : apvts (a), steps (s), chord (c) {}
    ~ArpChordSync() override { stopTimer(); }
    void start() { check(); startTimerHz (8); }

    void commitSteps() { lastSteps = steps.toString(); apvts.state.setProperty ("arpSteps", juce::String (lastSteps), nullptr); }
    void commitChord() { lastChord = chord.toString(); apvts.state.setProperty ("chordMem", juce::String (lastChord), nullptr); }

    void check()
    {
        const auto st = apvts.state.getProperty ("arpSteps").toString().toStdString();
        if (st != lastSteps) { lastSteps = st; steps.fromString (st); ++revision; }
        const auto ch = apvts.state.getProperty ("chordMem").toString().toStdString();
        if (ch != lastChord) { lastChord = ch; if (ch.empty()) chord.setDefaults(); else chord.fromString (ch); ++revision; }
    }
    int revisionNow() const noexcept { return revision.load(); }

private:
    void timerCallback() override { check(); }
    juce::AudioProcessorValueTreeState& apvts;
    ArpSteps& steps;
    ChordMemory& chord;
    std::string lastSteps, lastChord;
    std::atomic<int> revision { 0 };
};
}
