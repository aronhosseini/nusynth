#pragma once
#include <juce_audio_processors/juce_audio_processors.h>
#include "SampleLibrary.h"
#include "OscSources.h"
#include "Parameters/ParameterIDs.h"

namespace nusynth
{
/** Keeps the sample data of the three oscillators in sync with their Type / sample selection.
    The selection lives in the plug-in state (property oscA_sampleId ...), so presets, the host and the undo history carry it.
    Loading happens on a worker thread; the audio thread only sees finished data (OscSourceSlot). */
class OscSourceManager : private juce::Timer
{
public:
    OscSourceManager (juce::AudioProcessorValueTreeState& a, OscSourceSlot* s) : apvts (a), slots (s) {}
    ~OscSourceManager() override { stopTimer(); worker.reset(); }

    void start()
    {
        worker = std::make_unique<Worker>();
        worker->post ([] { SampleLibrary::seedFactory(); SampleLibrary::get().rescan(); });      // first start: factory samples -> Documents/Aron H/NuSynth/Samples
        startTimerHz (8);
    }

    static juce::String sampleProp (int o) { return ids::osc (o, "sampleId"); }

    int typeOf (int o) const { return (int) apvts.getRawParameterValue (ids::osc (o, "type"))->load(); }
    juce::String idFor (int o, int) const { return apvts.state.getProperty (sampleProp (o)).toString(); }
    void setId (int o, int, const juce::String& id) { apvts.state.setProperty (sampleProp (o), id, nullptr); check(); }

    /** Name of the selected sample / instrument (what the selector shows). */
    juce::String currentName (int o)
    {
        const int t = typeOf (o);
        if (t < 1) return {};
        auto id = idFor (o, t);
        if (id.isEmpty()) id = SampleLibrary::get().defaultSampleId();
        return SampleLibrary::displayName (id);
    }
    bool isLoading (int o) const { const juce::ScopedLock sl (cs); return pending[o].isNotEmpty(); }
    bool hasData (int o) const { return slots[o].get() != nullptr; }
    const sosc::Source* source (int o) const { return slots[o].get(); }
    int version (int o) const { return slots[o].versionNow(); }

    /** Applies the current Type / selection now (also called by the timer). */
    void check()
    {
        for (int o = 0; o < kNumOsc; ++o)
        {
            const int type = typeOf (o);
            if (type < 1 || type > 3) continue;
            auto id = idFor (o, type);
            if (id.isEmpty())
            {
                id = SampleLibrary::get().defaultSampleId();
                if (id.isNotEmpty()) apvts.state.setProperty (sampleProp (o), id, nullptr);
            }
            if (id.isEmpty()) continue;                                   // no samples installed
            const bool multi = false, spectral = type == 3;
            const juce::String key = juce::String (multi ? "M" : "S") + (spectral ? "P" : "") + "|" + id;
            {
                const juce::ScopedLock sl (cs);
                if (loaded[o] == key || pending[o] == key) continue;
                pending[o] = key;
            }
            if (worker == nullptr) continue;
            worker->post ([this, o, id, multi, spectral, key]
            {
                auto src = SampleLibrary::get().load (id, multi, spectral);
                const juce::ScopedLock sl (cs);
                if (pending[o] != key) return;                             // a newer request replaced this one
                if (src != nullptr) slots[o].publish (std::move (src));
                loaded[o] = key;                                           // (also when the file is missing: do not retry forever)
                pending[o] = {};
            });
        }
    }

private:
    void timerCallback() override { check(); }

    struct Worker : juce::Thread
    {
        Worker() : juce::Thread ("NuSynth sample loader") { startThread(); }
        ~Worker() override { signalThreadShouldExit(); wake.signal(); stopThread (8000); }
        void post (std::function<void()> f) { { const juce::ScopedLock sl (m); jobs.push_back (std::move (f)); } wake.signal(); }
        void run() override
        {
            while (! threadShouldExit())
            {
                std::function<void()> j;
                { const juce::ScopedLock sl (m); if (! jobs.empty()) { j = std::move (jobs.front()); jobs.erase (jobs.begin()); } }
                if (j) { j(); continue; }
                wake.wait (400);
            }
        }
        juce::CriticalSection m;
        std::vector<std::function<void()>> jobs;
        juce::WaitableEvent wake;
    };

    juce::AudioProcessorValueTreeState& apvts;
    OscSourceSlot* slots;
    mutable juce::CriticalSection cs;
    juce::String loaded[kNumOsc], pending[kNumOsc];
    std::unique_ptr<Worker> worker;
};
}
