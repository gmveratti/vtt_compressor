#pragma once

#include "dsp/CleanV1.h"
#include "dsp/ColorStage.h"
#include "dsp/DetectorFilters.h"
#include "dsp/FetCompressor.h"
#include "dsp/OptoCompressor.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>

namespace vtt::dsp
{

enum class CompressorMode : int
{
    Clean = 0,
    FET   = 1,
    Opto  = 2
};

enum class SidechainSource : int
{
    Internal = 0,
    External = 1
};

enum class ColorTopology : int
{
    Symmetric  = 0,
    Asymmetric = 1
};

struct EngineParams
{
    CompressorMode mode = CompressorMode::Clean;

    // Clean parameters
    float thresholdDb = -18.0f;
    float ratio       = 3.0f;
    float kneeDb      = 6.0f;
    float attackMs    = 15.0f;
    float releaseMs   = 120.0f;

    // Gain & Mix
    float inputTrimDb  = 0.0f;
    float outputTrimDb = 0.0f;
    float makeupDb     = 0.0f;
    float mixPct       = 100.0f;
    bool bypass        = false;

    // Sidechain
    SidechainSource scSource = SidechainSource::Internal;
    bool scHpfOn             = false;
    float scHpfFreqHz        = 80.0f;
    bool scLpfOn             = false;
    float scLpfFreqHz        = 12000.0f;
    bool scListen            = false;

    // FET parameters
    int fetRatioIndex   = 0;      // 0:4, 1:8, 2:12, 3:20
    float fetAttackUs   = 200.0f; // 20..800 us
    float fetReleaseMs  = 250.0f; // 50..1100 ms
    float fetInputDb    = 0.0f;   // -24..+36 dB
    float fetOutputDb   = 0.0f;   // -24..+24 dB
    bool fetPunch       = false;

    // Opto parameters
    float optoAmountPct = 45.0f; // 0..100 %
    float optoTimeScale = 1.0f;  // 0.25..4.0 x
    bool optoLimit      = false;

    // Color stage
    bool colorOn            = false;
    ColorTopology colorType = ColorTopology::Symmetric;
    float colorDrivePct     = 25.0f;
    float colorTrimDb       = 0.0f;
};

struct BlockTelemetry
{
    float maxInputDb       = -60.0f;
    float maxOutputDb      = -60.0f;
    float maxDetectorDb    = -60.0f;
    float maxGrDb          = 0.0f;
    float maxInputPeakL    = -60.0f;
    float maxInputPeakR    = -60.0f;
    float maxOutputPeakL   = -60.0f;
    float maxOutputPeakR   = -60.0f;
    bool externalAvailable = false;
    bool usingExternal     = false;
};

class OnePoleSmoother
{
public:
    void prepare(double sampleRate, double timeMs) noexcept
    {
        coeff_ = vtt::clean_v1::computeSmoothingCoeff(timeMs, sampleRate);
    }

    void reset(double value) noexcept
    {
        current_ = value;
        target_  = value;
    }

    void setTarget(double target) noexcept { target_ = target; }

    [[nodiscard]] inline double next() noexcept
    {
        current_ = coeff_ * current_ + (1.0 - coeff_) * target_;
        return current_;
    }

    [[nodiscard]] double current() const noexcept { return current_; }

private:
    double coeff_   = 0.99;
    double current_ = 0.0;
    double target_  = 0.0;
};

/**
 * Complete VTT COMP audio engine (pure C++20, allocation-free in process).
 * Separates detector filtering, Clean/FET/Opto cores, Color stage, and delay-compensated
 * dry/parallel/bypass routing with constant reported latency and click-free mode switching.
 */
class VttCompEngine
{
public:
    static constexpr int kColorOversamplingFactor = 4;

    void prepare(double sampleRate, int maxBlockSize, int numChannels);
    void reset() noexcept;

    void process(float* const* mainAudio,
                 int numMainChannels,
                 const float* const* sidechainAudio,
                 int numSidechainChannels,
                 bool externalBusConnected,
                 int numSamples,
                 const EngineParams& params,
                 BlockTelemetry* outTelemetry = nullptr) noexcept;

    [[nodiscard]] int getLatencySamples() const noexcept { return latencySamples_; }
    [[nodiscard]] double getCurrentGrDb() const noexcept { return lastGrDb_; }

private:
    struct StereoFixedDelay
    {
        static constexpr int kMaxDelay = 32;
        std::array<std::array<double, kMaxDelay>, 2> buf{};
        int writeIdx = 0;
        int delay    = 0;

        void reset(int delaySamples) noexcept
        {
            buf[0].fill(0.0);
            buf[1].fill(0.0);
            writeIdx = 0;
            delay    = std::clamp(delaySamples, 0, kMaxDelay - 1);
        }

        inline void process(double inL, double inR, double& outL, double& outR) noexcept
        {
            if (delay <= 0)
            {
                outL = inL;
                outR = inR;
                return;
            }
            buf[0][static_cast<size_t>(writeIdx)] = inL;
            buf[1][static_cast<size_t>(writeIdx)] = inR;
            const int readIdx = (writeIdx - delay + kMaxDelay) % kMaxDelay;
            writeIdx = (writeIdx + 1) % kMaxDelay;
            outL = buf[0][static_cast<size_t>(readIdx)];
            outR = buf[1][static_cast<size_t>(readIdx)];
        }
    };

    static inline double dbToLinear(double db) noexcept
    {
        return std::pow(10.0, db / 20.0);
    }

    static inline float peakToDbClamped(double peak) noexcept
    {
        const double db = 20.0 * std::log10(std::max(peak, 1e-6));
        return static_cast<float>(std::clamp(db, -96.0, 24.0));
    }

    void updateDetectorFilters(const EngineParams& params) noexcept;

    double sampleRate_  = 48000.0;
    int maxBlockSize_   = 512;
    int numChannels_    = 2;
    int latencySamples_ = 0;
    double lastGrDb_    = 0.0;

    // Separated DSP cores
    vtt::clean_v1::Compressor cleanCore_;
    FetCompressor fetCore_;
    OptoCompressor optoCore_;
    ColorStage colorStage_;

    // Detector-only filters
    StereoBiquad scHpf_;
    StereoBiquad scLpf_;
    float lastHpfFreq_ = -1.0f;
    float lastLpfFreq_ = -1.0f;

    // Delay alignment for dry parallel, bypass, and color dry blend
    StereoFixedDelay rawDelay_;
    StereoFixedDelay auditionDelay_;
    bool colorRunning_ = false;
    StereoFixedDelay dryDelay_;
    StereoFixedDelay wetColorBypassDelay_;

    // Click-free mode crossfade state
    CompressorMode activeMode_   = CompressorMode::Clean;
    static constexpr size_t modeCount = 3;
    std::array<double, modeCount> weights_{}, fadeStart_{};
    double modeXfade_ = 0.0;
    double modeXfadeStep_        = 0.005;

    // Parameter smoothers
    OnePoleSmoother smInputGain_;
    OnePoleSmoother smOutputGain_;
    OnePoleSmoother smMakeupGain_;
    OnePoleSmoother smMix_;
    OnePoleSmoother smBypass_;
    OnePoleSmoother smListen_;
    OnePoleSmoother smColorMix_;
    OnePoleSmoother smThreshold_;
    OnePoleSmoother smRatio_;
    OnePoleSmoother smKnee_;
    OnePoleSmoother smAttack_;
    OnePoleSmoother smRelease_;
    OnePoleSmoother smFetInputGain_;
    OnePoleSmoother smFetOutputGain_;
    bool smoothersInitialized_ = false;
};

} // namespace vtt::dsp
