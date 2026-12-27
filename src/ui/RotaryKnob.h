#pragma once

#include "ui/VttLookAndFeel.h"
#include <juce_audio_processors/juce_audio_processors.h>
#include <juce_gui_basics/juce_gui_basics.h>
#include <functional>

namespace vtt::ui
{

/**
 * Precision rotary control bound directly to an APVTS parameter:
 * - Double-click resets to parameter default
 * - Shift-drag engages fine precision mode
 * - Click value label to type an exact numeric value
 */
class RotaryKnob final : public juce::Component
{
public:
    RotaryKnob(juce::AudioProcessorValueTreeState& apvts,
               const juce::String& paramId,
               const juce::String& title,
               const juce::String& suffix,
               juce::Colour accentColour = palette::kCopper,
               int decimals = 1)
        : suffix_(suffix), decimals_(decimals)
    {
        titleLabel_.setText(title, juce::dontSendNotification);
        titleLabel_.setJustificationType(juce::Justification::centred);
        titleLabel_.setColour(juce::Label::textColourId, palette::kIvoryDim);
        titleLabel_.setFont(juce::Font(juce::FontOptions(11.0f, juce::Font::bold)));
        addAndMakeVisible(titleLabel_);

        slider_.setSliderStyle(juce::Slider::RotaryHorizontalVerticalDrag);
        slider_.setTextBoxStyle(juce::Slider::NoTextBox, false, 0, 0);
        slider_.setColour(juce::Slider::rotarySliderFillColourId, accentColour);
        slider_.setMouseDragSensitivity(160);
        slider_.setVelocityBasedMode(false);
        if (auto* p = apvts.getParameter(paramId))
        {
            const double defPlain = static_cast<double>(p->convertFrom0to1(p->getDefaultValue()));
            slider_.setDoubleClickReturnValue(true, defPlain);
        }
        addAndMakeVisible(slider_);

        valueLabel_.setJustificationType(juce::Justification::centred);
        valueLabel_.setColour(juce::Label::textColourId, palette::kIvory);
        valueLabel_.setColour(juce::Label::backgroundColourId, juce::Colours::transparentBlack);
        valueLabel_.setFont(juce::Font(juce::FontOptions(11.5f, juce::Font::plain)));
        valueLabel_.setEditable(false, true, false);
        valueLabel_.onTextChange = [this]() {
            const auto txt = valueLabel_.getText().trim();
            const double parsed = txt.getDoubleValue();
            slider_.setValue(parsed, juce::sendNotificationSync);
            updateValueText();
        };
        addAndMakeVisible(valueLabel_);

        attachment_ = std::make_unique<juce::AudioProcessorValueTreeState::SliderAttachment>(apvts, paramId, slider_);
        slider_.onValueChange = [this]() { updateValueText(); };
        updateValueText();
    }

    void setValueFormatter(std::function<juce::String(double)> fmt)
    {
        formatter_ = std::move(fmt);
        updateValueText();
    }

    void resized() override
    {
        auto area = getLocalBounds();
        titleLabel_.setBounds(area.removeFromTop(15));
        valueLabel_.setBounds(area.removeFromBottom(16));
        slider_.setBounds(area.reduced(1));
    }

private:
    void updateValueText()
    {
        const double v = slider_.getValue();
        if (formatter_)
        {
            valueLabel_.setText(formatter_(v), juce::dontSendNotification);
            return;
        }
        juce::String text;
        if (decimals_ == 0)
            text = juce::String(static_cast<int>(std::lround(v)));
        else
            text = juce::String(v, decimals_);

        if (suffix_.isNotEmpty())
            text += " " + suffix_;
        valueLabel_.setText(text, juce::dontSendNotification);
    }

    juce::Label titleLabel_;
    juce::Slider slider_;
    juce::Label valueLabel_;
    juce::String suffix_;
    int decimals_ = 1;
    std::function<juce::String(double)> formatter_;
    std::unique_ptr<juce::AudioProcessorValueTreeState::SliderAttachment> attachment_;
};

} // namespace vtt::ui
