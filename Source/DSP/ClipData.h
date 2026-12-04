#pragma once
// Clips of the clip editor / clip player (plain C++, no JUCE): 12 clips, each a loop of notes in beats.
#include <algorithm>
#include <cmath>
#include <cstdlib>
#include <memory>
#include <sstream>
#include <string>
#include <vector>

namespace nusynth
{
inline constexpr int kNumClips = 12;

struct ClipNote { float start = 0.0f, len = 0.25f; int pitch = 60, vel = 100; };

struct Clip
{
    float length = 4.0f;                       // beats (4 = one bar of 4/4)
    std::vector<ClipNote> notes;
};

struct ClipSet
{
    Clip clips[kNumClips];

    /** One clip as text ("len:s,l,p,v;s,l,p,v") - used by the clip presets. */
    static std::string clipToString (const Clip& c)
    {
        std::ostringstream o;
        o << c.length << ':';
        bool first = true;
        for (const auto& n : c.notes)
        {
            if (! first) o << ';';
            first = false;
            o << n.start << ',' << n.len << ',' << n.pitch << ',' << n.vel;
        }
        return o.str();
    }
    static bool clipFromString (const std::string& text, Clip& out)
    {
        ClipSet tmp;
        if (! fromString (text, tmp)) return false;
        out = tmp.clips[0];
        return true;
    }

    /** "len:s,l,p,v;s,l,p,v|len:..." one clip after the other. */
    std::string toString() const
    {
        std::ostringstream o;
        for (int c = 0; c < kNumClips; ++c)
        {
            if (c > 0) o << '|';
            o << clips[c].length << ':';
            bool first = true;
            for (const auto& n : clips[c].notes)
            {
                if (! first) o << ';';
                first = false;
                o << n.start << ',' << n.len << ',' << n.pitch << ',' << n.vel;
            }
        }
        return o.str();
    }

    static bool fromString (const std::string& s, ClipSet& out)
    {
        ClipSet r;
        std::stringstream all (s);
        std::string clipText;
        int c = 0;
        while (c < kNumClips && std::getline (all, clipText, '|'))
        {
            const auto colon = clipText.find (':');
            if (colon == std::string::npos) return false;
            r.clips[c].length = std::min (64.0f, std::max (0.25f, (float) std::atof (clipText.substr (0, colon).c_str())));
            std::stringstream notes (clipText.substr (colon + 1));
            std::string nt;
            while (std::getline (notes, nt, ';'))
            {
                if (nt.empty()) continue;
                ClipNote n;
                int pitch = 60, vel = 100;
                float st = 0.0f, ln = 0.25f;
                if (std::sscanf (nt.c_str(), "%f,%f,%d,%d", &st, &ln, &pitch, &vel) != 4) return false;
                n.start = std::max (0.0f, st); n.len = std::max (0.0625f, ln);
                n.pitch = std::min (127, std::max (0, pitch)); n.vel = std::min (127, std::max (1, vel));
                r.clips[c].notes.push_back (n);
            }
            ++c;
        }
        out = std::move (r);
        return true;
    }
};
}
