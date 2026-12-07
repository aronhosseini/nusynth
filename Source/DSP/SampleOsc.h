#pragma once
// Core DSP of the sample based oscillator types (Multisample / Sample / Granular / Spectral).
// Plain C++ (no JUCE): the engine feeds it, the loader (SampleLibrary.h) builds the data.
#include <algorithm>
#include <cmath>
#include <complex>
#include <cstdint>
#include <memory>
#include <string>
#include <vector>

namespace nusynth::sosc
{
constexpr int kSpecN = 2048;          // one spectral "cycle" = 2048 points (same as the wavetables)
constexpr int kSpecLevels = 10;       // band-limited mip levels (same scheme as WavetableBank)
constexpr int kSpecFrames = 32;       // scan positions of the spectral oscillator
constexpr int kMaxGrains = 48;

inline double noteToHz (double note) { return 440.0 * std::pow (2.0, (note - 69.0) / 12.0); }

// ------------------------------------------------------------------ one sample (a "zone" of an instrument)
struct Zone
{
    std::vector<float> d[2];
    int channels = 1, length = 0;
    double sr = 44100.0;
    int root = 60;                    // MIDI note that plays the sample at its original pitch
    int lo = 0, hi = 127;             // key range of the zone (multisample)

    /** 4-point Hermite read, position in sample frames (clamped to the sample). */
    float at (int ch, double pos) const noexcept
    {
        const auto& x = d[ch < channels ? ch : channels - 1];
        const int n = length;
        if (n < 2) return n == 1 ? x[0] : 0.0f;
        if (pos <= 0.0) return x[0];
        if (pos >= (double) (n - 1)) return x[(size_t) (n - 1)];
        const int i = (int) pos;
        const float f = (float) (pos - (double) i);
        const float a = x[(size_t) std::max (0, i - 1)], b = x[(size_t) i], c = x[(size_t) (i + 1)], e = x[(size_t) std::min (n - 1, i + 2)];
        const float c1 = 0.5f * (c - a), c2 = a - 2.5f * b + 2.0f * c - 0.5f * e, c3 = 0.5f * (e - a) + 1.5f * (b - c);
        return ((c3 * f + c2) * f + c1) * f + b;
    }

    /** Linear read (grains). */
    float lin (int ch, double pos) const noexcept
    {
        const auto& x = d[ch < channels ? ch : channels - 1];
        const int n = length;
        if (n < 2) return n == 1 ? x[0] : 0.0f;
        if (pos <= 0.0) return x[0];
        if (pos >= (double) (n - 1)) return x[(size_t) (n - 1)];
        const int i = (int) pos;
        const float f = (float) (pos - (double) i);
        return x[(size_t) i] + (x[(size_t) (i + 1)] - x[(size_t) i]) * f;
    }
};

// ------------------------------------------------------------------ instrument = zones (+ the spectral table when asked for)
struct Source
{
    std::string name;
    std::vector<Zone> zones;
    int specFrames = 0;
    std::vector<float> spec;          // [level][frame][kSpecN + 1]

    const Zone* zoneFor (int note) const noexcept
    {
        if (zones.empty()) return nullptr;
        const Zone* best = nullptr;
        int bestDist = 1 << 20;
        for (const auto& z : zones)
        {
            const int dist = note < z.lo ? z.lo - note : (note > z.hi ? note - z.hi : 0);
            const int d2 = dist * 64 + std::abs (note - z.root);
            if (d2 < bestDist) { bestDist = d2; best = &z; }
        }
        return best;
    }

