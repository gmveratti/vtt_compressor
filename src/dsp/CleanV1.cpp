#include "dsp/CleanV1.h"

namespace vtt::clean_v1
{

void Compressor::prepare(double sampleRate, int maxBlock, int channels) noexcept
{
    sampleRate_ = std::max(1.0, sampleRate);
    maxBlock_   = std::max(1, maxBlock);
    channels_   = std::max(1, channels);
    reset();
}

void Compressor::reset() noexcept
{
    grDb_ = 0.0;
}

double Compressor::stepGainReductionDb(double detectorPeakLinear,
                                       const Params& params) noexcept
{
    const double inputDb  = linearPeakToDb(detectorPeakLinear);
    const double targetGr = computeStaticGainReductionDb(
        inputDb,
        static_cast<double>(params.thresholdDb),
        static_cast<double>(params.ratio),
        static_cast<double>(params.kneeDb));

    const double timeMs = (targetGr > grDb_)
                              ? static_cast<double>(params.attackMs)
                              : static_cast<double>(params.releaseMs);

    const double a = computeSmoothingCoeff(timeMs, sampleRate_);
    grDb_          = a * grDb_ + (1.0 - a) * targetGr;

    if (!std::isfinite(grDb_) || grDb_ < 1e-15)
        grDb_ = 0.0;

    return grDb_;
}

void Compressor::process(float* const* audio, int numSamples, const Params& params) noexcept
{
    if (audio == nullptr || numSamples <= 0 || channels_ <= 0)
        return;

    // Precompute coefficients once per block since Params are constant within a process() call
    // (per-sample smoothing of parameters belongs in the wrapper).
    const double attackCoeff  = computeSmoothingCoeff(static_cast<double>(params.attackMs), sampleRate_);
    const double releaseCoeff = computeSmoothingCoeff(static_cast<double>(params.releaseMs), sampleRate_);
    const double thresholdDb  = static_cast<double>(params.thresholdDb);
    const double ratio        = static_cast<double>(params.ratio);
    const double kneeDb       = static_cast<double>(params.kneeDb);

    double gr = grDb_;

    for (int n = 0; n < numSamples; ++n)
    {
        double peak = 0.0;
        for (int ch = 0; ch < channels_; ++ch)
        {
            const double v = std::abs(static_cast<double>(audio[ch][n]));
            if (v > peak)
                peak = v;
        }

        const double inputDb  = linearPeakToDb(peak);
        const double targetGr = computeStaticGainReductionDb(inputDb, thresholdDb, ratio, kneeDb);
        const double a        = (targetGr > gr) ? attackCoeff : releaseCoeff;
        gr                    = a * gr + (1.0 - a) * targetGr;

        if (!std::isfinite(gr) || gr < 1e-15)
            gr = 0.0;

        const float gain = static_cast<float>(gainReductionDbToLinear(gr));
        for (int ch = 0; ch < channels_; ++ch)
            audio[ch][n] *= gain;
    }

    grDb_ = gr;
}

} // namespace vtt::clean_v1
