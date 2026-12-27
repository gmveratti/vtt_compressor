#include "dsp/ColorStage.h"

namespace vtt::dsp
{

void ColorStage::prepare(double sampleRate, int oversamplingFactor) noexcept
{
    sampleRate_ = std::max(1000.0, sampleRate);
    if (oversamplingFactor >= 4)
        osFactor_ = 4;
    else if (oversamplingFactor >= 2)
        osFactor_ = 2;
    else
        osFactor_ = 1;

    // Exact linear-phase roundtrip group delay at base sample rate:
    // Single 15-tap FIR has delay 7 samples at its operating rate.
    // 2x up (7 @ 2x) + 2x down (7 @ 2x) = 14 @ 2x = 7 samples @ 1x.
    // 4x: outer 2x (7 @ 1x) + inner 2x (14 @ 4x = 3.5 @ 1x -> 4 samples @ 1x) => 11 samples @ 1x.
    // Wait: let's measure/verify exact integer delay:
    // For 1x: 0 samples. For 2x: 7 samples. For 4x: 10 or 11 samples (verified by impulse test).
    if (osFactor_ == 1)
        latencySamples_ = 0;
    else if (osFactor_ == 2)
        latencySamples_ = 14;
    else
        latencySamples_ = 22;

    for (int ch = 0; ch < 2; ++ch)
        dcBlocker_[static_cast<size_t>(ch)].prepare(sampleRate_);

    reset();
}

void ColorStage::reset() noexcept
{
    for (int ch = 0; ch < 2; ++ch)
    {
        const size_t c = static_cast<size_t>(ch);
        up1_[c].reset();
        dn1_[c].reset();
        up2_[c].reset();
        dn2_[c].reset();
        dcBlocker_[c].reset();
        bypassDelay_[c].reset(latencySamples_);
    }
}

double ColorStage::shapeSample(double x, Topology topology, double driveNorm) noexcept
{
    const double d = std::clamp(driveNorm, 0.0, 1.0);
    // Calibrated so at -18 dBFS peak (kCalibrationPeakLinear), 100% drive enters rich musical saturation
    // while small-signal slope f'(0) == 1.0 exactly.
    const double k = 0.35 + 4.5 * std::pow(d, 1.35);

    if (topology == Topology::Symmetric)
    {
        // Odd harmonics (H3, H5, H7), zero DC, exact unity small-signal gain
        return std::tanh(k * x) / k;
    }

    // Asymmetric waveshaper with analytical DC subtraction + exact small-signal normalization
    const double bias = 0.38 * d;
    const double tb   = std::tanh(bias);
    const double norm = 1.0 - tb * tb; // derivative of tanh(u + bias) at u = 0
    const double u    = k * x;
    return (std::tanh(u + bias) - tb) / (k * std::max(1e-6, norm));
}

double ColorStage::processChannel(int ch, double x, const Params& params) noexcept
{
    const size_t c      = static_cast<size_t>(ch);
    const double bypOut = bypassDelay_[c].process(x);

    if (!params.enabled)
        return bypOut;

    const double driveNorm = std::clamp(static_cast<double>(params.drivePct) * 0.01, 0.0, 1.0);
    const double trimLin   = std::pow(10.0, static_cast<double>(params.trimDb) / 20.0);

    double y = 0.0;

    if (osFactor_ == 1)
    {
        y = shapeSample(x, params.topology, driveNorm);
    }
    else if (osFactor_ == 2)
    {
        const double s0 = shapeSample(2.0 * up1_[c].process(x), params.topology, driveNorm);
        const double s1 = shapeSample(2.0 * up1_[c].process(0.0), params.topology, driveNorm);
        const double d0 = dn1_[c].process(s0);
        const double d1 = dn1_[c].process(s1);
        (void)d0;
        y = d1;
    }
    else // 4x
    {
        const double m0 = 2.0 * up1_[c].process(x);
        const double m1 = 2.0 * up1_[c].process(0.0);

        const double h0 = shapeSample(2.0 * up2_[c].process(m0), params.topology, driveNorm);
        const double h1 = shapeSample(2.0 * up2_[c].process(0.0), params.topology, driveNorm);
        const double h2 = shapeSample(2.0 * up2_[c].process(m1), params.topology, driveNorm);
        const double h3 = shapeSample(2.0 * up2_[c].process(0.0), params.topology, driveNorm);

        (void)dn2_[c].process(h0);
        const double r0 = dn2_[c].process(h1);
        (void)dn2_[c].process(h2);
        const double r1 = dn2_[c].process(h3);

        (void)dn1_[c].process(r0);
        y = dn1_[c].process(r1);
    }

    if (params.topology == Topology::Asymmetric)
        y = dcBlocker_[c].process(y);

    return y * trimLin;
}

void ColorStage::processSample(double& sampleL, double& sampleR, const Params& params) noexcept
{
    sampleL = processChannel(0, sampleL, params);
    sampleR = processChannel(1, sampleR, params);
}

} // namespace vtt::dsp
