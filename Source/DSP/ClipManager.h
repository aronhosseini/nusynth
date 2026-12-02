#pragma once
#include <juce_audio_processors/juce_audio_processors.h>
#include <array>
#include <atomic>
#include <memory>
#include <mutex>
#include "ClipData.h"

namespace nusynth
{
/** The 12 clips of the clip player. The editable copy lives on the message thread (the piano roll edits it), a snapshot is published to the audio
    thread, and the text form is kept in the plug-in state (property "clipData") so presets / the host / undo carry the clips. */
class ClipManager : private juce::Timer
{
public:
    explicit ClipManager (juce::AudioProcessorValueTreeState& a) : apvts (a) { published.store (nullptr); }
    ~ClipManager() override { stopTimer(); }

    void start() { check(); startTimerHz (10); }

    ClipSet& working() { return work; }
    const ClipSet* current() const noexcept { return published.load (std::memory_order_acquire); }

    /** Call after the editor changed the working copy. */
    void commit()
    {
        const auto text = work.toString();
        lastText = text;
        apvts.state.setProperty ("clipData", juce::String (text), nullptr);
        publish();
    }

    // ---- recording (the audio thread pushes finished notes, the timer moves them into the working copy)
    struct RecNote { int clip = 0; ClipNote note; };
    bool pushRecorded (const RecNote& r) noexcept
    {
        const int h = head.load (std::memory_order_relaxed), n = (h + 1) % (int) ring.size();
        if (n == tail.load (std::memory_order_acquire)) return false;
        ring[(size_t) h] = r;
        head.store (n, std::memory_order_release);
        return true;
    }
    void setRecording (bool on, int clip) { recClip.store (clip); recording.store (on); if (on) recStartRequest.store (true); }
    bool isRecording() const noexcept { return recording.load(); }
    int recordingClip() const noexcept { return recClip.load(); }
    bool takeRecordStart() noexcept { return recStartRequest.exchange (false); }

    /** Preview button of a clip slot: -1 = off. */
    void setPreview (int slot) { previewSlot.store (slot); }
    int preview() const noexcept { return previewSlot.load(); }

    std::atomic<float> playhead { -1.0f };            // written by the audio thread (beats inside the clip, -1 = idle)

    void check()
    {
        const auto text = apvts.state.getProperty ("clipData").toString().toStdString();
        if (text == lastText) return;
        lastText = text;
        ClipSet parsed;
        if (text.empty()) parsed = ClipSet();
        else if (! ClipSet::fromString (text, parsed)) return;
        work = std::move (parsed);
        publish();
        ++revision;
    }
    int revisionNow() const noexcept { return revision.load(); }

private:
    void timerCallback() override
    {
        check();
        bool changed = false;
        while (tail.load (std::memory_order_relaxed) != head.load (std::memory_order_acquire))
        {
            const int t = tail.load (std::memory_order_relaxed);
            const auto r = ring[(size_t) t];
            tail.store ((t + 1) % (int) ring.size(), std::memory_order_release);
            auto& notes = work.clips[std::min (kNumClips - 1, std::max (0, r.clip))].notes;
            notes.push_back (r.note);
            changed = true;
        }
        if (changed) { commit(); ++revision; }
    }

    void publish()
    {
        auto copy = std::make_unique<ClipSet> (work);
        const ClipSet* raw = copy.get();
        const std::lock_guard<std::mutex> lock (m);
        keep[(size_t) next] = std::move (copy);
        next = (next + 1) % (int) keep.size();
        published.store (raw, std::memory_order_release);
    }

    juce::AudioProcessorValueTreeState& apvts;
    ClipSet work;
    std::string lastText;
    std::atomic<const ClipSet*> published { nullptr };
    std::array<std::unique_ptr<ClipSet>, 4> keep;
    int next = 0;
    std::mutex m;
    std::array<RecNote, 512> ring {};
    std::atomic<int> head { 0 }, tail { 0 }, recClip { 0 }, previewSlot { -1 }, revision { 0 };
    std::atomic<bool> recording { false }, recStartRequest { false };
};
}
