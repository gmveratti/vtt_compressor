#pragma once

#include <array>
#include <atomic>
#include <cstdint>

namespace vtt::plugin
{

/**
 * Single telemetry frame pushed from the audio thread at a fixed visual rate (~120 Hz)
 * recording peak values per interval to preserve transients.
 */
struct TelemetryFrame
{
    float inputDb       = -60.0f; // Max input peak in dBFS over the interval
    float outputDb      = -60.0f; // Max output peak in dBFS over the interval
    float detectorDb    = -60.0f; // Max detector level in dBFS over the interval
    float gainReduction = 0.0f;   // Max gain reduction in positive dB over the interval
    float inputPeakL    = -60.0f;
    float inputPeakR    = -60.0f;
    float outputPeakL   = -60.0f;
    float outputPeakR   = -60.0f;
};

/**
 * Lock-free Single-Producer Single-Consumer ring buffer for audio->UI telemetry.
 * Excess frames are silently dropped when the UI is closed or slower than the producer,
 * guaranteeing zero blocking and zero audio impact when the editor is closed.
 */
template <size_t Capacity = 2048>
class TelemetryFifo
{
    static_assert((Capacity & (Capacity - 1)) == 0, "Capacity must be a power of 2");

public:
    void reset() noexcept
    {
        writeIndex_.store(0, std::memory_order_relaxed);
        readIndex_.store(0, std::memory_order_relaxed);
    }

    bool push(const TelemetryFrame& frame) noexcept
    {
        const uint32_t w    = writeIndex_.load(std::memory_order_relaxed);
        const uint32_t r    = readIndex_.load(std::memory_order_acquire);
        const uint32_t next = (w + 1u) & kMask;
        if (next == r)
            return false; // Drop silently when full

        buffer_[w] = frame;
        writeIndex_.store(next, std::memory_order_release);
        return true;
    }

    bool pop(TelemetryFrame& outFrame) noexcept
    {
        const uint32_t r = readIndex_.load(std::memory_order_relaxed);
        const uint32_t w = writeIndex_.load(std::memory_order_acquire);
        if (r == w)
            return false;

        outFrame = buffer_[r];
        readIndex_.store((r + 1u) & kMask, std::memory_order_release);
        return true;
    }

private:
    static constexpr uint32_t kMask = static_cast<uint32_t>(Capacity - 1);
    std::array<TelemetryFrame, Capacity> buffer_{};
    std::atomic<uint32_t> writeIndex_{0};
    std::atomic<uint32_t> readIndex_{0};
};

/**
 * Latest real-time status atomics for low-latency meter / badge readout.
 */
struct LiveTelemetryState
{
    std::atomic<float> inputDbL{-60.0f};
    std::atomic<float> inputDbR{-60.0f};
    std::atomic<float> outputDbL{-60.0f};
    std::atomic<float> outputDbR{-60.0f};
    std::atomic<float> detectorDb{-60.0f};
    std::atomic<float> grDb{0.0f};
    std::atomic<bool> externalBusAvailable{false};
    std::atomic<bool> usingExternalSidechain{false};
    std::atomic<int> reportedLatencySamples{0};
};

} // namespace vtt::plugin
