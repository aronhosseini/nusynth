#pragma once
// Step grid of the arp editor: every step has a velocity bar and a mute flag; the loop markers choose which steps repeat.
#include <array>
#include <atomic>
#include <cstdio>
#include <cstdlib>
#include <sstream>
#include <string>

namespace nusynth
{
struct ArpSteps
{
    static constexpr int kMax = 32;
    std::array<std::atomic<int>, kMax> vel;
    std::array<std::atomic<bool>, kMax> mute;
    std::atomic<int> loopStart { 0 }, loopEnd { 15 }, current { -1 };

    ArpSteps() { for (int i = 0; i < kMax; ++i) { vel[(size_t) i].store (127); mute[(size_t) i].store (false); } }

    void clear() { for (int i = 0; i < kMax; ++i) { vel[(size_t) i].store (127); mute[(size_t) i].store (false); } loopStart.store (0); loopEnd.store (15); }

    std::string toString() const
    {
        std::ostringstream o;
        o << loopStart.load() << ',' << loopEnd.load();
        for (int i = 0; i < kMax; ++i) o << ';' << vel[(size_t) i].load() << ':' << (mute[(size_t) i].load() ? 1 : 0);
        return o.str();
    }

    bool fromString (const std::string& s)
    {
        if (s.empty()) { clear(); return true; }
        std::stringstream all (s);
        std::string part;
        if (! std::getline (all, part, ';')) return false;
        int ls = 0, le = 15;
        if (std::sscanf (part.c_str(), "%d,%d", &ls, &le) != 2) return false;
        ls = std::min (kMax - 1, std::max (0, ls)); le = std::min (kMax - 1, std::max (ls, le));
        int i = 0;
        while (i < kMax && std::getline (all, part, ';'))
        {
            int v = 127, m = 0;
            if (std::sscanf (part.c_str(), "%d:%d", &v, &m) != 2) return false;
            vel[(size_t) i].store (std::min (127, std::max (1, v))); mute[(size_t) i].store (m != 0);
            ++i;
        }
        loopStart.store (ls); loopEnd.store (le);
        return true;
    }
};
}
