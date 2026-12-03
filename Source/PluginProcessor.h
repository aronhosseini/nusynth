#pragma once
#include <juce_audio_processors/juce_audio_processors.h>
#include <juce_audio_devices/juce_audio_devices.h>
#include <juce_audio_utils/juce_audio_utils.h>
#include "DSP/MicroTuning.h"
#include "DSP/Engine.h"
#include "DSP/Arpeggiator.h"
#include "DSP/Fx.h"
#include "DSP/UserContent.h"
#include "AI/PromptBridge.h"
#include "Presets/PresetManager.h"
#include "Presets/UndoHistory.h"
#include "DSP/SharedData.h"
#include "DSP/OscSourceManager.h"
#include "DSP/ClipManager.h"
#include <map>
#include "DSP/ClipPlayer.h"
#include "DSP/ArpChordSync.h"

class NuSynthAudioProcessor final : public juce::AudioProcessor
{
public:
    NuSynthAudioProcessor();
    ~NuSynthAudioProcessor() override { keyboardState.removeListener (&collector); nusynth::unregisterShared (&apvts); }

    void prepareToPlay (double sampleRate, int samplesPerBlock) override;
    void releaseResources() override {}
    bool isBusesLayoutSupported (const BusesLayout&) const override;
    void processBlock (juce::AudioBuffer<float>&, juce::MidiBuffer&) override;

    juce::AudioProcessorEditor* createEditor() override;
    bool hasEditor() const override { return true; }

    const juce::String getName() const override { return "NuSynth"; }
    bool acceptsMidi() const override  { return true; }
    bool producesMidi() const override { return false; }
    bool isMidiEffect() const override { return false; }
    double getTailLengthSeconds() const override { return 3.0; }

    int getNumPrograms() override { return 1; }
    int getCurrentProgram() override { return 0; }
    void setCurrentProgram (int) override {}
    const juce::String getProgramName (int) override { return {}; }
    void changeProgramName (int, const juce::String&) override {}

    void getStateInformation (juce::MemoryBlock&) override;
    void setStateInformation (const void*, int) override;

    juce::AudioProcessorValueTreeState apvts;
    nusynth::PromptBridge& getPromptBridge() { return promptBridge; }
    nusynth::PresetManager& getPresets() { return presets; }
    nusynth::UserContent& getUserContent() { return userContent; }
    const nusynth::NoiseSample& getNoiseSample() const { return noiseSample; }
    nusynth::UndoHistory& getUndo() { return undo; }
    nusynth::OscSourceManager& getOscSources() { return oscSrc; }
    nusynth::ClipManager& getClips() { return clips; }
    nusynth::ArpSteps& getArpSteps() { return arpSteps; }
    nusynth::ChordMemory& getChord() { return chord; }
    nusynth::ArpChordSync& getArpChordSync() { return arpChordSync; }

    /** Plays a note straight into the engine (piano roll / chord keys audition), bypassing arp, clip and chord memory.
        Every audition note is released by its note-off, by auditionAllOff(), or at the latest after 2.5 seconds, so nothing can hang. */
    void auditionNote (int note, bool on, int velocity = 100) { auditionPush ({ note, velocity, on }); }
    void auditionAllOff() { auditionPush ({ -1, 0, false }); }

    // ---- knob right-click: Lock Parameter (keeps its value when a preset / AI sound is loaded) and MIDI Learn (CC -> parameter)
    bool isLocked (const juce::String& id) const { const juce::ScopedLock sl (lockCs); return lockedIds.contains (id); }
    void setLocked (const juce::String& id, bool on)
    {
        const juce::ScopedLock sl (lockCs);
        if (on) lockedIds.addIfNotAlreadyThere (id); else lockedIds.removeString (id);
    }
    void startMidiLearn (const juce::String& id) { learnTarget.store (apvts.getParameter (id)); }
    void cancelMidiLearn() { learnTarget.store (nullptr); }
    bool isLearning (const juce::String& id) const { auto* p = learnTarget.load(); return p != nullptr && p == apvts.getParameter (id); }
    int midiCcOf (const juce::String& id) const
    {
        auto* p = apvts.getParameter (id);
        for (int c = 0; c < 128; ++c) if (p != nullptr && ccMap[(size_t) c].load() == p) return c;
        return -1;
    }
    void clearMidiMap (const juce::String& id)
    {
        auto* p = apvts.getParameter (id);
        for (auto& m : ccMap) if (m.load() == p) m.store (nullptr);
    }
    std::function<void (int dest)> onShowInMatrix;                    // set by the editor: switch to the OTHER page and highlight the routing of a destination
    void syncShapesFromState();
    void requestPanic() { panicRequested.store (true); }
    std::atomic<float> peakL { 0.0f }, peakR { 0.0f };               // output meter
    std::atomic<juce::uint64> heldLo { 0 }, heldHi { 0 };            // notes currently sent to the engine (keyboard display)
    std::atomic<float> uiVelocity { 0.8f };                          // velocity used by the on-screen keyboard

