#pragma once
#include <array>
#include <atomic>
#include <memory>
#include <mutex>
#include "SampleOsc.h"

namespace nusynth
{
/** Publishes the sample data of one oscillator to the audio thread without locks: the audio thread only reads an atomic pointer,
    the loader thread keeps the last few versions alive so a block that is still rendering with an older one never sees freed memory. */
class OscSourceSlot
{
public:
    void publish (std::unique_ptr<sosc::Source> s)
    {
        std::lock_guard<std::mutex> lock (m);
        const sosc::Source* raw = s.get();
        ring[(size_t) next] = std::move (s);                 // (destroys the version published 4 publishes ago)
        next = (next + 1) % (int) ring.size();
        cur.store (raw, std::memory_order_release);
        ++version;
    }
    const sosc::Source* get() const noexcept { return cur.load (std::memory_order_acquire); }
    int versionNow() const noexcept { return version.load(); }

private:
    std::atomic<const sosc::Source*> cur { nullptr };
    std::atomic<int> version { 0 };
    std::array<std::unique_ptr<sosc::Source>, 4> ring;
    int next = 0;
    std::mutex m;
};
}
