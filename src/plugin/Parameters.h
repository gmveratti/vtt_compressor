#pragma once

#include <juce_audio_processors/juce_audio_processors.h>
#include <memory>
#include <vector>

namespace vtt::plugin::param_ids
{
inline constexpr const char* kMode           = "mode";
inline constexpr const char* kThreshold      = "threshold";
inline constexpr const char* kRatio          = "ratio";
inline constexpr const char* kKnee           = "knee";
inline constexpr const char* kAttack         = "attack";
inline constexpr const char* kRelease        = "release";
inline constexpr const char* kInputTrim      = "input_trim";
inline constexpr const char* kOutputTrim     = "output_trim";
inline constexpr const char* kMakeup         = "makeup";
inline constexpr const char* kMix            = "mix";
inline constexpr const char* kBypass         = "bypass";

// Sidechain
inline constexpr const char* kScSource       = "sc_source";
inline constexpr const char* kScHpfOn        = "sc_hpf_on";
inline constexpr const char* kScHpfFreq      = "sc_hpf_freq";
inline constexpr const char* kScLpfOn        = "sc_lpf_on";
inline constexpr const char* kScLpfFreq      = "sc_lpf_freq";
inline constexpr const char* kScListen       = "sc_listen";

// FET mode dedicated parameters
inline constexpr const char* kFetRatio       = "fet_ratio";
inline constexpr const char* kFetAttackUs    = "fet_attack_us";
inline constexpr const char* kFetReleaseMs   = "fet_release_ms";
inline constexpr const char* kFetInput       = "fet_input";
inline constexpr const char* kFetOutput      = "fet_output";
inline constexpr const char* kFetPunch       = "fet_punch";

// Opto mode dedicated parameters
inline constexpr const char* kOptoAmount     = "opto_amount";
inline constexpr const char* kOptoTime       = "opto_time";
inline constexpr const char* kOptoLimit      = "opto_limit";

// Independent Color stage
inline constexpr const char* kColorOn        = "color_on";
inline constexpr const char* kColorType      = "color_type";
inline constexpr const char* kColorDrive     = "color_drive";
inline constexpr const char* kColorTrim      = "color_trim";
} // namespace vtt::plugin::param_ids

