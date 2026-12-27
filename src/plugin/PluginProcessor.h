#pragma once

#include "dsp/VttCompEngine.h"
#include "plugin/Parameters.h"
#include "plugin/Presets.h"
#include "plugin/Telemetry.h"

#include <juce_audio_processors/juce_audio_processors.h>
#include <array>
#include <atomic>

namespace vtt::plugin
{

class VttCompAudioProcessor final : public juce::AudioProcessor
{
public:
    VttCompAudioProcessor();
    ~VttCompAudioProcessor() override = default;

    void prepareToPlay(double sampleRate, int samplesPerBlock) override;
    void releaseResources() override;

    bool isBusesLayoutSupported(const BusesLayout& layouts) const override;

    void processBlock(juce::AudioBuffer<float>&, juce::MidiBuffer&) override;
    using AudioProcessor::processBlock;

    juce::AudioProcessorEditor* createEditor() override;
    bool hasEditor() const override { return true; }

    const juce::String getName() const override { return "VTT COMP"; }

    bool acceptsMidi() const override { return false; }
    bool producesMidi() const override { return false; }
    bool isMidiEffect() const override { return false; }
    double getTailLengthSeconds() const override { return 0.0; }

    int getNumPrograms() override { return static_cast<int>(kFactoryPresets.size()); }
    int getCurrentProgram() override { return currentPresetIndex_; }
    void setCurrentProgram(int index) override;
    const juce::String getProgramName(int index) override;
    void changeProgramName(int, const juce::String&) override {}

    void getStateInformation(juce::MemoryBlock& destData) override;
    void setStateInformation(const void* data, int sizeInBytes) override;

    juce::AudioProcessorParameter* getBypassParameter() const override;

    juce::AudioProcessorValueTreeState& getApvts() noexcept { return apvts_; }
    const juce::AudioProcessorValueTreeState& getApvts() const noexcept { return apvts_; }

    TelemetryFifo<2048>& getTelemetryFifo() noexcept { return telemetryFifo_; }
    const LiveTelemetryState& getLiveTelemetry() const noexcept { return liveTelemetry_; }

    // A/B state switching
    void setActiveSlot(bool useB);
    void copyAToB();
    bool isSlotBActive() const noexcept { return activeSlotB_; }

    vtt::dsp::EngineParams readEngineParamsFromApvts() const noexcept;

private:
    void pushTelemetryFromBlock(const vtt::dsp::BlockTelemetry& bt, int numSamples) noexcept;

    juce::AudioProcessorValueTreeState apvts_;
    vtt::dsp::VttCompEngine engine_;

    // Cached raw parameter pointers for lock-free audio thread reads
    std::atomic<float>* pMode_        = nullptr;
    std::atomic<float>* pThreshold_   = nullptr;
    std::atomic<float>* pRatio_       = nullptr;
    std::atomic<float>* pKnee_        = nullptr;
    std::atomic<float>* pAttack_      = nullptr;
    std::atomic<float>* pRelease_     = nullptr;
    std::atomic<float>* pInputTrim_   = nullptr;
    std::atomic<float>* pOutputTrim_  = nullptr;
    std::atomic<float>* pMakeup_      = nullptr;
    std::atomic<float>* pMix_         = nullptr;
    std::atomic<float>* pBypass_      = nullptr;

    std::atomic<float>* pScSource_    = nullptr;
    std::atomic<float>* pScHpfOn_     = nullptr;
    std::atomic<float>* pScHpfFreq_   = nullptr;
    std::atomic<float>* pScLpfOn_     = nullptr;
    std::atomic<float>* pScLpfFreq_   = nullptr;
    std::atomic<float>* pScListen_    = nullptr;

    std::atomic<float>* pFetRatio_    = nullptr;
    std::atomic<float>* pFetAttack_   = nullptr;
    std::atomic<float>* pFetRelease_  = nullptr;
    std::atomic<float>* pFetInput_    = nullptr;
    std::atomic<float>* pFetOutput_   = nullptr;
    std::atomic<float>* pFetPunch_    = nullptr;

    std::atomic<float>* pOptoAmount_  = nullptr;
    std::atomic<float>* pOptoTime_    = nullptr;
    std::atomic<float>* pOptoLimit_   = nullptr;

    std::atomic<float>* pColorOn_     = nullptr;
    std::atomic<float>* pColorType_   = nullptr;
    std::atomic<float>* pColorDrive_  = nullptr;
    std::atomic<float>* pColorTrim_   = nullptr;

    TelemetryFifo<2048> telemetryFifo_;
    LiveTelemetryState liveTelemetry_;

    // Telemetry accumulation state (audio thread only)
    double currentSampleRate_     = 48000.0;
    int telemetrySamplesPerFrame_ = 400; // ~120 Hz at 48 kHz
    int telemetrySampleCounter_   = 0;
    TelemetryFrame accumFrame_{};

    // A/B and preset state (message thread)
    int currentPresetIndex_ = 0;
    bool activeSlotB_       = false;
    juce::ValueTree slotAState_;
    juce::ValueTree slotBState_;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR(VttCompAudioProcessor)
};

} // namespace vtt::plugin
