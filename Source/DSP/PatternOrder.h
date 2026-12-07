#pragma once
#include <algorithm>
#include <vector>

namespace nusynth
{
/** Pattern order of the arpeggiator (and of the transpose pattern): which of `n` notes comes at step `k`.
    Indices 0..16 are the original patterns (old presets keep working), 17.. were appended. */
class PatternOrder
{
public:
    /** Steps after which the pattern starts again. */
    static int cycleLength (int pat, int n)
    {
        n = std::max (1, n);
        switch (pat)
        {
            case 2: case 3:   return std::max (1, 2 * n - 2);
            case 18: case 19: return 2 * n;
            case 20: case 21: return std::max (1, (int) thumbPinky (pat, n).size());
            case 22:          return 2 * n;
            default:          return n;
        }
    }

    /** `rnd` returns a random unsigned number. */
    template <class Rng>
    int index (int pat, int k, int n, Rng&& rnd)
    {
        n = std::max (1, n);
        int idx = 0;
        const int period = std::max (1, 2 * n - 2);
        switch (pat)
        {
            case 1:  idx = n - 1 - (k % n); break;                                                                       // down
            case 2:  { const int q = k % period; idx = q < n ? q : period - q; break; }                                  // up/down
            case 3:  { const int q = k % period; idx = n - 1 - (q < n ? q : period - q); break; }                        // down/up
            case 4:  idx = (int) (rnd() % (unsigned) n); break;                                                          // random
            case 7:  { const int j = k % n; idx = (j % 2 == 0) ? j / 2 : n - 1 - j / 2; break; }                         // converge
            case 8:  { const int j = k % n; const int c = n / 2; const int off = (j + 1) / 2; idx = c + ((j % 2) ? off : -off); break; }   // diverge
            case 9:  { const int j = k % (2 * std::max (1, n - 1)); idx = (j % 2 == 1 || n == 1) ? n - 1 : (j / 2) % std::max (1, n - 1); break; }          // pinky up
            case 10: { const int j = k % (2 * std::max (1, n - 1)); idx = (j % 2 == 1 || n == 1) ? 0 : 1 + (j / 2) % std::max (1, n - 1); break; }        // thumb up
            case 11: idx = (k / 2) % n; break;                                                                           // double up
            case 12: idx = n - 1 - ((k / 2) % n); break;                                                                 // double down
            case 13: idx = (k / 2 + (k % 2) * 2) % n; break;                                                             // zigzag
            case 14: { const int stepDir = (int) (rnd() % 3u) - 1; walk = std::min (n - 1, std::max (0, walk + stepDir)); idx = walk; break; }   // random walk
            case 15: idx = k % n; break;                                                                                 // octave jump (handled by the caller)
            case 16: idx = (k + k / n) % n; break;                                                                       // cascade
            case 18: { const int q = k % (2 * n); idx = q < n ? q : 2 * n - 1 - q; break; }                              // up+down (end notes twice)
            case 19: { const int q = k % (2 * n); idx = q < n ? n - 1 - q : q - n; break; }                              // down+up
            case 20: case 21: { const auto s = thumbPinky (pat, n); idx = s[(size_t) (k % (int) s.size())]; break; }     // thumb up/down, pinky up/down
            case 22:                                                                                                     // converge + diverge
            {
                const int q = k % (2 * n);
                const int j = q < n ? q : 2 * n - 1 - q;
                idx = (j % 2 == 0) ? j / 2 : n - 1 - j / 2;
                break;
            }
            case 23: { int r = (int) (rnd() % (unsigned) n); if (n > 1 && r == last) r = (r + 1 + (int) (rnd() % (unsigned) (n - 1))) % n; idx = r; break; }   // random, no duplicate
            case 24: { const int d = (int) (rnd() % 5u) - 2; walk = std::min (n - 1, std::max (0, last + d)); idx = walk; break; }                           // random drift
            case 25:                                                                                                     // random once: one shuffle, repeated
            {
                if ((int) perm.size() != n) { perm.resize ((size_t) n); for (int i = 0; i < n; ++i) perm[(size_t) i] = i; for (int i = n - 1; i > 0; --i) std::swap (perm[(size_t) i], perm[(size_t) (rnd() % (unsigned) (i + 1))]); }
                idx = perm[(size_t) (k % n)];
                break;
            }
            default: idx = k % n; break;                                                                                 // up, pattern, as played, chord
        }
        idx = std::min (n - 1, std::max (0, idx));
        last = idx;
        return idx;
    }

    void reset() { walk = 0; last = 0; perm.clear(); }

private:
    static std::vector<int> thumbPinky (int pat, int n)
    {
        std::vector<int> s;
        if (n <= 1) { s.push_back (0); return s; }
        if (pat == 20)      // thumb: lowest note between the others, up then down
        {
            for (int i = 1; i < n; ++i) { s.push_back (0); s.push_back (i); }
            for (int i = n - 2; i >= 1; --i) { s.push_back (0); s.push_back (i); }
        }
        else                // pinky: highest note between the others
        {
            for (int i = 0; i < n - 1; ++i) { s.push_back (i); s.push_back (n - 1); }
            for (int i = n - 3; i >= 0; --i) { s.push_back (i); s.push_back (n - 1); }
        }
        return s;
    }

    int walk = 0, last = 0;
    std::vector<int> perm;
};

}
