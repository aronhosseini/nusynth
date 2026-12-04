#pragma once
// Chord bank of the chord memory: name + semitone offsets from the root (the key you press). Plain C++.
#include <cstdint>
#include <string>
#include <vector>

namespace nusynth
{
struct ChordType { const char* group; const char* name; std::vector<int> iv; };

inline const std::vector<ChordType>& chordBank()
{
    static const std::vector<ChordType> bank = {
        // ---- triads
        { "Triads", "Major", { 0, 4, 7 } }, { "Triads", "Minor", { 0, 3, 7 } }, { "Triads", "Diminished", { 0, 3, 6 } }, { "Triads", "Augmented", { 0, 4, 8 } },
        { "Triads", "Sus2", { 0, 2, 7 } }, { "Triads", "Sus4", { 0, 5, 7 } }, { "Triads", "Power (5)", { 0, 7 } }, { "Triads", "Power (5) + Octave", { 0, 7, 12 } },
        { "Triads", "Octave", { 0, 12 } }, { "Triads", "Major b5", { 0, 4, 6 } }, { "Triads", "Lydian triad", { 0, 4, 6 } },
        // ---- sixths
        { "6", "6", { 0, 4, 7, 9 } }, { "6", "m6", { 0, 3, 7, 9 } }, { "6", "6/9", { 0, 4, 7, 9, 14 } }, { "6", "m6/9", { 0, 3, 7, 9, 14 } },
        // ---- sevenths
        { "7", "7", { 0, 4, 7, 10 } }, { "7", "maj7", { 0, 4, 7, 11 } }, { "7", "m7", { 0, 3, 7, 10 } }, { "7", "mMaj7", { 0, 3, 7, 11 } },
        { "7", "m7b5 (half dim)", { 0, 3, 6, 10 } }, { "7", "dim7", { 0, 3, 6, 9 } }, { "7", "7sus4", { 0, 5, 7, 10 } }, { "7", "7sus2", { 0, 2, 7, 10 } },
        { "7", "7b5", { 0, 4, 6, 10 } }, { "7", "7#5 (aug7)", { 0, 4, 8, 10 } }, { "7", "maj7#5", { 0, 4, 8, 11 } }, { "7", "maj7b5", { 0, 4, 6, 11 } },
        { "7", "maj7#11", { 0, 4, 7, 11, 18 } },
        // ---- ninths
        { "9", "9", { 0, 4, 7, 10, 14 } }, { "9", "maj9", { 0, 4, 7, 11, 14 } }, { "9", "m9", { 0, 3, 7, 10, 14 } }, { "9", "mMaj9", { 0, 3, 7, 11, 14 } },
        { "9", "9sus4", { 0, 5, 7, 10, 14 } }, { "9", "add9", { 0, 4, 7, 14 } }, { "9", "madd9", { 0, 3, 7, 14 } }, { "9", "9b5", { 0, 4, 6, 10, 14 } },
        { "9", "9#5", { 0, 4, 8, 10, 14 } }, { "9", "m9b5", { 0, 3, 6, 10, 14 } }, { "9", "maj9#11", { 0, 4, 7, 11, 14, 18 } },
        // ---- elevenths
        { "11", "11", { 0, 4, 7, 10, 14, 17 } }, { "11", "maj11", { 0, 4, 7, 11, 14, 17 } }, { "11", "m11", { 0, 3, 7, 10, 14, 17 } }, { "11", "7#11", { 0, 4, 7, 10, 18 } },
        { "11", "9#11", { 0, 4, 7, 10, 14, 18 } }, { "11", "m11b5", { 0, 3, 6, 10, 14, 17 } }, { "11", "add11", { 0, 4, 7, 17 } }, { "11", "madd11", { 0, 3, 7, 17 } },
        // ---- thirteenths
        { "13", "13", { 0, 4, 7, 10, 14, 21 } }, { "13", "maj13", { 0, 4, 7, 11, 14, 21 } }, { "13", "m13", { 0, 3, 7, 10, 14, 21 } }, { "13", "13sus4", { 0, 5, 7, 10, 14, 21 } },
        { "13", "13b9", { 0, 4, 7, 10, 13, 21 } }, { "13", "13#11", { 0, 4, 7, 10, 14, 18, 21 } }, { "13", "maj13#11", { 0, 4, 7, 11, 14, 18, 21 } }, { "13", "7b13", { 0, 4, 7, 10, 20 } },
        // ---- altered / jazz
        { "Jazz", "7b9", { 0, 4, 7, 10, 13 } }, { "Jazz", "7#9 (Hendrix)", { 0, 4, 7, 10, 15 } }, { "Jazz", "7b9b13", { 0, 4, 7, 10, 13, 20 } }, { "Jazz", "7#9#5", { 0, 4, 8, 10, 15 } },
        { "Jazz", "7alt (b9 #5)", { 0, 4, 8, 10, 13 } }, { "Jazz", "7b9#11", { 0, 4, 7, 10, 13, 18 } }, { "Jazz", "7#9b13", { 0, 4, 7, 10, 15, 20 } },
        { "Jazz", "Maj7 shell (R 3 7)", { 0, 4, 11 } }, { "Jazz", "Min7 shell (R b3 b7)", { 0, 3, 10 } }, { "Jazz", "Dom7 shell (R 3 b7)", { 0, 4, 10 } },
        { "Jazz", "Rootless A (3 5 7 9)", { 4, 7, 11, 14 } }, { "Jazz", "Rootless B (7 9 3 5)", { -1, 2, 4, 7 } }, { "Jazz", "Rootless m7 (b3 5 b7 9)", { 3, 7, 10, 14 } },
        { "Jazz", "Maj9 shell (3 7 9)", { 4, 11, 14 } }, { "Jazz", "So What (quartal m11)", { 0, 5, 10, 15, 19 } }, { "Jazz", "Kenny Barron (Maj7 9)", { 0, 7, 11, 14, 16 } },
        { "Jazz", "Mu major (add9)", { 0, 2, 4, 7 } }, { "Jazz", "Tristan (m7b5 add)", { 0, 3, 6, 10, 15 } }, { "Jazz", "Lydian dominant (7#11 13)", { 0, 4, 7, 10, 18, 21 } },
        { "Jazz", "Min6/9 voicing", { 0, 3, 9, 14, 19 } }, { "Jazz", "Maj7 spread (R 5 7 3)", { 0, 7, 11, 16 } }, { "Jazz", "Dim maj7", { 0, 3, 6, 11 } }, { "Jazz", "Dom9 spread (R 7 3 5 9)", { 0, 10, 16, 19, 26 } },
        // ---- open / modern
        { "Open", "Quartal (stacked 4ths)", { 0, 5, 10 } }, { "Open", "Quartal x4", { 0, 5, 10, 15 } }, { "Open", "Quintal (stacked 5ths)", { 0, 7, 14 } }, { "Open", "Quintal x4", { 0, 7, 14, 21 } },
        { "Open", "Cluster (R 2 3)", { 0, 2, 4 } }, { "Open", "Add2 (cluster)", { 0, 2, 4, 7 } }, { "Open", "Major spread", { 0, 7, 16 } }, { "Open", "Minor spread", { 0, 7, 15 } },
        { "Open", "Maj add9 wide", { 0, 7, 14, 16 } }, { "Open", "Min add9 wide", { 0, 7, 14, 15 } }, { "Open", "Octaves x3", { 0, 12, 24 } }, { "Open", "Fifths + octaves", { 0, 7, 12, 19, 24 } },
        { "Open", "Whole tone", { 0, 2, 4, 6, 8 } }, { "Open", "Diminished stack", { 0, 3, 6, 9, 12 } }, { "Open", "Pentatonic (1 2 3 5 6)", { 0, 2, 4, 7, 9 } }, { "Open", "Minor pentatonic", { 0, 3, 5, 7, 10 } },
    };
    return bank;
}

inline std::uint64_t chordMask (const std::vector<int>& iv)
{
    std::uint64_t m = 0;
    for (int i : iv) if (i >= 0 && i < 36) m |= (std::uint64_t) 1 << i;
    return m;
}
}
