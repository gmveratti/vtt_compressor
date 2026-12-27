#pragma once

#include <algorithm>
#include <array>
#include <cmath>

namespace vtt::dsp
{

/**
 * Allocation-free, stereo-capable 2nd-order RBJ biquad filter (Direct Form II Transposed)
 * used strictly in detector / sidechain paths.
 */
class StereoBiquad
{
public:
    void reset() noexcept
    {
        for (auto& s : z1_) s = 0.0;
        for (auto& s : z2_) s = 0.0;
    }

    void setBypass() noexcept
    {
        b0_ = 1.0; b1_ = 0.0; b2_ = 0.0;
        a1_ = 0.0; a2_ = 0.0;
    }

    void setHighPass(double sampleRate, double freqHz, double q = 0.7071067811865476) noexcept
    {
        const double sr = std::max(1000.0, sampleRate);
        const double f  = std::clamp(freqHz, 5.0, 0.45 * sr);
        const double w0 = 2.0 * kPi * f / sr;
        const double cw = std::cos(w0);
        const double sw = std::sin(w0);
        const double alpha = sw / (2.0 * std::max(0.1, q));

        const double a0 = 1.0 + alpha;
        b0_ = ((1.0 + cw) * 0.5) / a0;
        b1_ = -(1.0 + cw) / a0;
        b2_ = ((1.0 + cw) * 0.5) / a0;
        a1_ = (-2.0 * cw) / a0;
        a2_ = (1.0 - alpha) / a0;
    }

    void setLowPass(double sampleRate, double freqHz, double q = 0.7071067811865476) noexcept
    {
        const double sr = std::max(1000.0, sampleRate);
        const double f  = std::clamp(freqHz, 20.0, 0.45 * sr);
        const double w0 = 2.0 * kPi * f / sr;
        const double cw = std::cos(w0);
        const double sw = std::sin(w0);
        const double alpha = sw / (2.0 * std::max(0.1, q));

        const double a0 = 1.0 + alpha;
        b0_ = ((1.0 - cw) * 0.5) / a0;
        b1_ = (1.0 - cw) / a0;
        b2_ = ((1.0 - cw) * 0.5) / a0;
        a1_ = (-2.0 * cw) / a0;
        a2_ = (1.0 - alpha) / a0;
    }

    void setHighShelf(double sampleRate, double freqHz, double gainDb, double slope = 0.7071067811865476) noexcept
    {
        const double sr = std::max(1000.0, sampleRate);
        const double f  = std::clamp(freqHz, 20.0, 0.45 * sr);
        const double A  = std::pow(10.0, gainDb / 40.0);
        const double w0 = 2.0 * kPi * f / sr;
        const double cw = std::cos(w0);
        const double sw = std::sin(w0);
        const double alpha = sw / 2.0 * std::sqrt((A + 1.0 / A) * (1.0 / std::max(0.1, slope) - 1.0) + 2.0);
        const double twoSqrtAAlpha = 2.0 * std::sqrt(A) * alpha;

        const double a0 = (A + 1.0) - (A - 1.0) * cw + twoSqrtAAlpha;
        b0_ = (A * ((A + 1.0) + (A - 1.0) * cw + twoSqrtAAlpha)) / a0;
        b1_ = (-2.0 * A * ((A - 1.0) + (A + 1.0) * cw)) / a0;
        b2_ = (A * ((A + 1.0) + (A - 1.0) * cw - twoSqrtAAlpha)) / a0;
        a1_ = (2.0 * ((A - 1.0) - (A + 1.0) * cw)) / a0;
        a2_ = ((A + 1.0) - (A - 1.0) * cw - twoSqrtAAlpha) / a0;
    }

    [[nodiscard]] inline double processSample(int ch, double x) noexcept
    {
        const size_t c = static_cast<size_t>(std::clamp(ch, 0, 1));
        const double y = b0_ * x + z1_[c];
        z1_[c] = b1_ * x - a1_ * y + z2_[c];
        z2_[c] = b2_ * x - a2_ * y;

        // Denormal flush
        if (std::abs(z1_[c]) < 1e-24) z1_[c] = 0.0;
        if (std::abs(z2_[c]) < 1e-24) z2_[c] = 0.0;
        return y;
    }

private:
    static constexpr double kPi = 3.14159265358979323846;
    double b0_ = 1.0, b1_ = 0.0, b2_ = 0.0, a1_ = 0.0, a2_ = 0.0;
    std::array<double, 2> z1_{0.0, 0.0};
    std::array<double, 2> z2_{0.0, 0.0};
};

} // namespace vtt::dsp
