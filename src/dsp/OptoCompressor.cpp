#include "dsp/OptoCompressor.h"

namespace vtt::dsp
{

void OptoCompressor::prepare(double sampleRate) noexcept
{
    sampleRate_ = std::max(1000.0, sampleRate);
    reset();
}

void OptoCompressor::reset() noexcept
{
    grFast_          = 0.0;
    grSlow_          = 0.0;
    exposureMemory_  = 0.0;
    lockedSlowTauMs_ = kMinSlowTauMs;
    lockedWeight_    = computeWeightForT(kMinSlowTauMs);
    inRelease_       = false;
}

double OptoCompressor::stepGainReductionDb(double detectorPeakLinear, const Params& params) noexcept
{
    const double inDb     = vtt::clean_v1::linearPeakToDb(detectorPeakLinear);
    const double targetGr = computeStaticGrDb(inDb, params);
    const double grTotal  = grFast_ + grSlow_;
    const double tScale   = std::clamp(static_cast<double>(params.timeScale), 0.25, 4.0);

    if (targetGr > grTotal)
    {
        // Attack phase (nominal 10 ms)
        const double aAtk = vtt::clean_v1::computeSmoothingCoeff(kNominalAttackMs, sampleRate_);
        const double next = aAtk * grTotal + (1.0 - aAtk) * targetGr;

        // Keep fast/slow partition continuous using current weight
        grFast_    = lockedWeight_ * next;
        grSlow_    = (1.0 - lockedWeight_) * next;
        inRelease_ = false;
    }
    else
    {
        // Transition into release: lock T in [130, 1350] ms from exposure memory ONCE at onset
        if (!inRelease_)
        {
            const double exposureNorm = std::clamp(exposureMemory_ / 10.0, 0.0, 1.0);
            lockedSlowTauMs_          = kMinSlowTauMs + exposureNorm * (kMaxSlowTauMs - kMinSlowTauMs);
            lockedWeight_             = computeWeightForT(lockedSlowTauMs_);

            // Re-partition current grTotal continuously at release onset
            grFast_    = lockedWeight_ * grTotal;
            grSlow_    = (1.0 - lockedWeight_) * grTotal;
            inRelease_ = true;
        }

        const double aFast = vtt::clean_v1::computeSmoothingCoeff(kFastTauMs * tScale, sampleRate_);
        const double aSlow = vtt::clean_v1::computeSmoothingCoeff(lockedSlowTauMs_ * tScale, sampleRate_);

        const double targetFast = lockedWeight_ * targetGr;
        const double targetSlow = (1.0 - lockedWeight_) * targetGr;

        grFast_ = aFast * grFast_ + (1.0 - aFast) * targetFast;
        grSlow_ = aSlow * grSlow_ + (1.0 - aSlow) * targetSlow;
    }

    const double newTotal = grFast_ + grSlow_;

    // Update slow exposure memory (accumulates during compression with ~2.2 s tau,
    // decays slowly with ~3.0 s tau so 100 ms vs 1 s vs 5 s pulses produce distinct tails)
    const double memTauMs = (newTotal > exposureMemory_) ? 2200.0 : 3000.0;
    const double aMem     = vtt::clean_v1::computeSmoothingCoeff(memTauMs, sampleRate_);
    exposureMemory_       = aMem * exposureMemory_ + (1.0 - aMem) * newTotal;

    if (!std::isfinite(grFast_) || grFast_ < 1e-15) grFast_ = 0.0;
    if (!std::isfinite(grSlow_) || grSlow_ < 1e-15) grSlow_ = 0.0;
    if (!std::isfinite(exposureMemory_) || exposureMemory_ < 1e-15) exposureMemory_ = 0.0;

    return grFast_ + grSlow_;
}

} // namespace vtt::dsp
