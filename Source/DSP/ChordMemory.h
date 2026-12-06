#pragma once
// Chord memory: with it ON every key you press plays the chord of the selected slot (built on that key).
#include <juce_audio_processors/juce_audio_processors.h>
#include <algorithm>
#include <array>
#include <atomic>
#include <cstdio>
#include <string>
#include <sstream>
#include "ChordBank.h"

namespace nusynth
{
class ChordMemory
{
public:
    static constexpr int kSlots = 16;

    ChordMemory() { setDefaults(); }

    void setDefaults()
    {
        // default slots: the most useful chords
        static const char* defaults[kSlots] = { "Major", "Minor", "Sus4", "maj7", "m7", "7", "9", "m9", "maj9", "11", "13", "Diminished", "Augmented", "Sus2", "6", "m6" };
        for (int i = 0; i < kSlots; ++i)
        {
            inv[(size_t) i].store (0);
            for (const auto& c : chordBank()) if (std::string (c.name) == defaults[i]) { mask[(size_t) i].store (chordMask (c.iv)); break; }
        }
    }

    std::array<std::atomic<std::uint64_t>, kSlots> mask;
    std::array<std::atomic<int>, kSlots> inv;

    /** Notes of a slot relative to the root (sorted), inversion applied. */
    std::vector<int> notesOf (int slot) const
    {
        slot = std::min (kSlots - 1, std::max (0, slot));
        const auto m = mask[(size_t) slot].load();
        std::vector<int> n;
        for (int i = 0; i < 36; ++i) if ((m >> i) & 1u) n.push_back (i);
        if (n.empty()) n.push_back (0);
        const int k = inv[(size_t) slot].load();
        for (int j = 0; j < k && n.size() > 1; ++j) { const int low = n.front(); n.erase (n.begin()); n.push_back (low + 12); }
        return n;
    }

    std::string toString() const
    {
        std::ostringstream o;
        for (int i = 0; i < kSlots; ++i) { if (i) o << ';'; o << mask[(size_t) i].load() << ',' << inv[(size_t) i].load(); }
        return o.str();
    }
    bool fromString (const std::string& s)
    {
        if (s.empty()) return false;
        std::stringstream all (s);
        std::string part;
        int i = 0;
        while (i < kSlots && std::getline (all, part, ';'))
        {
            unsigned long long m = 0; int v = 0;
            if (std::sscanf (part.c_str(), "%llu,%d", &m, &v) != 2) return false;
            mask[(size_t) i].store ((std::uint64_t) m); inv[(size_t) i].store (std::min (6, std::max (0, v)));
            ++i;
        }
        return true;
    }

    /** Expands note events of `in` into `out` (other events are copied). */
    void process (const juce::MidiBuffer& in, juce::MidiBuffer& out, bool on, int slot)
    {
        out.clear();
        for (const auto meta : in)
        {
            const auto m = meta.getMessage();
            const int sp = meta.samplePosition;
            if (m.isNoteOn())
            {
                const int root = m.getNoteNumber();
                auto& list = active[(size_t) root];
                if (! list.empty()) for (int n : list) out.addEvent (juce::MidiMessage::noteOff (m.getChannel(), n), sp);
                list.clear();
                if (on)
                {
                    for (int iv : notesOf (slot))
                    {
                        const int n = root + iv;
                        if (n < 0 || n > 127) continue;
                        list.push_back (n);
                        out.addEvent (juce::MidiMessage::noteOn (m.getChannel(), n, m.getVelocity()), sp);
                    }
                }
                else { list.push_back (root); out.addEvent (m, sp); }
            }
            else if (m.isNoteOff())
            {
                auto& list = active[(size_t) m.getNoteNumber()];
                if (list.empty()) { out.addEvent (m, sp); continue; }
                for (int n : list) out.addEvent (juce::MidiMessage::noteOff (m.getChannel(), n, m.getVelocity()), sp);
                list.clear();
            }
            else out.addEvent (m, sp);
        }
    }
    void reset() { for (auto& l : active) l.clear(); }

private:
    std::array<std::vector<int>, 128> active;
};
}
