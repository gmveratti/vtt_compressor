#include "plugin/PluginProcessor.h"
#include "plugin/PluginEditor.h"

namespace vtt::plugin
{

VttCompAudioProcessor::VttCompAudioProcessor()
    : AudioProcessor(BusesProperties()
                         .withInput("Input", juce::AudioChannelSet::stereo(), true)
                         .withOutput("Output", juce::AudioChannelSet::stereo(), true)
                         .withInput("Sidechain", juce::AudioChannelSet::stereo(), false)),
      apvts_(*this, nullptr, "VTT_COMP_PARAMS", createParameterLayout())
{
    pMode_       = apvts_.getRawParameterValue(param_ids::kMode);
    pThreshold_  = apvts_.getRawParameterValue(param_ids::kThreshold);
    pRatio_      = apvts_.getRawParameterValue(param_ids::kRatio);
    pKnee_       = apvts_.getRawParameterValue(param_ids::kKnee);
    pAttack_     = apvts_.getRawParameterValue(param_ids::kAttack);
    pRelease_    = apvts_.getRawParameterValue(param_ids::kRelease);
    pInputTrim_  = apvts_.getRawParameterValue(param_ids::kInputTrim);
    pOutputTrim_ = apvts_.getRawParameterValue(param_ids::kOutputTrim);
    pMakeup_     = apvts_.getRawParameterValue(param_ids::kMakeup);
    pMix_        = apvts_.getRawParameterValue(param_ids::kMix);
    pBypass_     = apvts_.getRawParameterValue(param_ids::kBypass);

    pScSource_   = apvts_.getRawParameterValue(param_ids::kScSource);
    pScHpfOn_    = apvts_.getRawParameterValue(param_ids::kScHpfOn);
    pScHpfFreq_  = apvts_.getRawParameterValue(param_ids::kScHpfFreq);
    pScLpfOn_    = apvts_.getRawParameterValue(param_ids::kScLpfOn);
    pScLpfFreq_  = apvts_.getRawParameterValue(param_ids::kScLpfFreq);
    pScListen_   = apvts_.getRawParameterValue(param_ids::kScListen);

    pFetRatio_   = apvts_.getRawParameterValue(param_ids::kFetRatio);
    pFetAttack_  = apvts_.getRawParameterValue(param_ids::kFetAttackUs);
    pFetRelease_ = apvts_.getRawParameterValue(param_ids::kFetReleaseMs);
    pFetInput_   = apvts_.getRawParameterValue(param_ids::kFetInput);
    pFetOutput_  = apvts_.getRawParameterValue(param_ids::kFetOutput);
    pFetPunch_   = apvts_.getRawParameterValue(param_ids::kFetPunch);

    pOptoAmount_ = apvts_.getRawParameterValue(param_ids::kOptoAmount);
    pOptoTime_   = apvts_.getRawParameterValue(param_ids::kOptoTime);
    pOptoLimit_  = apvts_.getRawParameterValue(param_ids::kOptoLimit);

    pColorOn_    = apvts_.getRawParameterValue(param_ids::kColorOn);
    pColorType_  = apvts_.getRawParameterValue(param_ids::kColorType);
    pColorDrive_ = apvts_.getRawParameterValue(param_ids::kColorDrive);
    pColorTrim_  = apvts_.getRawParameterValue(param_ids::kColorTrim);

    slotAState_ = apvts_.copyState();
    slotBState_ = apvts_.copyState();
}

void VttCompAudioProcessor::prepareToPlay(double sampleRate, int samplesPerBlock)
{
    currentSampleRate_        = std::max(1000.0, sampleRate);
    telemetrySamplesPerFrame_ = std::max(1, static_cast<int>(std::round(currentSampleRate_ / 120.0)));
    telemetrySampleCounter_   = 0;
    accumFrame_               = TelemetryFrame{};
    telemetryFifo_.reset();

    const int mainCh = std::max(1, getTotalNumOutputChannels());
    engine_.prepare(currentSampleRate_, std::max(1, samplesPerBlock), mainCh);
    setLatencySamples(engine_.getLatencySamples());
    liveTelemetry_.reportedLatencySamples.store(engine_.getLatencySamples(), std::memory_order_relaxed);
}

void VttCompAudioProcessor::releaseResources()
{
    engine_.reset();
}

bool VttCompAudioProcessor::isBusesLayoutSupported(const BusesLayout& layouts) const
{
    const auto mainIn  = layouts.getMainInputChannelSet();
    const auto mainOut = layouts.getMainOutputChannelSet();

    if (mainIn != juce::AudioChannelSet::mono() && mainIn != juce::AudioChannelSet::stereo())
        return false;
    if (mainOut != mainIn)
        return false;

    if (layouts.inputBuses.size() > 1)
    {
        const auto sc = layouts.getChannelSet(true, 1);
        if (!sc.isDisabled() && sc != juce::AudioChannelSet::mono() && sc != juce::AudioChannelSet::stereo())
            return false;
    }
    return true;
}

vtt::dsp::EngineParams VttCompAudioProcessor::readEngineParamsFromApvts() const noexcept
{
    vtt::dsp::EngineParams p;
    p.mode         = static_cast<vtt::dsp::CompressorMode>(static_cast<int>(std::lround(pMode_->load(std::memory_order_relaxed))));
    p.thresholdDb  = pThreshold_->load(std::memory_order_relaxed);
    p.ratio        = pRatio_->load(std::memory_order_relaxed);
    p.kneeDb       = pKnee_->load(std::memory_order_relaxed);
    p.attackMs     = pAttack_->load(std::memory_order_relaxed);
    p.releaseMs    = pRelease_->load(std::memory_order_relaxed);
    p.inputTrimDb  = pInputTrim_->load(std::memory_order_relaxed);
    p.outputTrimDb = pOutputTrim_->load(std::memory_order_relaxed);
    p.makeupDb     = pMakeup_->load(std::memory_order_relaxed);
    p.mixPct       = pMix_->load(std::memory_order_relaxed);
    p.bypass       = pBypass_->load(std::memory_order_relaxed) >= 0.5f;

    p.scSource     = (pScSource_->load(std::memory_order_relaxed) >= 0.5f)
                         ? vtt::dsp::SidechainSource::External
                         : vtt::dsp::SidechainSource::Internal;
    p.scHpfOn      = pScHpfOn_->load(std::memory_order_relaxed) >= 0.5f;
    p.scHpfFreqHz  = pScHpfFreq_->load(std::memory_order_relaxed);
    p.scLpfOn      = pScLpfOn_->load(std::memory_order_relaxed) >= 0.5f;
    p.scLpfFreqHz  = pScLpfFreq_->load(std::memory_order_relaxed);
    p.scListen     = pScListen_->load(std::memory_order_relaxed) >= 0.5f;

    p.fetRatioIndex = static_cast<int>(std::lround(pFetRatio_->load(std::memory_order_relaxed)));
    p.fetAttackUs   = pFetAttack_->load(std::memory_order_relaxed);
    p.fetReleaseMs  = pFetRelease_->load(std::memory_order_relaxed);
    p.fetInputDb    = pFetInput_->load(std::memory_order_relaxed);
    p.fetOutputDb   = pFetOutput_->load(std::memory_order_relaxed);
    p.fetPunch      = pFetPunch_->load(std::memory_order_relaxed) >= 0.5f;

    p.optoAmountPct = pOptoAmount_->load(std::memory_order_relaxed);
    p.optoTimeScale = pOptoTime_->load(std::memory_order_relaxed);
    p.optoLimit     = pOptoLimit_->load(std::memory_order_relaxed) >= 0.5f;

    p.colorOn       = pColorOn_->load(std::memory_order_relaxed) >= 0.5f;
    p.colorType     = (pColorType_->load(std::memory_order_relaxed) >= 0.5f)
                          ? vtt::dsp::ColorTopology::Asymmetric
                          : vtt::dsp::ColorTopology::Symmetric;
    p.colorDrivePct = pColorDrive_->load(std::memory_order_relaxed);
    p.colorTrimDb   = pColorTrim_->load(std::memory_order_relaxed);
    return p;
}

void VttCompAudioProcessor::processBlock(juce::AudioBuffer<float>& buffer, juce::MidiBuffer&)
{
    juce::ScopedNoDenormals noDenormals;

    const int numSamples = buffer.getNumSamples();
    if (numSamples <= 0)
        return;

    auto mainBus = getBusBuffer(buffer, true, 0);
    const int mainCh = mainBus.getNumChannels();
    if (mainCh <= 0)
        return;

    bool extConnected = false;
    int scCh = 0;
    const float* scPtrs[2] = {nullptr, nullptr};

    if (getBusCount(true) > 1)
    {
        if (const auto* scBus = getBus(true, 1))
        {
            if (scBus->isEnabled())
            {
                auto scBuf = getBusBuffer(buffer, true, 1);
                scCh = scBuf.getNumChannels();
                if (scCh > 0)
                {
                    extConnected = true;
                    scPtrs[0] = scBuf.getReadPointer(0);
                    scPtrs[1] = (scCh > 1) ? scBuf.getReadPointer(1) : scPtrs[0];
                }
            }
        }
    }

    float* mainPtrs[2] = {
        mainBus.getWritePointer(0),
        (mainCh > 1) ? mainBus.getWritePointer(1) : nullptr
    };

    const auto params = readEngineParamsFromApvts();

    // Process in sub-chunks aligned to telemetry frame granularity (~120 Hz)
    // to preserve transients in the scrolling history graph even for large host buffers (e.g. 1024+).
    int offset = 0;
    while (offset < numSamples)
    {
        const int remainForFrame = std::max(1, telemetrySamplesPerFrame_ - telemetrySampleCounter_);
        const int chunk          = std::min(numSamples - offset, remainForFrame);

        float* chunkMain[2] = {
            mainPtrs[0] + offset,
            (mainCh > 1) ? (mainPtrs[1] + offset) : nullptr
        };
        const float* chunkSc[2] = {
            extConnected ? (scPtrs[0] + offset) : nullptr,
            extConnected ? (scPtrs[1] + offset) : nullptr
        };

        vtt::dsp::BlockTelemetry bt{};
        engine_.process(chunkMain, mainCh, extConnected ? chunkSc : nullptr, scCh, extConnected, chunk, params, &bt);
        pushTelemetryFromBlock(bt, chunk);

        offset += chunk;
    }
}

void VttCompAudioProcessor::pushTelemetryFromBlock(const vtt::dsp::BlockTelemetry& bt, int numSamples) noexcept
{
    if (telemetrySampleCounter_ == 0)
    {
        accumFrame_.inputDb       = bt.maxInputDb;
        accumFrame_.outputDb      = bt.maxOutputDb;
        accumFrame_.detectorDb    = bt.maxDetectorDb;
        accumFrame_.gainReduction = bt.maxGrDb;
        accumFrame_.inputPeakL    = bt.maxInputPeakL;
        accumFrame_.inputPeakR    = bt.maxInputPeakR;
        accumFrame_.outputPeakL   = bt.maxOutputPeakL;
        accumFrame_.outputPeakR   = bt.maxOutputPeakR;
    }
    else
    {
        accumFrame_.inputDb       = std::max(accumFrame_.inputDb, bt.maxInputDb);
        accumFrame_.outputDb      = std::max(accumFrame_.outputDb, bt.maxOutputDb);
        accumFrame_.detectorDb    = std::max(accumFrame_.detectorDb, bt.maxDetectorDb);
        accumFrame_.gainReduction = std::max(accumFrame_.gainReduction, bt.maxGrDb);
        accumFrame_.inputPeakL    = std::max(accumFrame_.inputPeakL, bt.maxInputPeakL);
        accumFrame_.inputPeakR    = std::max(accumFrame_.inputPeakR, bt.maxInputPeakR);
        accumFrame_.outputPeakL   = std::max(accumFrame_.outputPeakL, bt.maxOutputPeakL);
        accumFrame_.outputPeakR   = std::max(accumFrame_.outputPeakR, bt.maxOutputPeakR);
    }

    telemetrySampleCounter_ += numSamples;
    if (telemetrySampleCounter_ >= telemetrySamplesPerFrame_)
    {
        telemetryFifo_.push(accumFrame_);
        liveTelemetry_.inputDbL.store(accumFrame_.inputPeakL, std::memory_order_relaxed);
        liveTelemetry_.inputDbR.store(accumFrame_.inputPeakR, std::memory_order_relaxed);
        liveTelemetry_.outputDbL.store(accumFrame_.outputPeakL, std::memory_order_relaxed);
        liveTelemetry_.outputDbR.store(accumFrame_.outputPeakR, std::memory_order_relaxed);
        liveTelemetry_.detectorDb.store(accumFrame_.detectorDb, std::memory_order_relaxed);
        liveTelemetry_.grDb.store(accumFrame_.gainReduction, std::memory_order_relaxed);
        liveTelemetry_.externalBusAvailable.store(bt.externalAvailable, std::memory_order_relaxed);
        liveTelemetry_.usingExternalSidechain.store(bt.usingExternal, std::memory_order_relaxed);

        telemetrySampleCounter_ = 0;
    }
}

void VttCompAudioProcessor::setCurrentProgram(int index)
{
    if (index < 0 || index >= static_cast<int>(kFactoryPresets.size()))
        return;
    currentPresetIndex_ = index;
    applyPresetToApvts(apvts_, kFactoryPresets[static_cast<size_t>(index)]);
}

const juce::String VttCompAudioProcessor::getProgramName(int index)
{
    if (index < 0 || index >= static_cast<int>(kFactoryPresets.size()))
        return {};
    return kFactoryPresets[static_cast<size_t>(index)].name;
}

void VttCompAudioProcessor::setActiveSlot(bool useB)
{
    if (activeSlotB_ == useB)
        return;

    if (activeSlotB_)
        slotBState_ = apvts_.copyState();
    else
        slotAState_ = apvts_.copyState();

    activeSlotB_ = useB;
    const auto& target = activeSlotB_ ? slotBState_ : slotAState_;
    if (target.isValid())
        apvts_.replaceState(target.createCopy());
}

void VttCompAudioProcessor::copyAToB()
{
    if (!activeSlotB_)
        slotAState_ = apvts_.copyState();

    slotBState_ = slotAState_.createCopy();
    if (activeSlotB_)
        apvts_.replaceState(slotBState_.createCopy());
}

juce::AudioProcessorParameter* VttCompAudioProcessor::getBypassParameter() const
{
    return apvts_.getParameter(param_ids::kBypass);
}

void VttCompAudioProcessor::getStateInformation(juce::MemoryBlock& destData)
{
    if (activeSlotB_)
        slotBState_ = apvts_.copyState();
    else
        slotAState_ = apvts_.copyState();

    juce::ValueTree root("VTT_COMP_STATE");
    root.setProperty("stateVersion", kStateVersion, nullptr);
    root.setProperty("presetIndex", currentPresetIndex_, nullptr);
    root.setProperty("activeSlotB", activeSlotB_, nullptr);

    auto activeCopy = apvts_.copyState();
    root.appendChild(activeCopy, nullptr);

    juce::ValueTree abNode("AB_SLOTS");
    auto aWrap = juce::ValueTree("SLOT_A");
    aWrap.appendChild(slotAState_.createCopy(), nullptr);
    auto bWrap = juce::ValueTree("SLOT_B");
    bWrap.appendChild(slotBState_.createCopy(), nullptr);
    abNode.appendChild(aWrap, nullptr);
    abNode.appendChild(bWrap, nullptr);
    root.appendChild(abNode, nullptr);

    if (auto xml = root.createXml())
        copyXmlToBinary(*xml, destData);
}

void VttCompAudioProcessor::setStateInformation(const void* data, int sizeInBytes)
{
    auto xml = getXmlFromBinary(data, sizeInBytes);
    if (!xml)
        return;

    auto root = juce::ValueTree::fromXml(*xml);
    if (!root.isValid() || !root.hasType("VTT_COMP_STATE"))
        return;

    const int ver = root.getProperty("stateVersion", 0);
    if (ver <= 0)
        return;

    currentPresetIndex_ = static_cast<int>(root.getProperty("presetIndex", 0));
    activeSlotB_        = static_cast<bool>(root.getProperty("activeSlotB", false));

    auto paramsTree = root.getChildWithName(apvts_.state.getType());
    if (paramsTree.isValid())
        apvts_.replaceState(paramsTree.createCopy());

    if (auto abNode = root.getChildWithName("AB_SLOTS"); abNode.isValid())
    {
        if (auto aWrap = abNode.getChildWithName("SLOT_A"); aWrap.isValid() && aWrap.getNumChildren() > 0)
            slotAState_ = aWrap.getChild(0).createCopy();
        if (auto bWrap = abNode.getChildWithName("SLOT_B"); bWrap.isValid() && bWrap.getNumChildren() > 0)
            slotBState_ = bWrap.getChild(0).createCopy();
    }
}

juce::AudioProcessorEditor* VttCompAudioProcessor::createEditor()
{
    return new VttCompAudioProcessorEditor(*this);
}

} // namespace vtt::plugin

juce::AudioProcessor* JUCE_CALLTYPE createPluginFilter()
{
    return new vtt::plugin::VttCompAudioProcessor();
}
