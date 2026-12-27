#include "dsp/FetCompressor.h"

namespace vtt::dsp
{

void FetCompressor::prepare(double sampleRate) noexcept
{
    sampleRate_ = std::max(1000.0, sampleRate);
    punchHpf_.setHighPass(sampleRate_, 120.0, 0.7071067811865476);
    punchShelf_.setHighShelf(sampleRate_, 3500.0, 3.0, 0.7071067811865476);
    reset();
}

void FetCompressor::reset() noexcept
{
    grDb_     = 0.0;
    prevPeak_ = 0.0;
    punchHpf_.reset();
    punchShelf_.reset();
}

double FetCompressor::stepGainReductionDb(double detSampleL,
                                          double detSampleR,
                                          bool useExternalSidechain,
                                          const Params& params) noexcept
{
    double dL = detSampleL;
    double dR = detSampleR;

    if (params.punch)
    {
        dL = punchShelf_.processSample(0, punchHpf_.processSample(0, dL));
        dR = punchShelf_.processSample(1, punchHpf_.processSample(1, dR));
    }

    const double curPeak = std::max(std::abs(dL), std::abs(dR));

    const double ratio     = ratioFromIndex(params.ratioIndex);
    const double atkSec    = std::clamp(static_cast<double>(params.attackUs), 20.0, 800.0) * 1e-6;
    const double relSec    = std::clamp(static_cast<double>(params.releaseMs), 50.0, 1100.0) * 1e-3;
    const double osSr      = sampleRate_ * static_cast<double>(kInternalOversample);
    const double aAtk      = std::exp(-1.0 / (atkSec * osSr));
    const double aRel      = std::exp(-1.0 / (relSec * osSr));
    const double rMinusOne = ratio - 1.0;

    double gr = grDb_;

    for (int sub = 1; sub <= kInternalOversample; ++sub)
    {
        const double frac    = static_cast<double>(sub) / static_cast<double>(kInternalOversample);
        const double subPeak = prevPeak_ + frac * (curPeak - prevPeak_);
        const double inDb    = 20.0 * std::log10(std::max(subPeak, 1e-9));

        if (!useExternalSidechain)
        {
            // Stabilized implicit feedback update:
            // g_next = a * g_prev + (1 - a) * (R - 1) * max(0, inDb - g_next - T)
            const double excess = inDb - kReferenceThresholdDb;
            const double eqGr   = (1.0 - 1.0 / ratio) * std::max(0.0, excess);
            const double a      = (eqGr > gr) ? aAtk : aRel;

            if (excess > a * gr)
            {
                const double k = (1.0 - a) * rMinusOne;
                gr = (a * gr + k * excess) / (1.0 + k);
            }
            else
            {
                gr = a * gr;
            }
        }
        else
        {
            // External sidechain: feed-forward with equivalent steady-state curve
            const double targetGr = (1.0 - 1.0 / ratio) * std::max(0.0, inDb - kReferenceThresholdDb);
            const double a        = (targetGr > gr) ? aAtk : aRel;
            gr = a * gr + (1.0 - a) * targetGr;
        }

        if (!std::isfinite(gr) || gr < 1e-15)
            gr = 0.0;
    }

    prevPeak_ = curPeak;
    grDb_     = gr;
    return grDb_;
}

} // namespace vtt::dsp
