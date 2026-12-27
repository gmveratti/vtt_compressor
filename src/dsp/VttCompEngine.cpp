#include "dsp/VttCompEngine.h"

namespace vtt::dsp
{

void VttCompEngine::prepare(double sampleRate, int maxBlockSize, int numChannels)
{
    sampleRate_   = std::max(1000.0, sampleRate);
    maxBlockSize_ = std::max(1, maxBlockSize);
    numChannels_  = std::clamp(numChannels, 1, 2);

    cleanCore_.prepare(sampleRate_, maxBlockSize_, numChannels_);
    fetCore_.prepare(sampleRate_);
    optoCore_.prepare(sampleRate_);
    colorStage_.prepare(sampleRate_, kColorOversamplingFactor);

    latencySamples_ = colorStage_.getLatencySamples();

    scHpf_.reset();
    scLpf_.reset();
    lastHpfFreq_ = -1.0f;
    lastLpfFreq_ = -1.0f;

    // 5 ms smoothers for click-free automation, color toggle, and bypass
    smInputGain_.prepare(sampleRate_, 5.0);
    smOutputGain_.prepare(sampleRate_, 5.0);
    smMakeupGain_.prepare(sampleRate_, 5.0);
    smMix_.prepare(sampleRate_, 5.0);
    smBypass_.prepare(sampleRate_, 5.0);
    smColorMix_.prepare(sampleRate_, 5.0);
    smThreshold_.prepare(sampleRate_, 5.0);
    smRatio_.prepare(sampleRate_, 5.0);
    smKnee_.prepare(sampleRate_, 5.0);
    smAttack_.prepare(sampleRate_, 5.0);
    smRelease_.prepare(sampleRate_, 5.0);
    smFetInputGain_.prepare(sampleRate_, 5.0);
    smFetOutputGain_.prepare(sampleRate_, 5.0);

    // 8 ms linear crossfade when switching compressor modes
    modeXfadeStep_ = 1.0 / std::max(1.0, 0.008 * sampleRate_);

    smoothersInitialized_ = false;
    reset();
}

void VttCompEngine::reset() noexcept
{
    cleanCore_.reset();
    fetCore_.reset();
    optoCore_.reset();
    colorStage_.reset();
    scHpf_.reset();
    scLpf_.reset();

    rawDelay_.reset(latencySamples_);
    dryDelay_.reset(latencySamples_);
    wetColorBypassDelay_.reset(latencySamples_);

    modeXfade_            = 0.0;
    lastGrDb_             = 0.0;
    smoothersInitialized_ = false;
}

void VttCompEngine::updateDetectorFilters(const EngineParams& params) noexcept
{
    if (std::abs(params.scHpfFreqHz - lastHpfFreq_) > 1e-3f)
    {
        scHpf_.setHighPass(sampleRate_, static_cast<double>(params.scHpfFreqHz));
        lastHpfFreq_ = params.scHpfFreqHz;
    }
    if (std::abs(params.scLpfFreqHz - lastLpfFreq_) > 1e-3f)
    {
        scLpf_.setLowPass(sampleRate_, static_cast<double>(params.scLpfFreqHz));
        lastLpfFreq_ = params.scLpfFreqHz;
    }
}

void VttCompEngine::process(float* const* mainAudio,
                            int numMainChannels,
                            const float* const* sidechainAudio,
                            int numSidechainChannels,
                            bool externalBusConnected,
                            int numSamples,
                            const EngineParams& params,
                            BlockTelemetry* outTelemetry) noexcept
{
    if (mainAudio == nullptr || numMainChannels <= 0 || numSamples <= 0)
        return;

    const int channels  = std::min(numMainChannels, 2);
    const bool extAvail = externalBusConnected && (sidechainAudio != nullptr) && (numSidechainChannels > 0);
    const bool useExt   = (params.scSource == SidechainSource::External) && extAvail;

    updateDetectorFilters(params);

    if (params.mode != activeMode_)
    {
        previousMode_ = activeMode_;
        activeMode_   = params.mode;
        modeXfade_    = 1.0;
    }

    const double targetInGain     = dbToLinear(static_cast<double>(params.inputTrimDb));
    const double targetOutGain    = dbToLinear(static_cast<double>(params.outputTrimDb));
    const double targetMakeup     = dbToLinear(static_cast<double>(params.makeupDb));
    const double targetMix        = std::clamp(static_cast<double>(params.mixPct) * 0.01, 0.0, 1.0);
    const double targetBypass     = params.bypass ? 1.0 : 0.0;
    const double targetColorMix   = params.colorOn ? 1.0 : 0.0;
    const double targetFetInGain  = dbToLinear(static_cast<double>(params.fetInputDb));
    const double targetFetOutGain = dbToLinear(static_cast<double>(params.fetOutputDb));

    if (!smoothersInitialized_)
    {
        smInputGain_.reset(targetInGain);
        smOutputGain_.reset(targetOutGain);
        smMakeupGain_.reset(targetMakeup);
        smMix_.reset(targetMix);
        smBypass_.reset(targetBypass);
        smColorMix_.reset(targetColorMix);
        smThreshold_.reset(static_cast<double>(params.thresholdDb));
        smRatio_.reset(static_cast<double>(params.ratio));
        smKnee_.reset(static_cast<double>(params.kneeDb));
        smAttack_.reset(static_cast<double>(params.attackMs));
        smRelease_.reset(static_cast<double>(params.releaseMs));
        smFetInputGain_.reset(targetFetInGain);
        smFetOutputGain_.reset(targetFetOutGain);
        activeMode_           = params.mode;
        previousMode_         = params.mode;
        modeXfade_            = 0.0;
        smoothersInitialized_ = true;
    }
    else
    {
        smInputGain_.setTarget(targetInGain);
        smOutputGain_.setTarget(targetOutGain);
        smMakeupGain_.setTarget(targetMakeup);
        smMix_.setTarget(targetMix);
        smBypass_.setTarget(targetBypass);
        smColorMix_.setTarget(targetColorMix);
        smThreshold_.setTarget(static_cast<double>(params.thresholdDb));
        smRatio_.setTarget(static_cast<double>(params.ratio));
        smKnee_.setTarget(static_cast<double>(params.kneeDb));
        smAttack_.setTarget(static_cast<double>(params.attackMs));
        smRelease_.setTarget(static_cast<double>(params.releaseMs));
        smFetInputGain_.setTarget(targetFetInGain);
        smFetOutputGain_.setTarget(targetFetOutGain);
    }

    FetCompressor::Params fetP;
    fetP.ratioIndex = params.fetRatioIndex;
    fetP.attackUs   = params.fetAttackUs;
    fetP.releaseMs  = params.fetReleaseMs;
    fetP.inputDb    = params.fetInputDb;
    fetP.outputDb   = params.fetOutputDb;
    fetP.punch      = params.fetPunch;

    OptoCompressor::Params optoP;
    optoP.amountPct = params.optoAmountPct;
    optoP.timeScale = params.optoTimeScale;
    optoP.limitMode = params.optoLimit;

    ColorStage::Params colorP;
    colorP.enabled  = true; // Controlled smoothly via smColorMix_ against delay-aligned bypass
    colorP.topology = (params.colorType == ColorTopology::Asymmetric)
                          ? ColorStage::Topology::Asymmetric
                          : ColorStage::Topology::Symmetric;
    colorP.drivePct = params.colorDrivePct;
    colorP.trimDb   = params.colorTrimDb;

    double maxInPeak  = 0.0;
    double maxOutPeak = 0.0;
    double maxDetPeak = 0.0;
    double maxGr      = 0.0;
    double maxInL     = 0.0;
    double maxInR     = 0.0;
    double maxOutL    = 0.0;
    double maxOutR    = 0.0;

    for (int n = 0; n < numSamples; ++n)
    {
        const double inGain     = smInputGain_.next();
        const double outGain    = smOutputGain_.next();
        const double makeup     = smMakeupGain_.next();
        const double mix        = smMix_.next();
        const double byp        = smBypass_.next();
        const double colorMix   = smColorMix_.next();
        const double fetInGain  = smFetInputGain_.next();
        const double fetOutGain = smFetOutputGain_.next();

        vtt::clean_v1::Params cleanP;
        cleanP.thresholdDb = static_cast<float>(smThreshold_.next());
        cleanP.ratio       = static_cast<float>(smRatio_.next());
        cleanP.kneeDb      = static_cast<float>(smKnee_.next());
        cleanP.attackMs    = static_cast<float>(smAttack_.next());
        cleanP.releaseMs   = static_cast<float>(smRelease_.next());

        double rawL = static_cast<double>(mainAudio[0][n]);
        double rawR = (channels > 1) ? static_cast<double>(mainAudio[1][n]) : rawL;
        if (!std::isfinite(rawL)) rawL = 0.0;
        if (!std::isfinite(rawR)) rawR = 0.0;

        const double trimL = rawL * inGain;
        const double trimR = rawR * inGain;

        maxInL    = std::max(maxInL, std::abs(trimL));
        maxInR    = std::max(maxInR, std::abs(trimR));
        maxInPeak = std::max(maxInPeak, std::max(std::abs(trimL), std::abs(trimR)));

        // Delay-align raw bypass and dry parallel paths to exact ColorStage latency
        double rawDelL = 0.0, rawDelR = 0.0;
        double dryDelL = 0.0, dryDelR = 0.0;
        rawDelay_.process(rawL, rawR, rawDelL, rawDelR);
        dryDelay_.process(trimL, trimR, dryDelL, dryDelR);

        // Detector signal: NEVER substitute internal when external bus is connected & silent
        double detL = trimL;
        double detR = trimR;
        if (useExt)
        {
            const int scChCount = std::min(numSidechainChannels, 2);
            detL = static_cast<double>(sidechainAudio[0][n]);
            detR = (scChCount > 1) ? static_cast<double>(sidechainAudio[1][n]) : detL;
            if (!std::isfinite(detL)) detL = 0.0;
            if (!std::isfinite(detR)) detR = 0.0;
        }

        if (params.scHpfOn)
        {
            detL = scHpf_.processSample(0, detL);
            detR = scHpf_.processSample(1, detR);
        }
        if (params.scLpfOn)
        {
            detL = scLpf_.processSample(0, detL);
            detR = scLpf_.processSample(1, detR);
        }

        const double detPeak = std::max(std::abs(detL), std::abs(detR));
        maxDetPeak = std::max(maxDetPeak, detPeak);

        auto evalMode = [&](CompressorMode m, double& wL, double& wR) -> double {
            if (m == CompressorMode::Clean)
            {
                const double gr = cleanCore_.stepGainReductionDb(detPeak, cleanP);
                const double g  = vtt::clean_v1::gainReductionDbToLinear(gr) * makeup;
                wL = trimL * g;
                wR = trimR * g;
                return gr;
            }
            if (m == CompressorMode::FET)
            {
                const double fDetL = useExt ? detL : (detL * fetInGain);
                const double fDetR = useExt ? detR : (detR * fetInGain);
                const double gr    = fetCore_.stepGainReductionDb(fDetL, fDetR, useExt, fetP);
                const double g     = vtt::clean_v1::gainReductionDbToLinear(gr) * fetInGain * fetOutGain * makeup;
                wL = trimL * g;
                wR = trimR * g;
                return gr;
            }
            // Opto
            const double gr = optoCore_.stepGainReductionDb(detPeak, optoP);
            const double g  = vtt::clean_v1::gainReductionDbToLinear(gr) * makeup;
            wL = trimL * g;
            wR = trimR * g;
            return gr;
        };

        double wetL = 0.0, wetR = 0.0;
        double activeGr = evalMode(activeMode_, wetL, wetR);

        if (modeXfade_ > 0.0)
        {
            double prevWetL = 0.0, prevWetR = 0.0;
            const double prevGr = evalMode(previousMode_, prevWetL, prevWetR);
            wetL     = wetL * (1.0 - modeXfade_) + prevWetL * modeXfade_;
            wetR     = wetR * (1.0 - modeXfade_) + prevWetR * modeXfade_;
            activeGr = activeGr * (1.0 - modeXfade_) + prevGr * modeXfade_;
            modeXfade_ = std::max(0.0, modeXfade_ - modeXfadeStep_);
        }

        lastGrDb_ = activeGr;
        maxGr     = std::max(maxGr, activeGr);

        // Independent Color stage with exact delay alignment & click-free true bypass crossfade
        double wetCleanDelL = 0.0, wetCleanDelR = 0.0;
        wetColorBypassDelay_.process(wetL, wetR, wetCleanDelL, wetCleanDelR);

        double wetFinalL = wetCleanDelL;
        double wetFinalR = wetCleanDelR;
        if (colorMix > 1e-6)
        {
            double colL = wetL;
            double colR = wetR;
            colorStage_.processSample(colL, colR, colorP);
            wetFinalL = wetCleanDelL * (1.0 - colorMix) + colL * colorMix;
            wetFinalR = wetCleanDelR * (1.0 - colorMix) + colR * colorMix;
        }
        else
        {
            // Keep color filters running on zero/bypass only if needed, or bypass-only (0 CPU when off!)
            // Since wetColorBypassDelay_ is always aligned to latencySamples_, turning color ON
            // crossfades smoothly over 5 ms with zero latency shift.
        }

        double outL = 0.0, outR = 0.0;
        if (params.scListen && !params.bypass)
        {
            outL = detL;
            outR = detR;
        }
        else
        {
            const double parL  = dryDelL * (1.0 - mix) + wetFinalL * mix;
            const double parR  = dryDelR * (1.0 - mix) + wetFinalR * mix;
            const double procL = parL * outGain;
            const double procR = parR * outGain;
            outL = procL * (1.0 - byp) + rawDelL * byp;
            outR = procR * (1.0 - byp) + rawDelR * byp;
        }

        if (!std::isfinite(outL) || std::abs(outL) < 1e-24) outL = 0.0;
        if (!std::isfinite(outR) || std::abs(outR) < 1e-24) outR = 0.0;

        mainAudio[0][n] = static_cast<float>(outL);
        if (channels > 1)
            mainAudio[1][n] = static_cast<float>(outR);

        maxOutL    = std::max(maxOutL, std::abs(outL));
        maxOutR    = std::max(maxOutR, std::abs(outR));
        maxOutPeak = std::max(maxOutPeak, std::max(std::abs(outL), std::abs(outR)));
    }

    if (outTelemetry != nullptr)
    {
        outTelemetry->maxInputDb        = peakToDbClamped(maxInPeak);
        outTelemetry->maxOutputDb       = peakToDbClamped(maxOutPeak);
        outTelemetry->maxDetectorDb     = peakToDbClamped(maxDetPeak);
        outTelemetry->maxGrDb           = static_cast<float>(maxGr);
        outTelemetry->maxInputPeakL     = peakToDbClamped(maxInL);
        outTelemetry->maxInputPeakR     = peakToDbClamped(maxInR);
        outTelemetry->maxOutputPeakL    = peakToDbClamped(maxOutL);
        outTelemetry->maxOutputPeakR    = peakToDbClamped(maxOutR);
        outTelemetry->externalAvailable = extAvail;
        outTelemetry->usingExternal     = useExt;
    }
}

} // namespace vtt::dsp
