#pragma once

#include <algorithm>
#include <cmath>
#include <cstdint>

namespace vtt::clean_v1
{

/**
 * Parameter contract for Clean v1 core compressor.
 * Isolated from host/UI wrappers for direct reuse in other VTT Audio products (e.g. VOX).
 * Parameter smoothing is intentionally handled by the caller/wrapper.
 */
struct Params
{
    float thresholdDb = -18.0f; // [-60, 0] dBFS
    float ratio       = 3.0f;   // [1, 20] (:1)
    float kneeDb      = 6.0f;   // [0, 24] dB
    float attackMs    = 15.0f;  // [0.1, 200] ms (strictly > 0)
    float releaseMs   = 120.0f; // [10, 2000] ms (strictly > 0)
};

inline constexpr double kMinPeakLinear = 1e-9;
inline constexpr double kMinTimeMs     = 1e-4;

/**
 * Exact static gain reduction (positive dB) for a given detector level in dBFS.
 * Shared as the single mathematical source of truth between DSP and UI transfer curve.
 */
[[nodiscard]] inline double computeStaticGainReductionDb(double inputDb,
                                                         double thresholdDb,
                                                         double ratio,
                                                         double kneeDb) noexcept
{
    const double r = std::max(1.0, ratio);
    const double s = 1.0 - (1.0 / r);
    const double k = std::max(0.0, kneeDb);
    const double x = inputDb - thresholdDb;

    if (k <= 0.0)
        return s * std::max(0.0, x);

    const double halfK = 0.5 * k;
    if (x <= -halfK)
        return 0.0;
    if (x >= halfK)
        return s * x;

    const double u = x + halfK;
    return s * (u * u) / (2.0 * k);
}

/**
 * Exact static output level in dBFS for a given input level in dBFS.
 */
[[nodiscard]] inline double computeStaticOutputDb(double inputDb,
                                                  double thresholdDb,
                                                  double ratio,
                                                  double kneeDb) noexcept
{
    return inputDb - computeStaticGainReductionDb(inputDb, thresholdDb, ratio, kneeDb);
}

/**
 * First-order exponential smoothing coefficient:
 * a = exp(-1 / (0.001 * timeMs * sampleRate))
 */
[[nodiscard]] inline double computeSmoothingCoeff(double timeMs, double sampleRate) noexcept
{
    const double safeTimeMs = std::max(kMinTimeMs, timeMs);
    const double safeSr     = std::max(1.0, sampleRate);
    return std::exp(-1.0 / (0.001 * safeTimeMs * safeSr));
}

/**
 * Convert linear peak amplitude to dBFS with floor at 1e-9 (-180 dBFS).
 */
[[nodiscard]] inline double linearPeakToDb(double peakLinear) noexcept
{
    return 20.0 * std::log10(std::max(peakLinear, kMinPeakLinear));
}

/**
 * Convert positive gain reduction in dB to linear gain multiplier 10^(-grDb/20).
 */
[[nodiscard]] inline double gainReductionDbToLinear(double grDb) noexcept
{
    return std::pow(10.0, -std::max(0.0, grDb) / 20.0);
}

/**
 * Clean v1 core compressor.
 * - Uses internal signal only (no makeup, mix, or lookahead).
 * - Preserves stereo image by applying identical gain across all channels.
 * - Allocation-free, lock-free, real-time safe.
 */
class Compressor
{
public:
    void prepare(double sampleRate, int maxBlock, int channels) noexcept;
    void reset() noexcept;

    /**
     * Process audio in-place according to the Clean v1 contract.
     */
    void process(float* const* audio, int numSamples, const Params& params) noexcept;

    /**
     * Step the gain reduction envelope from an external/filtered detector peak (linear)
     * using the exact Clean v1 law. Allows wrappers to implement sidechain without
     * altering or duplicating the Clean v1 contract.
     */
    [[nodiscard]] double stepGainReductionDb(double detectorPeakLinear,
                                             const Params& params) noexcept;

    /**
     * Last computed gain reduction in positive dB (useful for tests & telemetry).
     */
    [[nodiscard]] double getCurrentGainReductionDb() const noexcept { return grDb_; }
    [[nodiscard]] double getSampleRate() const noexcept { return sampleRate_; }
    [[nodiscard]] int getNumChannels() const noexcept { return channels_; }

private:
    double sampleRate_ = 48000.0;
    int maxBlock_      = 512;
    int channels_      = 2;
    double grDb_       = 0.0;
};

} // namespace vtt::clean_v1