    const float* specFrame (int level, int frame) const noexcept
    {
        return spec.data() + (((size_t) level * (size_t) specFrames + (size_t) frame) * (size_t) (kSpecN + 1));
    }
};

// ------------------------------------------------------------------ FFT (radix 2, in place)
inline void fft (std::vector<std::complex<float>>& a, bool inverse)
{
    const size_t n = a.size();
    for (size_t i = 1, j = 0; i < n; ++i)
    {
        size_t bit = n >> 1;
        for (; j & bit; bit >>= 1) j ^= bit;
        j ^= bit;
        if (i < j) std::swap (a[i], a[j]);
    }
    for (size_t len = 2; len <= n; len <<= 1)
    {
        const double ang = 2.0 * 3.14159265358979323846 / (double) len * (inverse ? 1.0 : -1.0);
        const std::complex<float> wl ((float) std::cos (ang), (float) std::sin (ang));
        for (size_t i = 0; i < n; i += len)
        {
            std::complex<float> w (1.0f, 0.0f);
            for (size_t k = 0; k < len / 2; ++k)
            {
                const auto u = a[i + k], v = a[i + k + len / 2] * w;
                a[i + k] = u + v;
                a[i + k + len / 2] = u - v;
                w *= wl;
            }
        }
    }
}

/** Builds the spectral table of zone 0: kSpecFrames short-time spectra, each turned into a band-limited single cycle
    (harmonic k of the root note gets the magnitude of the sample at k * rootHz, phases are fixed pseudo random: smooth, pad like). */
inline void buildSpectral (Source& s)
{
    s.specFrames = 0; s.spec.clear();
    if (s.zones.empty() || s.zones[0].length < 16) return;
    const Zone& z = s.zones[0];
    const int N = kSpecN, H = N / 2;
    std::vector<float> mono ((size_t) z.length, 0.0f);
    for (int c = 0; c < z.channels; ++c)
        for (int i = 0; i < z.length; ++i) mono[(size_t) i] += z.d[c][(size_t) i] / (float) z.channels;

    const double binHz = z.sr / (double) N;
    const double fRef = noteToHz ((double) z.root);
    int kMax = (int) (((double) (H - 1) * binHz) / fRef);
    kMax = std::max (1, std::min (H - 1, kMax));

    std::vector<float> win ((size_t) N);
    for (int i = 0; i < N; ++i) win[(size_t) i] = 0.5f - 0.5f * (float) std::cos (2.0 * 3.14159265358979323846 * (double) i / (double) N);
    std::vector<float> phase ((size_t) H);
    for (int k = 0; k < H; ++k) { const double h = std::sin ((double) (k + 1) * 12.9898) * 43758.5453; phase[(size_t) k] = (float) ((h - std::floor (h)) * 2.0 * 3.14159265358979323846); }

    std::vector<std::complex<float>> buf ((size_t) N), cyc ((size_t) (kSpecFrames * H), std::complex<float> (0.0f, 0.0f));
    std::vector<float> mag ((size_t) H + 1);
    std::vector<float> td ((size_t) N);
    std::vector<float> rmsF ((size_t) kSpecFrames, 0.0f), peakF ((size_t) kSpecFrames, 0.0f);
    float maxRms = 1.0e-9f, maxPeakScaled = 0.0f;

    for (int f = 0; f < kSpecFrames; ++f)
    {
        const double centre = (double) f / (double) (kSpecFrames - 1) * (double) (z.length - 1);
        const long start = (long) std::floor (centre) - N / 2;
        for (int i = 0; i < N; ++i)
        {
            const long k = start + i;
            buf[(size_t) i] = std::complex<float> ((k >= 0 && k < z.length) ? mono[(size_t) k] * win[(size_t) i] : 0.0f, 0.0f);
        }
        fft (buf, false);
        for (int k = 0; k <= H; ++k) mag[(size_t) k] = std::abs (buf[(size_t) k]) / (float) N * 4.0f;

        // magnitude of harmonic k of the root note
        const double spacing = fRef / binHz;                                 // bins between two harmonics
        auto& c = cyc;
        for (int k = 1; k <= kMax; ++k)
        {
            const double pos = (double) k * spacing;
            float a;
            if (spacing >= 1.0)
            {
                const int b0 = std::max (1, (int) std::floor (pos - spacing * 0.5)), b1 = std::min (H, (int) std::ceil (pos + spacing * 0.5));
                a = 0.0f;
                for (int b = b0; b <= b1; ++b) a = std::max (a, mag[(size_t) b]);
            }
            else
            {
                const int b = std::min (H - 1, (int) pos);
                const float fr = (float) (pos - (double) b);
                a = mag[(size_t) b] + (mag[(size_t) b + 1] - mag[(size_t) b]) * fr;
            }
            c[(size_t) (f * H + k)] = std::polar (a, phase[(size_t) k]);
        }
        // time domain (all harmonics) -> level of this frame
        std::fill (buf.begin(), buf.end(), std::complex<float> (0.0f, 0.0f));
        for (int k = 1; k <= kMax; ++k) { buf[(size_t) k] = c[(size_t) (f * H + k)]; buf[(size_t) (N - k)] = std::conj (buf[(size_t) k]); }
        fft (buf, true);
        double sq = 0.0; float pk = 0.0f;
        for (int i = 0; i < N; ++i) { const float v = buf[(size_t) i].real() / (float) N; sq += (double) v * v; pk = std::max (pk, std::abs (v)); }
        rmsF[(size_t) f] = (float) std::sqrt (sq / N);
        peakF[(size_t) f] = pk;
        maxRms = std::max (maxRms, rmsF[(size_t) f]);
    }
    // one scale for all frames: the loudness changes of the sample stay audible while scanning
    float scale = 0.35f / maxRms;
    for (int f = 0; f < kSpecFrames; ++f) maxPeakScaled = std::max (maxPeakScaled, peakF[(size_t) f] * scale);
    if (maxPeakScaled > 1.2f) scale *= 1.2f / maxPeakScaled;

    s.specFrames = kSpecFrames;
    s.spec.assign ((size_t) kSpecLevels * (size_t) kSpecFrames * (size_t) (N + 1), 0.0f);
    for (int f = 0; f < kSpecFrames; ++f)
        for (int L = 0; L < kSpecLevels; ++L)
        {
            const int maxH = (L == 0) ? (H - 1) : (H >> L);
            std::fill (buf.begin(), buf.end(), std::complex<float> (0.0f, 0.0f));
            for (int k = 1; k <= std::min (maxH, kMax); ++k)
            {
                float g = 1.0f;
                const float edge = 0.85f * (float) maxH;
                if ((float) k > edge) g = 0.5f * (1.0f + std::cos (3.14159265f * ((float) k - edge) / ((float) maxH - edge + 1.0f)));
                const std::complex<float> v = cyc[(size_t) (f * H + k)] * (g * scale);
                buf[(size_t) k] = v;
                buf[(size_t) (N - k)] = std::conj (v);
            }
            fft (buf, true);
            float* dst = s.spec.data() + (((size_t) L * (size_t) kSpecFrames + (size_t) f) * (size_t) (N + 1));
            for (int i = 0; i < N; ++i) dst[i] = buf[(size_t) i].real() / (float) N;
            dst[N] = dst[0];
        }
}

// ------------------------------------------------------------------ granular
struct Grain
{
    bool on = false;
    double pos = 0.0;
    float step = 1.0f, age = 0.0f, inv = 0.0f, gL = 0.0f, gR = 0.0f, dir = 1.0f;
};

struct GranularState
{
    Grain g[kMaxGrains];
    double timer = 1.0, head = 0.0;
    float hdir = 1.0f;
    bool init = false;
    void reset() { *this = GranularState(); }
};

struct GranularParams
{
    float dens = 20.0f;          // grains per second
    float lenSec = 0.1f;
    float offset = 0.0f;         // -1..1 (x 25 % of the sample)
    float dir = 1.0f;            // 1 = forward, -1 = reverse, 0 = half / half
    float pitchSt = 0.0f;
    float r1 = 0.0f, r2 = 0.0f, r3 = 0.0f;   // random: position, direction, pitch
    float detuneCents = 0.0f;    // unison: random detune of every grain (max cents)
    float spread = 0.5f;         // stereo spread of the grains
    int nUni = 1;
    double scan = 0.0;           // 0..1
    double ratio = 1.0;          // zone frames per host sample for the played note (sample rate and note pitch included)
    double hostSr = 44100.0;
    int loopMode = 0;            // 0 one-shot (the read head moves on), 1 loop, 2 ping-pong, 3 hold (the read head stays at SCAN)
    float ls = 0.0f, le = 1.0f;  // loop region 0..1
};

/** One sample of a granular oscillator. `rnd()` returns 0..1. Returns false when nothing can sound any more (one-shot ended and no grain left). */
template <class Rng>
inline bool granularTick (GranularState& st, const Zone& z, const GranularParams& p, Rng&& rnd, float& outL, float& outR)
{
    outL = outR = 0.0f;
    if (z.length < 2) return false;
    const double len = (double) (z.length - 1);
    if (! st.init) { st.init = true; st.head = p.scan * len; st.hdir = 1.0f; st.timer = 1.0; }

    // ---- read head
    bool ended = false;
    const double lsP = (double) std::min (p.ls, p.le) * len, lePos = (double) std::max (p.ls, p.le) * len;
    if (p.loopMode == 3) st.head = p.scan * len;
    else
    {
        st.head += (double) st.hdir * (z.sr / p.hostSr);
        if (p.loopMode == 0) { if (st.head >= len) { st.head = len; ended = true; } }
        else if (p.loopMode == 1) { if (st.head >= lePos && lePos > lsP) st.head = lsP + std::fmod (st.head - lsP, lePos - lsP); }
        else { if (st.head >= lePos) { st.head = lePos; st.hdir = -1.0f; } else if (st.head <= lsP) { st.head = lsP; st.hdir = 1.0f; } }
    }

    // ---- spawn
    const float density = p.dens * (1.0f + 0.35f * (float) (p.nUni - 1));
    st.timer += (double) density / p.hostSr;
    while (st.timer >= 1.0)
    {
        st.timer -= 1.0;
        if (ended && p.loopMode == 0) break;
        Grain* slot = nullptr;
        float oldest = -1.0f;
        for (auto& g : st.g)
        {
            if (! g.on) { slot = &g; break; }
            if (g.age > oldest) { oldest = g.age; slot = &g; }
        }
        if (slot == nullptr) break;
        double frac = (st.head / len) + (double) p.offset * 0.25 + (double) (rnd() * 2.0f - 1.0f) * (double) p.r1 * 0.5;
        frac = std::min (1.0, std::max (0.0, frac));
        float pRev = (1.0f - p.dir) * 0.5f;
        pRev = pRev * (1.0f - p.r2) + p.r2 * rnd();
        const float dir = rnd() < pRev ? -1.0f : 1.0f;
        const float cents = (p.nUni > 1 ? (rnd() * 2.0f - 1.0f) * p.detuneCents : 0.0f) + (rnd() * 2.0f - 1.0f) * p.r3 * 1200.0f;
        const float step = (float) (p.ratio * std::pow (2.0, (double) (p.pitchSt * 100.0f + cents) / 1200.0));
        const float lenSmp = std::max (16.0f, p.lenSec * (float) p.hostSr);
        const float panP = (rnd() * 2.0f - 1.0f) * p.spread;
        const float ang = (panP + 1.0f) * 0.78539816f;
        slot->on = true;
        slot->age = 0.0f;
        slot->inv = 1.0f / lenSmp;
        slot->step = std::max (0.01f, step);
        slot->dir = dir;
        slot->pos = frac * len;
        if (dir < 0.0f) slot->pos = std::min (len, slot->pos + (double) lenSmp * (double) slot->step);
        slot->gL = std::cos (ang) * 1.41421356f;
        slot->gR = std::sin (ang) * 1.41421356f;
    }

    // ---- sum the grains
    const float overlap = std::max (1.0f, density * p.lenSec);
    const float gain = 1.0f / std::sqrt (overlap);
    bool any = false;
    for (auto& g : st.g)
    {
        if (! g.on) continue;
        const float w = 0.5f - 0.5f * std::cos (6.28318531f * g.age);
        const float sl = z.lin (0, g.pos), sr = z.channels > 1 ? z.lin (1, g.pos) : sl;
        outL += sl * w * g.gL;
        outR += sr * w * g.gR;
        g.pos += (double) g.dir * (double) g.step;
        g.age += g.inv;
        if (g.age >= 1.0f || g.pos < 0.0 || g.pos > len) g.on = false; else any = true;
    }
    outL *= gain; outR *= gain;
    return any || ! ended;
}

// ------------------------------------------------------------------ sample playback with loop (cross fade at the loop end)
/** Reads one sample of the zone and moves `pos` / `dir`. loopMode: 0 one-shot, 1 loop, 2 ping-pong. ls / le in 0..1, fade 0..1 (loop cross-fade). Returns false once a one-shot ended. */
inline bool samplePlay (const Zone& z, double& pos, float& dir, double step, int loopMode, float ls, float le, float fade, float& l, float& r)
{
    const double len = (double) std::max (1, z.length - 1);
    const double lsP = (double) std::min (ls, le) * len;
    double lePos = (double) std::max (ls, le) * len;
    if (lePos - lsP < 64.0) lePos = std::min (len, lsP + 64.0);
    if (pos < 0.0) pos = 0.0;

    if (loopMode == 0)                                                       // ONE-SHOT: plays the START .. END region once (END fades out)
    {
        if (pos >= lePos) { l = r = 0.0f; return false; }
        l = z.at (0, pos); r = z.channels > 1 ? z.at (1, pos) : l;
        const double xfEnd = fade <= 0.0f ? 0.0 : std::min ((lePos - lsP) * 0.5, std::max (16.0, (lePos - lsP) * 0.5 * (double) fade));
        if (xfEnd > 0.0 && pos > lePos - xfEnd) { const float g = (float) ((lePos - pos) / xfEnd); l *= g; r *= g; }
        pos += step;
        return true;
    }
    const double span = lePos - lsP;
    if (loopMode == 1)
    {
        // fade = 0 .. 1: length of the loop cross-fade (end of the loop fades into its start) as a part of HALF the loop
        const double xf = fade <= 0.0f ? 0.0 : std::min (span * 0.5, std::max (16.0, span * 0.5 * (double) fade));
        l = z.at (0, pos); r = z.channels > 1 ? z.at (1, pos) : l;
        if (xf > 0.0 && pos > lePos - xf && pos >= lsP)
        {
            const float t = (float) ((pos - (lePos - xf)) / xf);
            const double q = pos - span;
            const float a = std::cos (t * 1.57079633f), b = std::sin (t * 1.57079633f);
            const float l2 = z.at (0, q), r2 = z.channels > 1 ? z.at (1, q) : l2;
            l = l * a + l2 * b; r = r * a + r2 * b;
        }
        pos += step;
        if (pos >= lePos) pos -= span;
        return true;
    }
    // ping-pong
    l = z.at (0, pos); r = z.channels > 1 ? z.at (1, pos) : l;
    pos += step * (double) dir;
    if (pos >= lePos) { pos = lePos - (pos - lePos); dir = -1.0f; }
    else if (pos <= lsP && dir < 0.0f) { pos = lsP + (lsP - pos); dir = 1.0f; }
    if (pos < 0.0) pos = 0.0;
    return true;
}
}