namespace vtt::plugin
{

inline constexpr int kStateVersion = 1;

inline juce::AudioProcessorValueTreeState::ParameterLayout createParameterLayout()
{
    std::vector<std::unique_ptr<juce::RangedAudioParameter>> params;

    // Mode: Clean (0), FET (1), Opto (2)
    params.push_back(std::make_unique<juce::AudioParameterChoice>(
        juce::ParameterID{param_ids::kMode, kStateVersion},
        "Mode",
        juce::StringArray{"Clean", "FET", "Opto"},
        0));

    // Clean core parameters
    params.push_back(std::make_unique<juce::AudioParameterFloat>(
        juce::ParameterID{param_ids::kThreshold, kStateVersion},
        "Threshold",
        juce::NormalisableRange<float>(-60.0f, 0.0f, 0.01f),
        -18.0f,
        juce::AudioParameterFloatAttributes().withLabel("dBFS")));

    params.push_back(std::make_unique<juce::AudioParameterFloat>(
        juce::ParameterID{param_ids::kRatio, kStateVersion},
        "Ratio",
        juce::NormalisableRange<float>(1.0f, 20.0f, 0.01f, 0.45f),
        3.0f,
        juce::AudioParameterFloatAttributes().withLabel(":1")));

    params.push_back(std::make_unique<juce::AudioParameterFloat>(
        juce::ParameterID{param_ids::kKnee, kStateVersion},
        "Knee",
        juce::NormalisableRange<float>(0.0f, 24.0f, 0.01f),
        6.0f,
        juce::AudioParameterFloatAttributes().withLabel("dB")));

    params.push_back(std::make_unique<juce::AudioParameterFloat>(
        juce::ParameterID{param_ids::kAttack, kStateVersion},
        "Attack",
        juce::NormalisableRange<float>(0.1f, 200.0f, 0.01f, 0.35f),
        15.0f,
        juce::AudioParameterFloatAttributes().withLabel("ms")));

    params.push_back(std::make_unique<juce::AudioParameterFloat>(
        juce::ParameterID{param_ids::kRelease, kStateVersion},
        "Release",
        juce::NormalisableRange<float>(10.0f, 2000.0f, 0.1f, 0.35f),
        120.0f,
        juce::AudioParameterFloatAttributes().withLabel("ms")));

    // Gain & Mix
    params.push_back(std::make_unique<juce::AudioParameterFloat>(
        juce::ParameterID{param_ids::kInputTrim, kStateVersion},
        "Input Trim",
        juce::NormalisableRange<float>(-24.0f, 24.0f, 0.01f),
        0.0f,
        juce::AudioParameterFloatAttributes().withLabel("dB")));

    params.push_back(std::make_unique<juce::AudioParameterFloat>(
        juce::ParameterID{param_ids::kOutputTrim, kStateVersion},
        "Output Trim",
        juce::NormalisableRange<float>(-24.0f, 24.0f, 0.01f),
        0.0f,
        juce::AudioParameterFloatAttributes().withLabel("dB")));

    params.push_back(std::make_unique<juce::AudioParameterFloat>(
        juce::ParameterID{param_ids::kMakeup, kStateVersion},
        "Makeup",
        juce::NormalisableRange<float>(-18.0f, 18.0f, 0.01f),
        0.0f,
        juce::AudioParameterFloatAttributes().withLabel("dB")));

    params.push_back(std::make_unique<juce::AudioParameterFloat>(
        juce::ParameterID{param_ids::kMix, kStateVersion},
        "Mix",
        juce::NormalisableRange<float>(0.0f, 100.0f, 0.1f),
        100.0f,
        juce::AudioParameterFloatAttributes().withLabel("%")));

    params.push_back(std::make_unique<juce::AudioParameterBool>(
        juce::ParameterID{param_ids::kBypass, kStateVersion},
        "Bypass",
        false));

    // Sidechain
    params.push_back(std::make_unique<juce::AudioParameterChoice>(
        juce::ParameterID{param_ids::kScSource, kStateVersion},
        "Sidechain Source",
        juce::StringArray{"Internal", "External"},
        0));

    params.push_back(std::make_unique<juce::AudioParameterBool>(
        juce::ParameterID{param_ids::kScHpfOn, kStateVersion},
        "SC HPF",
        false));

    params.push_back(std::make_unique<juce::AudioParameterFloat>(
        juce::ParameterID{param_ids::kScHpfFreq, kStateVersion},
        "SC HPF Freq",
        juce::NormalisableRange<float>(20.0f, 500.0f, 0.5f, 0.4f),
        80.0f,
        juce::AudioParameterFloatAttributes().withLabel("Hz")));

    params.push_back(std::make_unique<juce::AudioParameterBool>(
        juce::ParameterID{param_ids::kScLpfOn, kStateVersion},
        "SC LPF",
        false));

    params.push_back(std::make_unique<juce::AudioParameterFloat>(
        juce::ParameterID{param_ids::kScLpfFreq, kStateVersion},
        "SC LPF Freq",
        juce::NormalisableRange<float>(1000.0f, 20000.0f, 1.0f, 0.4f),
        12000.0f,
        juce::AudioParameterFloatAttributes().withLabel("Hz")));

    params.push_back(std::make_unique<juce::AudioParameterBool>(
        juce::ParameterID{param_ids::kScListen, kStateVersion},
        "SC Listen",
        false));

    // FET parameters (independent of Clean limits: attack 20-800 us, release 50-1100 ms)
    params.push_back(std::make_unique<juce::AudioParameterChoice>(
        juce::ParameterID{param_ids::kFetRatio, kStateVersion},
        "FET Ratio",
        juce::StringArray{"4:1", "8:1", "12:1", "20:1"},
        0));

    params.push_back(std::make_unique<juce::AudioParameterFloat>(
        juce::ParameterID{param_ids::kFetAttackUs, kStateVersion},
        "FET Attack",
        juce::NormalisableRange<float>(20.0f, 800.0f, 1.0f, 0.4f),
        200.0f,
        juce::AudioParameterFloatAttributes().withLabel("us")));

    params.push_back(std::make_unique<juce::AudioParameterFloat>(
        juce::ParameterID{param_ids::kFetReleaseMs, kStateVersion},
        "FET Release",
        juce::NormalisableRange<float>(50.0f, 1100.0f, 1.0f, 0.45f),
        250.0f,
        juce::AudioParameterFloatAttributes().withLabel("ms")));

    params.push_back(std::make_unique<juce::AudioParameterFloat>(
        juce::ParameterID{param_ids::kFetInput, kStateVersion},
        "FET Input",
        juce::NormalisableRange<float>(-24.0f, 36.0f, 0.01f),
        0.0f,
        juce::AudioParameterFloatAttributes().withLabel("dB")));

    params.push_back(std::make_unique<juce::AudioParameterFloat>(
        juce::ParameterID{param_ids::kFetOutput, kStateVersion},
        "FET Output",
        juce::NormalisableRange<float>(-24.0f, 24.0f, 0.01f),
        0.0f,
        juce::AudioParameterFloatAttributes().withLabel("dB")));

    params.push_back(std::make_unique<juce::AudioParameterBool>(
        juce::ParameterID{param_ids::kFetPunch, kStateVersion},
        "FET Punch",
        false));

    // Opto parameters
    params.push_back(std::make_unique<juce::AudioParameterFloat>(
        juce::ParameterID{param_ids::kOptoAmount, kStateVersion},
        "Opto Amount",
        juce::NormalisableRange<float>(0.0f, 100.0f, 0.1f),
        45.0f,
        juce::AudioParameterFloatAttributes().withLabel("%")));

    params.push_back(std::make_unique<juce::AudioParameterFloat>(
        juce::ParameterID{param_ids::kOptoTime, kStateVersion},
        "Opto Time",
        juce::NormalisableRange<float>(0.25f, 4.0f, 0.01f, 0.5f),
        1.0f,
        juce::AudioParameterFloatAttributes().withLabel("x")));

    params.push_back(std::make_unique<juce::AudioParameterBool>(
        juce::ParameterID{param_ids::kOptoLimit, kStateVersion},
        "Opto Limit",
        false));

    // Color stage
    params.push_back(std::make_unique<juce::AudioParameterBool>(
        juce::ParameterID{param_ids::kColorOn, kStateVersion},
        "Color",
        false));

    params.push_back(std::make_unique<juce::AudioParameterChoice>(
        juce::ParameterID{param_ids::kColorType, kStateVersion},
        "Color Topology",
        juce::StringArray{"Symmetric", "Asymmetric"},
        0));

    params.push_back(std::make_unique<juce::AudioParameterFloat>(
        juce::ParameterID{param_ids::kColorDrive, kStateVersion},
        "Color Drive",
        juce::NormalisableRange<float>(0.0f, 100.0f, 0.1f),
        25.0f,
        juce::AudioParameterFloatAttributes().withLabel("%")));

    params.push_back(std::make_unique<juce::AudioParameterFloat>(
        juce::ParameterID{param_ids::kColorTrim, kStateVersion},
        "Color Trim",
        juce::NormalisableRange<float>(-12.0f, 12.0f, 0.01f),
        0.0f,
        juce::AudioParameterFloatAttributes().withLabel("dB")));

    return {params.begin(), params.end()};
}

} // namespace vtt::plugin