    // on-screen keyboard / wheels feed MIDI through the collector (thread safe)
    juce::MidiKeyboardState keyboardState;
    juce::MidiMessageCollector collector;
    void sendMidi (const juce::MidiMessage& m)
    {
        auto msg = m;
        msg.setTimeStamp (juce::Time::getMillisecondCounterHiRes() * 0.001);
        collector.addMessageToQueue (msg);
    }
    std::atomic<int> lastNote { 60 };      // for the KEY / VEL display
    std::atomic<float> lastVelocity { 0.0f };

private:
    nusynth::SharedData shared;
    nusynth::OscSourceSlot oscSlots[nusynth::kNumOsc];
    nusynth::OscSourceManager oscSrc { apvts, oscSlots };
    juce::CriticalSection lockCs;
    juce::StringArray lockedIds;
    std::vector<std::pair<juce::String, float>> lockedSnapshot;
    std::atomic<juce::RangedAudioParameter*> learnTarget { nullptr };
    std::array<std::atomic<juce::RangedAudioParameter*>, 128> ccMap {};
    nusynth::ClipManager clips { apvts };
    nusynth::ArpSteps arpSteps;
    nusynth::ChordMemory chord;
    nusynth::ArpChordSync arpChordSync { apvts, arpSteps, chord };
    struct AuditionEvt { int note = 0, vel = 100; bool on = false; };
    std::array<AuditionEvt, 256> auditionRing {};
    std::atomic<int> audHead { 0 }, audTail { 0 };
    std::array<int, 128> auditionLeft {};                      // samples until an audition note is released by force
    void auditionPush (const AuditionEvt& e)
    {
        const int h = audHead.load (std::memory_order_relaxed), n = (h + 1) % (int) auditionRing.size();
        if (n == audTail.load (std::memory_order_acquire)) return;
        auditionRing[(size_t) h] = e;
        audHead.store (n, std::memory_order_release);
    }
    std::array<bool, 128> clipPassed {};                       // notes that were passed straight through while recording (their note-off must be passed too)
    juce::MidiBuffer chordOut;
    nusynth::ClipPlayer clipPlayer;
    std::vector<nusynth::MidiEv> clipOut;
    std::vector<nusynth::KeyEv> clipKeys;
    bool clipWasActive = false, clipRestart = false, recWas = false;
    int clipHeldCount = 0, lastPreview = -1;
    double recBeat = 0.0;
    std::map<int, std::pair<double, int>> recOpen;       // pitch -> (start beat, velocity)
    void processClip (const juce::MidiBuffer& in, juce::MidiBuffer& out, int numSamples, double bpm);
    void captureLocked();
    void restoreLocked();
    nusynth::NoiseSample noiseSample;
    nusynth::UserContent userContent { noiseSample };
    nusynth::MicroTuning tuning;
    nusynth::Engine engine;
    nusynth::Arpeggiator arp;
    nusynth::FxChain fx;
    juce::MidiBuffer arpOut;
    std::atomic<float>* masterGainDb = nullptr;
    std::atomic<bool> panicRequested { false };
    std::array<int, 128> noteMap {};
    juce::MidiBuffer shifted;
    nusynth::PresetManager presets;
    nusynth::UndoHistory undo;
    nusynth::PromptBridge promptBridge;   // declared last -> destroyed first

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (NuSynthAudioProcessor)
};
