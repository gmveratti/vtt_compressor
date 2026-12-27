#pragma once

#include "dsp/DetectorFilters.h"
#include <algorithm>
#include <cmath>

namespace vtt::dsp
{

/**
 * FET feedback compressor core.
 *
 * Internal sidechain uses a stabilized implicit feedback recurrence from the
 * compressed output (before makeup, saturation, and mix):
 *   g[n] = a * g[n-1] + (1 - a) * (R - 1) * max(0, L_in - g[n] - T)
 * Solved in closed form at 4x internal oversampling for sub-sample attack resolution
 * (down to 20 us even at 44.1 kHz) with unconditional monotonicity and zero oscillation.
 *
 * External sidechain switches to feed-forward with the equivalent steady-state curve
 * (1 - 1/R) * max(0, L_ext - T), documented in the architecture & validation report.
 */
class FetCompressor
{
public:
    static constexpr double kReferenceThresholdDb = -18.0;
    static constexpr int kInternalOversample      = 4;

    struct Params
    {
        int ratioIndex   = 0;      // 0: 4:1, 1: 8:1, 2: 12:1, 3: 20:1
        float attackUs   = 200.0f; // [20, 800] us
        float releaseMs  = 250.0f; // [50, 1100] ms
        float inputDb    = 0.0f;   // [-24, +36] dB
        float outputDb   = 0.0f;   // [-24, +24] dB
        bool punch       = false;  // Detector-only HPF + gentle HF emphasis
    };

    static constexpr double ratioFromIndex(int idx) noexcept
    {
        constexpr double kRatios[4] = {4.0, 8.0, 12.0, 20.0};
        return kRatios[std::clamp(idx, 0, 3)];
    }

    /**
     * Steady-state nominal transfer output in dBFS for a given input level (before Fet Input drive).
     */
    [[nodiscard]] static double computeStaticOutputDb(double inputDb, int ratioIndex, double inputDriveDb) noexcept
    {
        const double r  = ratioFromIndex(ratioIndex);
        const double x  = (inputDb + inputDriveDb) - kReferenceThresholdDb;
        const double gr = (1.0 - 1.0 / r) * std::max(0.0, x);
        return inputDb - gr;
    }

    void prepare(double sampleRate) noexcept;
    void reset() noexcept;

    /**
     * Step one base-rate sample.
     * - internalPeakLinear: peak of input audio AFTER FET Input drive (before compression).
     * - externalPeakLinear: peak of external sidechain signal (used only when useExternalSidechain is true).
     * - punchL/punchR: detector audio samples for optional Punch filter (detector-only).
     * Returns positive gain reduction in dB.
     */
    [[nodiscard]] double stepGainReductionDb(double detSampleL,
                                             double detSampleR,
                                             bool useExternalSidechain,
                                             const Params& params) noexcept;

    [[nodiscard]] double getCurrentGrDb() const noexcept { return grDb_; }

private:
    double sampleRate_ = 48000.0;
    double grDb_       = 0.0;
    double prevPeak_   = 0.0;

    // Optional Punch detector filters (120 Hz HPF + 3.5 kHz +3 dB high-shelf)
    StereoBiquad punchHpf_;
    StereoBiquad punchShelf_;
};

} // namespace vtt::dsp
