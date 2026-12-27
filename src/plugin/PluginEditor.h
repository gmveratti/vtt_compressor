#pragma once

#include "plugin/PluginProcessor.h"
#include "ui/HistoryGraphComponent.h"
#include "ui/MetersComponent.h"
#include "ui/RotaryKnob.h"
#include "ui/TransferCurveComponent.h"
#include "ui/VttLookAndFeel.h"

#include <juce_audio_processors/juce_audio_processors.h>
#include <juce_gui_basics/juce_gui_basics.h>
#include <memory>

namespace vtt::plugin
{

class VttCompAudioProcessorEditor final : public juce::AudioProcessorEditor,
                                          private juce::Timer
{
public:
    explicit VttCompAudioProcessorEditor(VttCompAudioProcessor& processor);
    ~VttCompAudioProcessorEditor() override;

    void paint(juce::Graphics& g) override;
    void resized() override;

    // Helpers for automated UI testing & screenshot generation
    void setSidechainPanelExpanded(bool expanded);
    void pumpTelemetryNow() { timerCallback(); }
    [[nodiscard]] bool isSidechainPanelExpanded() const noexcept { return sidechainExpanded_; }
    [[nodiscard]] vtt::ui::TransferCurveComponent& getTransferCurve() noexcept { return transferCurve_; }
    [[nodiscard]] vtt::ui::HistoryGraphComponent& getHistoryGraph() noexcept { return historyGraph_; }

private:
    void timerCallback() override;
    void refreshModeVisibility();
    void updateSidechainStatusLabel();
    void updateAbButtonStates();

    VttCompAudioProcessor& processor_;
    vtt::ui::VttLookAndFeel lnf_;

    // Top bar controls
    juce::TextButton modeCleanBtn_{"CLEAN"};
    juce::TextButton modeFetBtn_{"FET"};
    juce::TextButton modeOptoBtn_{"OPTO"};

    juce::ComboBox presetBox_;
    juce::TextButton btnSlotA_{"A"};
    juce::TextButton btnSlotB_{"B"};
    juce::TextButton btnCopyAB_{"A->B"};
    juce::TextButton btnBypass_{"BYPASS"};
    std::unique_ptr<juce::AudioProcessorValueTreeState::ButtonAttachment> bypassAttach_;

    // Main visualization area
    vtt::ui::TransferCurveComponent transferCurve_;
    vtt::ui::HistoryGraphComponent historyGraph_;
    vtt::ui::MetersComponent meters_;

    // Bottom Clean knobs
    std::unique_ptr<vtt::ui::RotaryKnob> knThreshold_;
    std::unique_ptr<vtt::ui::RotaryKnob> knRatio_;
    std::unique_ptr<vtt::ui::RotaryKnob> knKnee_;
    std::unique_ptr<vtt::ui::RotaryKnob> knAttack_;
    std::unique_ptr<vtt::ui::RotaryKnob> knRelease_;

    // FET mode knobs & controls
    juce::ComboBox fetRatioBox_;
    std::unique_ptr<juce::AudioProcessorValueTreeState::ComboBoxAttachment> fetRatioAttach_;
    juce::Label fetRatioLabel_;
    std::unique_ptr<vtt::ui::RotaryKnob> knFetAttack_;
    std::unique_ptr<vtt::ui::RotaryKnob> knFetRelease_;
    std::unique_ptr<vtt::ui::RotaryKnob> knFetInput_;
    std::unique_ptr<vtt::ui::RotaryKnob> knFetOutput_;
    juce::TextButton btnFetPunch_{"PUNCH"};
    std::unique_ptr<juce::AudioProcessorValueTreeState::ButtonAttachment> fetPunchAttach_;

    // Opto mode knobs & controls
    std::unique_ptr<vtt::ui::RotaryKnob> knOptoAmount_;
    std::unique_ptr<vtt::ui::RotaryKnob> knOptoTime_;
    juce::TextButton btnOptoLimit_{"LIMIT"};
    std::unique_ptr<juce::AudioProcessorValueTreeState::ButtonAttachment> optoLimitAttach_;

    // Always-present output & parallel knobs
    std::unique_ptr<vtt::ui::RotaryKnob> knInputTrim_;
    std::unique_ptr<vtt::ui::RotaryKnob> knMakeup_;
    std::unique_ptr<vtt::ui::RotaryKnob> knMix_;
    std::unique_ptr<vtt::ui::RotaryKnob> knOutputTrim_;

    // Color stage compact controls
    juce::TextButton btnColorOn_{"COLOR"};
    std::unique_ptr<juce::AudioProcessorValueTreeState::ButtonAttachment> colorOnAttach_;
    juce::ComboBox colorTypeBox_;
    std::unique_ptr<juce::AudioProcessorValueTreeState::ComboBoxAttachment> colorTypeAttach_;
    std::unique_ptr<vtt::ui::RotaryKnob> knColorDrive_;
    std::unique_ptr<vtt::ui::RotaryKnob> knColorTrim_;

    // Expandable Sidechain panel
    juce::TextButton btnSidechainToggle_{"SIDECHAIN"};
    bool sidechainExpanded_ = false;
    juce::Label scEffectiveStatus_;
    juce::ComboBox scSourceBox_;
    std::unique_ptr<juce::AudioProcessorValueTreeState::ComboBoxAttachment> scSourceAttach_;
    juce::TextButton btnScHpf_{"HPF"};
    std::unique_ptr<juce::AudioProcessorValueTreeState::ButtonAttachment> scHpfAttach_;
    std::unique_ptr<vtt::ui::RotaryKnob> knScHpfFreq_;
    juce::TextButton btnScLpf_{"LPF"};
    std::unique_ptr<juce::AudioProcessorValueTreeState::ButtonAttachment> scLpfAttach_;
    std::unique_ptr<vtt::ui::RotaryKnob> knScLpfFreq_;
    juce::TextButton btnScListen_{"AUDITION"};
    std::unique_ptr<juce::AudioProcessorValueTreeState::ButtonAttachment> scListenAttach_;

    int lastMode_ = -1;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR(VttCompAudioProcessorEditor)
};

} // namespace vtt::plugin
