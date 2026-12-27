#include "plugin/PluginEditor.h"

namespace vtt::plugin
{

VttCompAudioProcessorEditor::VttCompAudioProcessorEditor(VttCompAudioProcessor& p)
    : AudioProcessorEditor(&p),
      processor_(p),
      transferCurve_(p.getApvts())
{
    setLookAndFeel(&lnf_);

    auto& apvts = processor_.getApvts();

    // Mode buttons
    auto setupModeBtn = [&](juce::TextButton& btn, int modeIdx) {
        btn.setClickingTogglesState(false);
        btn.onClick = [this, modeIdx]() {
            if (auto* param = processor_.getApvts().getParameter(param_ids::kMode))
            {
                param->beginChangeGesture();
                param->setValueNotifyingHost(param->convertTo0to1(static_cast<float>(modeIdx)));
                param->endChangeGesture();
            }
            refreshModeVisibility();
        };
        addAndMakeVisible(btn);
    };
    setupModeBtn(modeCleanBtn_, 0);
    setupModeBtn(modeFetBtn_, 1);
    setupModeBtn(modeOptoBtn_, 2);

    // Presets
    for (int i = 0; i < static_cast<int>(kFactoryPresets.size()); ++i)
        presetBox_.addItem(kFactoryPresets[static_cast<size_t>(i)].name, i + 1);
    presetBox_.setSelectedId(processor_.getCurrentProgram() + 1, juce::dontSendNotification);
    presetBox_.onChange = [this]() {
        const int idx = presetBox_.getSelectedId() - 1;
        if (idx >= 0)
            processor_.setCurrentProgram(idx);
        refreshModeVisibility();
    };
    addAndMakeVisible(presetBox_);

    // A/B & Copy A->B
    btnSlotA_.onClick = [this]() { processor_.setActiveSlot(false); updateAbButtonStates(); refreshModeVisibility(); };
    btnSlotB_.onClick = [this]() { processor_.setActiveSlot(true); updateAbButtonStates(); refreshModeVisibility(); };
    btnCopyAB_.onClick = [this]() { processor_.copyAToB(); updateAbButtonStates(); };
    addAndMakeVisible(btnSlotA_);
    addAndMakeVisible(btnSlotB_);
    addAndMakeVisible(btnCopyAB_);
    updateAbButtonStates();

    // Bypass
    btnBypass_.setClickingTogglesState(true);
    btnBypass_.setColour(juce::TextButton::buttonOnColourId, vtt::ui::palette::kWarn);
    bypassAttach_ = std::make_unique<juce::AudioProcessorValueTreeState::ButtonAttachment>(apvts, param_ids::kBypass, btnBypass_);
    addAndMakeVisible(btnBypass_);

    // Main graphs & meters
    addAndMakeVisible(transferCurve_);
    addAndMakeVisible(historyGraph_);
    addAndMakeVisible(meters_);

    // Clean knobs
    knThreshold_ = std::make_unique<vtt::ui::RotaryKnob>(apvts, param_ids::kThreshold, "THRESHOLD", "dB", vtt::ui::palette::kSlate, 1);
    knRatio_     = std::make_unique<vtt::ui::RotaryKnob>(apvts, param_ids::kRatio, "RATIO", ":1", vtt::ui::palette::kCopper, 1);
    knKnee_      = std::make_unique<vtt::ui::RotaryKnob>(apvts, param_ids::kKnee, "KNEE", "dB", vtt::ui::palette::kSlate, 1);
    knAttack_    = std::make_unique<vtt::ui::RotaryKnob>(apvts, param_ids::kAttack, "ATTACK", "ms", vtt::ui::palette::kCopper, 1);
    knRelease_   = std::make_unique<vtt::ui::RotaryKnob>(apvts, param_ids::kRelease, "RELEASE", "ms", vtt::ui::palette::kCopper, 0);

    addAndMakeVisible(*knThreshold_);
    addAndMakeVisible(*knRatio_);
    addAndMakeVisible(*knKnee_);
    addAndMakeVisible(*knAttack_);
    addAndMakeVisible(*knRelease_);

    // FET controls
    fetRatioLabel_.setText("RATIO", juce::dontSendNotification);
    fetRatioLabel_.setJustificationType(juce::Justification::centred);
    fetRatioLabel_.setColour(juce::Label::textColourId, vtt::ui::palette::kIvoryDim);
    fetRatioLabel_.setFont(juce::Font(juce::FontOptions(11.0f, juce::Font::bold)));
    addChildComponent(fetRatioLabel_);

    fetRatioBox_.addItemList({"4:1", "8:1", "12:1", "20:1"}, 1);
    fetRatioAttach_ = std::make_unique<juce::AudioProcessorValueTreeState::ComboBoxAttachment>(apvts, param_ids::kFetRatio, fetRatioBox_);
    addChildComponent(fetRatioBox_);

    knFetAttack_  = std::make_unique<vtt::ui::RotaryKnob>(apvts, param_ids::kFetAttackUs, "ATTACK", "us", vtt::ui::palette::kCopper, 0);
    knFetRelease_ = std::make_unique<vtt::ui::RotaryKnob>(apvts, param_ids::kFetReleaseMs, "RELEASE", "ms", vtt::ui::palette::kCopper, 0);
    knFetInput_   = std::make_unique<vtt::ui::RotaryKnob>(apvts, param_ids::kFetInput, "INPUT", "dB", vtt::ui::palette::kSlate, 1);
    knFetOutput_  = std::make_unique<vtt::ui::RotaryKnob>(apvts, param_ids::kFetOutput, "OUTPUT", "dB", vtt::ui::palette::kIvory, 1);

    btnFetPunch_.setClickingTogglesState(true);
    btnFetPunch_.setColour(juce::TextButton::buttonOnColourId, vtt::ui::palette::kCopper);
    fetPunchAttach_ = std::make_unique<juce::AudioProcessorValueTreeState::ButtonAttachment>(apvts, param_ids::kFetPunch, btnFetPunch_);

    addChildComponent(*knFetAttack_);
    addChildComponent(*knFetRelease_);
    addChildComponent(*knFetInput_);
    addChildComponent(*knFetOutput_);
    addChildComponent(btnFetPunch_);

    // Opto controls
    knOptoAmount_ = std::make_unique<vtt::ui::RotaryKnob>(apvts, param_ids::kOptoAmount, "AMOUNT", "%", vtt::ui::palette::kCopper, 1);
    knOptoTime_   = std::make_unique<vtt::ui::RotaryKnob>(apvts, param_ids::kOptoTime, "TIME", "x", vtt::ui::palette::kSlate, 2);
    btnOptoLimit_.setClickingTogglesState(true);
    btnOptoLimit_.setColour(juce::TextButton::buttonOnColourId, vtt::ui::palette::kCopper);
    optoLimitAttach_ = std::make_unique<juce::AudioProcessorValueTreeState::ButtonAttachment>(apvts, param_ids::kOptoLimit, btnOptoLimit_);

    addChildComponent(*knOptoAmount_);
    addChildComponent(*knOptoTime_);
    addChildComponent(btnOptoLimit_);

    // Common Gain & Mix knobs
    knInputTrim_  = std::make_unique<vtt::ui::RotaryKnob>(apvts, param_ids::kInputTrim, "IN TRIM", "dB", vtt::ui::palette::kSlate, 1);
    knMakeup_     = std::make_unique<vtt::ui::RotaryKnob>(apvts, param_ids::kMakeup, "MAKEUP", "dB", vtt::ui::palette::kIvory, 1);
    knMix_        = std::make_unique<vtt::ui::RotaryKnob>(apvts, param_ids::kMix, "MIX", "%", vtt::ui::palette::kIvory, 0);
    knOutputTrim_ = std::make_unique<vtt::ui::RotaryKnob>(apvts, param_ids::kOutputTrim, "OUT TRIM", "dB", vtt::ui::palette::kIvory, 1);

    addAndMakeVisible(*knInputTrim_);
    addAndMakeVisible(*knMakeup_);
    addAndMakeVisible(*knMix_);
    addAndMakeVisible(*knOutputTrim_);

    // Color stage controls
    btnColorOn_.setClickingTogglesState(true);
    btnColorOn_.setColour(juce::TextButton::buttonOnColourId, vtt::ui::palette::kCopper);
    colorOnAttach_ = std::make_unique<juce::AudioProcessorValueTreeState::ButtonAttachment>(apvts, param_ids::kColorOn, btnColorOn_);
    addAndMakeVisible(btnColorOn_);

    colorTypeBox_.addItemList({"Sym", "Asym"}, 1);
    colorTypeAttach_ = std::make_unique<juce::AudioProcessorValueTreeState::ComboBoxAttachment>(apvts, param_ids::kColorType, colorTypeBox_);
    addAndMakeVisible(colorTypeBox_);

    knColorDrive_ = std::make_unique<vtt::ui::RotaryKnob>(apvts, param_ids::kColorDrive, "DRIVE", "%", vtt::ui::palette::kCopper, 0);
    knColorTrim_  = std::make_unique<vtt::ui::RotaryKnob>(apvts, param_ids::kColorTrim, "TRIM", "dB", vtt::ui::palette::kIvoryDim, 1);
    addAndMakeVisible(*knColorDrive_);
    addAndMakeVisible(*knColorTrim_);

    // Expandable Sidechain panel
    btnSidechainToggle_.setClickingTogglesState(true);
    btnSidechainToggle_.setColour(juce::TextButton::buttonOnColourId, vtt::ui::palette::kSlate);
    btnSidechainToggle_.onClick = [this]() {
        sidechainExpanded_ = btnSidechainToggle_.getToggleState();
        resized();
        repaint();
    };
    addAndMakeVisible(btnSidechainToggle_);

    scEffectiveStatus_.setJustificationType(juce::Justification::centredLeft);
    scEffectiveStatus_.setFont(juce::Font(juce::FontOptions(11.0f, juce::Font::bold)));
    scEffectiveStatus_.setColour(juce::Label::textColourId, vtt::ui::palette::kSlateBright);
    addChildComponent(scEffectiveStatus_);

    scSourceBox_.addItemList({"Internal", "External"}, 1);
    scSourceAttach_ = std::make_unique<juce::AudioProcessorValueTreeState::ComboBoxAttachment>(apvts, param_ids::kScSource, scSourceBox_);
    addChildComponent(scSourceBox_);

    btnScHpf_.setClickingTogglesState(true);
    btnScHpf_.setColour(juce::TextButton::buttonOnColourId, vtt::ui::palette::kSlate);
    scHpfAttach_ = std::make_unique<juce::AudioProcessorValueTreeState::ButtonAttachment>(apvts, param_ids::kScHpfOn, btnScHpf_);
    addChildComponent(btnScHpf_);

    knScHpfFreq_ = std::make_unique<vtt::ui::RotaryKnob>(apvts, param_ids::kScHpfFreq, "HPF", "Hz", vtt::ui::palette::kSlate, 0);
    addChildComponent(*knScHpfFreq_);

    btnScLpf_.setClickingTogglesState(true);
    btnScLpf_.setColour(juce::TextButton::buttonOnColourId, vtt::ui::palette::kSlate);
    scLpfAttach_ = std::make_unique<juce::AudioProcessorValueTreeState::ButtonAttachment>(apvts, param_ids::kScLpfOn, btnScLpf_);
    addChildComponent(btnScLpf_);

    knScLpfFreq_ = std::make_unique<vtt::ui::RotaryKnob>(apvts, param_ids::kScLpfFreq, "LPF", "Hz", vtt::ui::palette::kSlate, 0);
    addChildComponent(*knScLpfFreq_);

    btnScListen_.setClickingTogglesState(true);
    btnScListen_.setColour(juce::TextButton::buttonOnColourId, vtt::ui::palette::kCopper);
    scListenAttach_ = std::make_unique<juce::AudioProcessorValueTreeState::ButtonAttachment>(apvts, param_ids::kScListen, btnScListen_);
    addChildComponent(btnScListen_);

    refreshModeVisibility();
    updateSidechainStatusLabel();
    setResizable(true, true);
    setResizeLimits(860, 520, 1920, 1200);
    setSize(1080, 620);
    startTimerHz(30);
}

VttCompAudioProcessorEditor::~VttCompAudioProcessorEditor()
{
    stopTimer();
    setLookAndFeel(nullptr);
}

void VttCompAudioProcessorEditor::setSidechainPanelExpanded(bool expanded)
{
    sidechainExpanded_ = expanded;
    btnSidechainToggle_.setToggleState(expanded, juce::dontSendNotification);
    resized();
    repaint();
}

void VttCompAudioProcessorEditor::updateAbButtonStates()
{
    const bool isB = processor_.isSlotBActive();
    btnSlotA_.setToggleState(!isB, juce::dontSendNotification);
    btnSlotB_.setToggleState(isB, juce::dontSendNotification);
}

void VttCompAudioProcessorEditor::refreshModeVisibility()
{
    const int mode = static_cast<int>(std::lround(processor_.getApvts().getRawParameterValue(param_ids::kMode)->load()));
    if (mode == lastMode_)
        return;
    lastMode_ = mode;

    modeCleanBtn_.setToggleState(mode == 0, juce::dontSendNotification);
    modeFetBtn_.setToggleState(mode == 1, juce::dontSendNotification);
    modeOptoBtn_.setToggleState(mode == 2, juce::dontSendNotification);

    const bool isClean = (mode == 0);
    const bool isFet   = (mode == 1);
    const bool isOpto  = (mode == 2);

    knThreshold_->setVisible(isClean);
    knRatio_->setVisible(isClean);
    knKnee_->setVisible(isClean);
    knAttack_->setVisible(isClean);
    knRelease_->setVisible(isClean);

    fetRatioLabel_.setVisible(isFet);
    fetRatioBox_.setVisible(isFet);
    knFetAttack_->setVisible(isFet);
    knFetRelease_->setVisible(isFet);
    knFetInput_->setVisible(isFet);
    knFetOutput_->setVisible(isFet);
    btnFetPunch_.setVisible(isFet);

    knOptoAmount_->setVisible(isOpto);
    knOptoTime_->setVisible(isOpto);
    btnOptoLimit_.setVisible(isOpto);

    resized();
    repaint();
}

void VttCompAudioProcessorEditor::updateSidechainStatusLabel()
{
    const auto& live = processor_.getLiveTelemetry();
    const bool reqExt = processor_.getApvts().getRawParameterValue(param_ids::kScSource)->load() >= 0.5f;
    const bool avail  = live.externalBusAvailable.load(std::memory_order_relaxed);
    const bool active = live.usingExternalSidechain.load(std::memory_order_relaxed);

    if (active)
    {
        scEffectiveStatus_.setText("EFFECTIVE: EXTERNAL BUS", juce::dontSendNotification);
        scEffectiveStatus_.setColour(juce::Label::textColourId, vtt::ui::palette::kCopperBright);
    }
    else if (reqExt && !avail)
    {
        scEffectiveStatus_.setText("EXT BUS UNAVAILABLE -> INTERNAL", juce::dontSendNotification);
        scEffectiveStatus_.setColour(juce::Label::textColourId, vtt::ui::palette::kWarn);
    }
    else
    {
        scEffectiveStatus_.setText("EFFECTIVE: INTERNAL", juce::dontSendNotification);
        scEffectiveStatus_.setColour(juce::Label::textColourId, vtt::ui::palette::kSlateBright);
    }
}

void VttCompAudioProcessorEditor::timerCallback()
{
    auto& fifo = processor_.getTelemetryFifo();
    TelemetryFrame frame{};
    while (fifo.pop(frame))
        historyGraph_.pushFrame(frame);

    const auto& live = processor_.getLiveTelemetry();
    const float inL  = live.inputDbL.load(std::memory_order_relaxed);
    const float inR  = live.inputDbR.load(std::memory_order_relaxed);
    const float outL = live.outputDbL.load(std::memory_order_relaxed);
    const float outR = live.outputDbR.load(std::memory_order_relaxed);
    const float det  = live.detectorDb.load(std::memory_order_relaxed);
    const float gr   = live.grDb.load(std::memory_order_relaxed);

    transferCurve_.setLiveReadings(det, gr);
    meters_.update(inL, inR, gr, outL, outR);
    refreshModeVisibility();
    updateSidechainStatusLabel();

    transferCurve_.repaint();
    historyGraph_.repaint();
    meters_.repaint();
}

void VttCompAudioProcessorEditor::paint(juce::Graphics& g)
{
    g.fillAll(vtt::ui::palette::kBg);

    // Top bar surface
    auto topBar = getLocalBounds().removeFromTop(44).toFloat();
    g.setColour(vtt::ui::palette::kPanel);
    g.fillRect(topBar);
    g.setColour(vtt::ui::palette::kHairline);
    g.drawHorizontalLine(44, 0.0f, static_cast<float>(getWidth()));

    // Single original V emblem + VTT COMP title
    const float vx = 16.0f;
    const float vy = 12.0f;
    juce::Path vEmblem;
    vEmblem.startNewSubPath(vx, vy);
    vEmblem.lineTo(vx + 7.5f, vy + 19.0f);
    vEmblem.lineTo(vx + 15.0f, vy);
    g.setColour(vtt::ui::palette::kCopper);
    g.strokePath(vEmblem, juce::PathStrokeType(2.6f, juce::PathStrokeType::mitered, juce::PathStrokeType::butt));

    g.setColour(vtt::ui::palette::kIvory);
    g.setFont(juce::Font(juce::FontOptions(15.0f, juce::Font::bold)));
    g.drawText("VTT COMP", juce::Rectangle<float>(38.0f, 11.0f, 100.0f, 22.0f), juce::Justification::left);

    // Bottom control dock background
    const int sidechainH = sidechainExpanded_ ? 82 : 0;
    const int bottomH    = 112 + sidechainH;
    auto dockBounds      = getLocalBounds().removeFromBottom(bottomH).toFloat();
    g.setColour(vtt::ui::palette::kPanel);
    g.fillRect(dockBounds);
    g.setColour(vtt::ui::palette::kHairline);
    g.drawHorizontalLine(static_cast<int>(dockBounds.getY()), 0.0f, static_cast<float>(getWidth()));

    if (sidechainExpanded_)
    {
        g.setColour(vtt::ui::palette::kBg.brighter(0.03f));
        g.fillRect(dockBounds.withHeight(static_cast<float>(sidechainH)));
        g.setColour(vtt::ui::palette::kHairline);
        g.drawHorizontalLine(static_cast<int>(dockBounds.getY()) + sidechainH, 0.0f, static_cast<float>(getWidth()));
    }

    // Subtle vertical dividers between Utility/Color, Main Compressor, and Gain/Mix groups
    const float ctrlTop = dockBounds.getY() + static_cast<float>(sidechainH) + 12.0f;
    const float ctrlBot = dockBounds.getBottom() - 12.0f;
    g.setColour(vtt::ui::palette::kHairline.withAlpha(0.75f));
    g.drawVerticalLine(211, ctrlTop, ctrlBot);
    const int rightBlockW = std::min(288, (getWidth() - 20 - 196 - 10) / 2);
    g.drawVerticalLine(getWidth() - 10 - rightBlockW - 5, ctrlTop, ctrlBot);
}

void VttCompAudioProcessorEditor::resized()
{
    if (!knThreshold_)
        return;

    auto area = getLocalBounds();

    // -------------------------------------------------------------------------
    // Top bar (44 px)
    // -------------------------------------------------------------------------
    auto topBar = area.removeFromTop(44).reduced(12, 8);
    topBar.removeFromLeft(132); // space for V emblem + VTT COMP title

    // Mode selector pills
    modeCleanBtn_.setBounds(topBar.removeFromLeft(58));
    topBar.removeFromLeft(4);
    modeFetBtn_.setBounds(topBar.removeFromLeft(46));
    topBar.removeFromLeft(4);
    modeOptoBtn_.setBounds(topBar.removeFromLeft(52));

    // Right side of top bar: Bypass, Copy A->B, B, A, Presets
    btnBypass_.setBounds(topBar.removeFromRight(66));
    topBar.removeFromRight(8);
    btnCopyAB_.setBounds(topBar.removeFromRight(46));
    topBar.removeFromRight(4);
    btnSlotB_.setBounds(topBar.removeFromRight(28));
    topBar.removeFromRight(2);
    btnSlotA_.setBounds(topBar.removeFromRight(28));
    topBar.removeFromRight(10);

    const int presetW = std::clamp(topBar.getWidth() - 16, 130, 210);
    presetBox_.setBounds(topBar.removeFromRight(presetW));

    // -------------------------------------------------------------------------
    // Bottom dock (112 px + optional 82 px expandable Sidechain strip)
    // -------------------------------------------------------------------------
    const int scHeight = sidechainExpanded_ ? 82 : 0;
    auto dock = area.removeFromBottom(112 + scHeight);

    // Sidechain expandable strip
    scEffectiveStatus_.setVisible(sidechainExpanded_);
    scSourceBox_.setVisible(sidechainExpanded_);
    btnScHpf_.setVisible(sidechainExpanded_);
    knScHpfFreq_->setVisible(sidechainExpanded_);
    btnScLpf_.setVisible(sidechainExpanded_);
    knScLpfFreq_->setVisible(sidechainExpanded_);
    btnScListen_.setVisible(sidechainExpanded_);

    if (sidechainExpanded_)
    {
        auto scRow = dock.removeFromTop(scHeight).reduced(12, 6);
        auto leftCol = scRow.removeFromLeft(210);
        scSourceBox_.setBounds(leftCol.removeFromTop(26).withWidth(130));
        leftCol.removeFromTop(4);
        scEffectiveStatus_.setBounds(leftCol);

        scRow.removeFromLeft(12);
        btnScHpf_.setBounds(scRow.removeFromLeft(46).withSizeKeepingCentre(46, 26));
        scRow.removeFromLeft(6);
        knScHpfFreq_->setBounds(scRow.removeFromLeft(68));

        scRow.removeFromLeft(14);
        btnScLpf_.setBounds(scRow.removeFromLeft(46).withSizeKeepingCentre(46, 26));
        scRow.removeFromLeft(6);
        knScLpfFreq_->setBounds(scRow.removeFromLeft(68));

        scRow.removeFromLeft(18);
        btnScListen_.setBounds(scRow.removeFromLeft(86).withSizeKeepingCentre(86, 26));
    }

    // Main controls row (112 px)
    auto ctrlRow = dock.reduced(10, 8);
    const int mode = static_cast<int>(std::lround(processor_.getApvts().getRawParameterValue(param_ids::kMode)->load()));

    // Left: Sidechain toggle + Color block (compact)
    auto leftUtility = ctrlRow.removeFromLeft(196);
    auto utilButtons = leftUtility.removeFromLeft(74);
    btnSidechainToggle_.setBounds(utilButtons.removeFromTop(26));
    utilButtons.removeFromTop(6);
    btnColorOn_.setBounds(utilButtons.removeFromTop(26));
    utilButtons.removeFromTop(6);
    colorTypeBox_.setBounds(utilButtons.removeFromTop(24));

    leftUtility.removeFromLeft(6);
    const int colorKnobW = leftUtility.getWidth() / 2;
    knColorDrive_->setBounds(leftUtility.removeFromLeft(colorKnobW));
    knColorTrim_->setBounds(leftUtility);

    ctrlRow.removeFromLeft(10);

    // Right: Common Gain & Mix (In Trim, Makeup, Mix, Out Trim)
    const int rightBlockW = std::min(288, ctrlRow.getWidth() / 2);
    auto rightBlock = ctrlRow.removeFromRight(rightBlockW);
    const int rw = rightBlock.getWidth() / 4;
    knInputTrim_->setBounds(rightBlock.removeFromLeft(rw));
    knMakeup_->setBounds(rightBlock.removeFromLeft(rw));
    knMix_->setBounds(rightBlock.removeFromLeft(rw));
    knOutputTrim_->setBounds(rightBlock);

    ctrlRow.removeFromRight(10);

    // Center: Mode-specific main compressor knobs
    if (mode == 0) // Clean
    {
        const int kw = ctrlRow.getWidth() / 5;
        knThreshold_->setBounds(ctrlRow.removeFromLeft(kw));
        knRatio_->setBounds(ctrlRow.removeFromLeft(kw));
        knKnee_->setBounds(ctrlRow.removeFromLeft(kw));
        knAttack_->setBounds(ctrlRow.removeFromLeft(kw));
        knRelease_->setBounds(ctrlRow);
    }
    else if (mode == 1) // FET
    {
        const int kw = ctrlRow.getWidth() / 5;
        auto ratioCol = ctrlRow.removeFromLeft(kw).reduced(4, 4);
        fetRatioLabel_.setBounds(ratioCol.removeFromTop(15));
        ratioCol.removeFromTop(4);
        fetRatioBox_.setBounds(ratioCol.removeFromTop(24));
        ratioCol.removeFromTop(6);
        btnFetPunch_.setBounds(ratioCol.removeFromTop(24));

        knFetAttack_->setBounds(ctrlRow.removeFromLeft(kw));
        knFetRelease_->setBounds(ctrlRow.removeFromLeft(kw));
        knFetInput_->setBounds(ctrlRow.removeFromLeft(kw));
        knFetOutput_->setBounds(ctrlRow);
    }
    else // Opto
    {
        const int kw = std::min(110, ctrlRow.getWidth() / 3);
        const int totalW = kw * 3;
        auto centered = ctrlRow.withSizeKeepingCentre(totalW, ctrlRow.getHeight());
        knOptoAmount_->setBounds(centered.removeFromLeft(kw));
        knOptoTime_->setBounds(centered.removeFromLeft(kw));
        btnOptoLimit_.setBounds(centered.withSizeKeepingCentre(78, 30));
    }

    // -------------------------------------------------------------------------
    // Main Visualization Area (majority of the window!)
    // -------------------------------------------------------------------------
    auto mainArea = area.reduced(10, 8);
    const int meterW = 86;
    auto meterRect   = mainArea.removeFromRight(meterW);
    mainArea.removeFromRight(8);

    const int curveW = std::clamp(static_cast<int>(mainArea.getWidth() * 0.42f), 280, 520);
    auto curveRect   = mainArea.removeFromLeft(curveW);
    mainArea.removeFromLeft(8);

    transferCurve_.setBounds(curveRect);
    historyGraph_.setBounds(mainArea);
    meters_.setBounds(meterRect);
}

} // namespace vtt::plugin
