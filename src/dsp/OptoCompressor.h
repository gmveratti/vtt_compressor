#pragma once

#include "dsp/CleanV1.h"
#include <algorithm>
#include <cmath>

namespace vtt::dsp
{

/**
 * Opto leveling compressor with exposure-dependent bi-exponential recovery memory.
 *
 * Free recovery model (at nominal Time = 1.0x) after stimulus removal:
 *   g(t) = w * exp(-t / 35) + (1 - w) * exp(-t / T),  t in ms
 *   T in [130, 1350] ms fixed at release onset from slow GR exposure memory
 *   w = (exp(-60 / T) - 0.5) / (exp(-60 / T) - exp(-60 / 35))
 * so g(60 ms) = 0.500, and for T = 130 / 500 ms the 1% tail occurs near ~555 / ~1907 ms.
 *
 * All internal states (grFast, grSlow, exposureMemory) remain continuous across attack
 * resumptions and target changes; the tail is never reset per sample.
 */
class OptoCompressor
{
public:
    static constexpr double kNominalAttackMs = 10.0;
    static constexpr double kFastTauMs       = 35.0;
    static constexpr double kMinSlowTauMs    = 130.0;
    static constexpr double kMaxSlowTauMs    = 1350.0;
    static constexpr double kKneeDb          = 18.0;

    struct Params
    {
        float amountPct = 45.0f; // [0, 100] % -> threshold from -6 to -42 dBFS
        float timeScale = 1.0f;  // [0.25, 4.0] x multiplier on recovery time constants
        bool limitMode  = false; // false: Compress (3.5:1), true: Limit (10:1)
    };

    [[nodiscard]] static double computeThresholdDb(double amountPct) noexcept
    {
        return -6.0 - 0.36 * std::clamp(amountPct, 0.0, 100.0);
    }

    [[nodiscard]] static double computeStaticGrDb(double inputDb, const Params& p) noexcept
    {
        const double thresh = computeThresholdDb(static_cast<double>(p.amountPct));
        const double ratio  = p.limitMode ? 10.0 : 3.5;
        return vtt::clean_v1::computeStaticGainReductionDb(inputDb, thresh, ratio, kKneeDb);
    }

    [[nodiscard]] static double computeWeightForT(double slowTauMs) noexcept
    {
        const double T    = std::clamp(slowTauMs, kMinSlowTauMs, kMaxSlowTauMs);
        const double eT   = std::exp(-60.0 / T);
        const double e35  = std::exp(-60.0 / kFastTauMs);
        const double den  = eT - e35;
        if (std::abs(den) < 1e-12)
            return 0.5;
        return std::clamp((eT - 0.5) / den, 0.0, 1.0);
    }

    void prepare(double sampleRate) noexcept;
    void reset() noexcept;

    [[nodiscard]] double stepGainReductionDb(double detectorPeakLinear, const Params& params) noexcept;

    [[nodiscard]] double getCurrentGrDb() const noexcept { return grFast_ + grSlow_; }
    [[nodiscard]] double getCurrentSlowTauMs() const noexcept { return lockedSlowTauMs_; }
    [[nodiscard]] double getExposureMemory() const noexcept { return exposureMemory_; }

private:
    double sampleRate_      = 48000.0;
    double grFast_          = 0.0;
    double grSlow_          = 0.0;
    double exposureMemory_  = 0.0; // Slow integrator of GR exposure (dB)
    double lockedSlowTauMs_ = kMinSlowTauMs;
    double lockedWeight_    = 0.5;
    bool inRelease_         = false;
};

} // namespace vtt::dsp
