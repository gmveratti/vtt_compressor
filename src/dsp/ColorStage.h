#pragma once

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>

namespace vtt::dsp
{

/**
 * Independent harmonic Color stage with true bypass, Drive, Trim,
 * small-signal-normalized Symmetric and DC-compensated Asymmetric waveshapers,
 * and selectable 1x / 2x / 4x linear-phase halfband FIR oversampling.
 *
 * Internal calibration reference: -18 dBFS peak sine (0.12589254 linear).
 * Small-signal derivative f'(0) == 1.0 for both topologies across all Drive settings.
 */
class ColorStage
{
public:
    static constexpr double kCalibrationPeakLinear = 0.12589254117941673; // -18 dBFS

    enum class Topology : int
    {
        Symmetric  = 0,
        Asymmetric = 1
    };

    struct Params
    {
        bool enabled      = false;
        Topology topology = Topology::Symmetric;
        float drivePct    = 25.0f; // [0, 100] %
        float trimDb      = 0.0f;  // [-12, +12] dB
    };

    void prepare(double sampleRate, int oversamplingFactor = 4) noexcept;
    void reset() noexcept;

    [[nodiscard]] int getOversamplingFactor() const noexcept { return osFactor_; }
    [[nodiscard]] int getLatencySamples() const noexcept { return latencySamples_; }

    /**
     * Process one stereo sample pair. Always maintains exact latencySamples_ delay
     * even when bypassed so parallel/dry/bypass alignment never shifts.
     */
    void processSample(double& sampleL, double& sampleR, const Params& params) noexcept;

    /**
     * Pure waveshaper transfer function (normalized to unity small-signal gain at x=0).
     */
    [[nodiscard]] static double shapeSample(double x, Topology topology, double driveNorm) noexcept;

private:
    // 31-tap Kaiser (beta=6.5) linear-phase halfband FIR (exact DC gain = 1.0, sharp transition, >65 dB stopband)
    static constexpr int kFirLen = 31;
    static constexpr std::array<double, kFirLen> kHalfbandTaps = {
        -0.0001996183, 0.0,  0.0013712958, 0.0, -0.0044320131, 0.0,  0.0108404689, 0.0,
        -0.0228811343, 0.0,  0.0452676723, 0.0, -0.0940332962, 0.0,  0.3140666248,
         0.5000000000,
         0.3140666248, 0.0, -0.0940332962, 0.0,  0.0452676723, 0.0, -0.0228811343, 0.0,
         0.0108404689, 0.0, -0.0044320131, 0.0,  0.0013712958, 0.0, -0.0001996183
    };

    struct FirFilter
    {
        std::array<double, kFirLen> z{};

        void reset() noexcept { z.fill(0.0); }

        inline double process(double x) noexcept
        {
            for (int i = kFirLen - 1; i > 0; --i)
                z[static_cast<size_t>(i)] = z[static_cast<size_t>(i - 1)];
            z[0] = x;

            double sum = kHalfbandTaps[15] * z[15]
                       + kHalfbandTaps[14] * (z[14] + z[16])
                       + kHalfbandTaps[12] * (z[12] + z[18])
                       + kHalfbandTaps[10] * (z[10] + z[20])
                       + kHalfbandTaps[8]  * (z[8]  + z[22])
                       + kHalfbandTaps[6]  * (z[6]  + z[24])
                       + kHalfbandTaps[4]  * (z[4]  + z[26])
                       + kHalfbandTaps[2]  * (z[2]  + z[28])
                       + kHalfbandTaps[0]  * (z[0]  + z[30]);
            if (std::abs(sum) < 1e-24)
                sum = 0.0;
            return sum;
        }
    };

    struct DcBlocker
    {
        double x1 = 0.0, y1 = 0.0, r = 0.9985;
        void prepare(double sr) noexcept { r = std::exp(-2.0 * 3.14159265358979323846 * 10.0 / std::max(1000.0, sr)); }
        void reset() noexcept { x1 = 0.0; y1 = 0.0; }
        inline double process(double x) noexcept
        {
            const double y = x - x1 + r * y1;
            x1 = x;
            y1 = (std::abs(y) < 1e-24) ? 0.0 : y;
            return y1;
        }
    };

    struct FixedDelay
    {
        static constexpr int kMaxDelay = 32;
        std::array<double, kMaxDelay> buf{};
        int writeIdx = 0;
        int delay    = 0;

        void reset(int delaySamples) noexcept
        {
            buf.fill(0.0);
            writeIdx = 0;
            delay    = std::clamp(delaySamples, 0, kMaxDelay - 1);
        }

        inline double process(double x) noexcept
        {
            if (delay <= 0)
                return x;
            buf[static_cast<size_t>(writeIdx)] = x;
            const int readIdx = (writeIdx - delay + kMaxDelay) % kMaxDelay;
            writeIdx = (writeIdx + 1) % kMaxDelay;
            return buf[static_cast<size_t>(readIdx)];
        }
    };

    double processChannel(int ch, double x, const Params& params) noexcept;

    double sampleRate_  = 48000.0;
    int osFactor_       = 4;
    int latencySamples_ = 0;

    // 2 channels x 2 cascaded 2x stages (for up to 4x)
    std::array<FirFilter, 2> up1_, dn1_;
    std::array<FirFilter, 2> up2_, dn2_;
    std::array<DcBlocker, 2> dcBlocker_;
    std::array<FixedDelay, 2> bypassDelay_;
};

} // namespace vtt::dsp
