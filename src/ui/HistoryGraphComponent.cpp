#include "ui/HistoryGraphComponent.h"

#include <algorithm>
#include <cmath>

namespace vtt::ui
{

HistoryGraphComponent::HistoryGraphComponent()
    : ring_(kMaxHistoryFrames)
{
    auto setupWinBtn = [this](juce::TextButton& btn, int sec) {
        btn.setClickingTogglesState(false);
        btn.onClick = [this, sec]() { setWindowSeconds(sec); };
        addAndMakeVisible(btn);
    };
    setupWinBtn(btn2s_, 2);
    setupWinBtn(btn5s_, 5);
    setupWinBtn(btn10s_, 10);

    btnFreeze_.setClickingTogglesState(true);
    btnFreeze_.setColour(juce::TextButton::buttonOnColourId, palette::kSlate);
    btnFreeze_.onClick = [this]() { frozen_ = btnFreeze_.getToggleState(); repaint(); };
    addAndMakeVisible(btnFreeze_);

    setWindowSeconds(5);
}

void HistoryGraphComponent::setWindowSeconds(int seconds)
{
    windowSeconds_ = std::clamp(seconds, 2, 10);
    btn2s_.setToggleState(windowSeconds_ == 2, juce::dontSendNotification);
    btn5s_.setToggleState(windowSeconds_ == 5, juce::dontSendNotification);
    btn10s_.setToggleState(windowSeconds_ == 10, juce::dontSendNotification);
    repaint();
}

void HistoryGraphComponent::pushFrame(const plugin::TelemetryFrame& frame) noexcept
{
    if (frozen_)
        return;

    ring_[static_cast<size_t>(writePos_)] = frame;
    writePos_   = (writePos_ + 1) % kMaxHistoryFrames;
    validCount_ = std::min(validCount_ + 1, kMaxHistoryFrames);
}

void HistoryGraphComponent::resized()
{
    auto header = getLocalBounds().removeFromTop(24).reduced(8, 3);
    btnFreeze_.setBounds(header.removeFromRight(58));
    header.removeFromRight(6);
    btn10s_.setBounds(header.removeFromRight(32));
    header.removeFromRight(3);
    btn5s_.setBounds(header.removeFromRight(28));
    header.removeFromRight(3);
    btn2s_.setBounds(header.removeFromRight(28));
}

void HistoryGraphComponent::paint(juce::Graphics& g)
{
    const auto bounds = getLocalBounds().toFloat();
    g.setColour(palette::kPanel);
    g.fillRoundedRectangle(bounds, 6.0f);
    g.setColour(palette::kHairline);
    g.drawRoundedRectangle(bounds.reduced(0.5f), 6.0f, 1.0f);

    const auto plot = bounds.withTrimmedLeft(34.0f).withTrimmedRight(36.0f).withTrimmedTop(24.0f).withTrimmedBottom(24.0f);

    // Title + Legend
    g.setFont(juce::Font(juce::FontOptions(11.0f, juce::Font::bold)));
    g.setColour(palette::kIvoryDim);
    g.drawText("DYNAMICS HISTORY", juce::Rectangle<float>(plot.getX(), 5.0f, 130.0f, 16.0f), juce::Justification::left);

    g.setFont(juce::Font(juce::FontOptions(10.0f, juce::Font::plain)));
    g.setColour(palette::kSlateBright);
    g.drawText("IN", juce::Rectangle<float>(plot.getX() + 132.0f, 5.0f, 22.0f, 16.0f), juce::Justification::left);
    g.setColour(palette::kIvory);
    g.drawText("OUT", juce::Rectangle<float>(plot.getX() + 156.0f, 5.0f, 30.0f, 16.0f), juce::Justification::left);
    g.setColour(palette::kCopperBright);
    g.drawText("GR", juce::Rectangle<float>(plot.getX() + 188.0f, 5.0f, 24.0f, 16.0f), juce::Justification::left);

    // Plot interior
    g.setColour(palette::kBg);
    g.fillRect(plot);

    auto levelToY = [&](float db) {
        const float norm = std::clamp((db + 60.0f) / 60.0f, 0.0f, 1.0f);
        return plot.getBottom() - norm * plot.getHeight();
    };

    auto grToY = [&](float grDb) {
        // Dedicated GR scale: 0 dB at top, 24 dB at bottom
        const float norm = std::clamp(grDb / 24.0f, 0.0f, 1.0f);
        return plot.getY() + norm * plot.getHeight();
    };

    // Horizontal grid + Left level scale (-60..0) + Right GR scale (0..-24)
    g.setFont(juce::Font(juce::FontOptions(9.5f, juce::Font::plain)));
    for (int i = 0; i <= 4; ++i)
    {
        const float frac = static_cast<float>(i) / 4.0f;
        const float y    = plot.getY() + frac * plot.getHeight();
        g.setColour((i == 1 || i == 2 || i == 3) ? palette::kGridMajor : palette::kGrid);
        g.drawHorizontalLine(static_cast<int>(std::lround(y)), plot.getX(), plot.getRight());

        const int lvlDb = -i * 15;
        g.setColour(palette::kMuted);
        g.drawText(juce::String(lvlDb), juce::Rectangle<float>(2.0f, y - 6.0f, 28.0f, 12.0f), juce::Justification::right);

        const int grMark = i * 6;
        g.setColour(palette::kCopper.withAlpha(0.75f));
        g.drawText(grMark == 0 ? "0" : ("-" + juce::String(grMark)),
                   juce::Rectangle<float>(plot.getRight() + 4.0f, y - 6.0f, 28.0f, 12.0f),
                   juce::Justification::left);
    }

    // Time grid markers
    const int numTicks = (windowSeconds_ == 2) ? 4 : 5;
    for (int t = 0; t <= numTicks; ++t)
    {
        const float frac = static_cast<float>(t) / static_cast<float>(numTicks);
        const float x    = plot.getX() + frac * plot.getWidth();
        g.setColour(palette::kGrid);
        g.drawVerticalLine(static_cast<int>(std::lround(x)), plot.getY(), plot.getBottom());

        const double secAgo = static_cast<double>(windowSeconds_) * (1.0 - frac);
        const juce::String lbl = (secAgo < 0.05) ? "0s" : ("-" + juce::String(secAgo, (windowSeconds_ == 2) ? 1 : 0) + "s");
        g.setColour(palette::kMuted);
        g.drawText(lbl, juce::Rectangle<float>(x - 18.0f, plot.getBottom() + 4.0f, 36.0f, 14.0f), juce::Justification::centred);
    }

    // Draw traces using max-per-pixel-bin aggregation so transients are never lost
    const int framesToShow = std::min(kMaxHistoryFrames, static_cast<int>(std::lround(windowSeconds_ * kFrameRateHz)));
    const int bins         = std::clamp(static_cast<int>(plot.getWidth()), 64, 600);

    if (validCount_ > 1 && framesToShow > 1)
    {
        juce::Path inFill, outLine, grFill, grLine;
        bool started = false;

        for (int b = 0; b < bins; ++b)
        {
            const float f0 = static_cast<float>(b) / static_cast<float>(bins);
            const float f1 = static_cast<float>(b + 1) / static_cast<float>(bins);

            const int ageStart = static_cast<int>(std::floor((1.0f - f1) * framesToShow));
            const int ageEnd   = std::max(ageStart + 1, static_cast<int>(std::ceil((1.0f - f0) * framesToShow)));

            float maxIn  = -60.0f;
            float maxOut = -60.0f;
            float maxGr  = 0.0f;
            bool hasData = false;

            for (int age = ageStart; age < ageEnd; ++age)
            {
                if (age >= validCount_)
                    continue;
                const int idx = (writePos_ - 1 - age + kMaxHistoryFrames) % kMaxHistoryFrames;
                const auto& fr = ring_[static_cast<size_t>(idx)];
                maxIn  = std::max(maxIn, fr.inputDb);
                maxOut = std::max(maxOut, fr.outputDb);
                maxGr  = std::max(maxGr, fr.gainReduction);
                hasData = true;
            }

            if (!hasData)
                continue;

            const float px   = plot.getX() + (static_cast<float>(b) / static_cast<float>(bins - 1)) * plot.getWidth();
            const float yIn  = levelToY(maxIn);
            const float yOut = levelToY(maxOut);
            const float yGr  = grToY(maxGr);

            if (!started)
            {
                inFill.startNewSubPath(px, plot.getBottom());
                inFill.lineTo(px, yIn);
                outLine.startNewSubPath(px, yOut);
                grFill.startNewSubPath(px, plot.getY());
                grFill.lineTo(px, yGr);
                grLine.startNewSubPath(px, yGr);
                started = true;
            }
            else
            {
                inFill.lineTo(px, yIn);
                outLine.lineTo(px, yOut);
                grFill.lineTo(px, yGr);
                grLine.lineTo(px, yGr);
            }
        }

        if (started)
        {
            inFill.lineTo(plot.getRight(), plot.getBottom());
            inFill.closeSubPath();
            grFill.lineTo(plot.getRight(), plot.getY());
            grFill.closeSubPath();

            g.setColour(palette::kSlateFill);
            g.fillPath(inFill);

            g.setColour(palette::kIvory.withAlpha(0.88f));
            g.strokePath(outLine, juce::PathStrokeType(1.4f));

            g.setColour(palette::kCopperFill);
            g.fillPath(grFill);
            g.setColour(palette::kCopperBright);
            g.strokePath(grLine, juce::PathStrokeType(1.8f));
        }
    }

    if (frozen_)
    {
        g.setColour(palette::kSlate.withAlpha(0.9f));
        g.setFont(juce::Font(juce::FontOptions(10.0f, juce::Font::bold)));
        g.drawText("GRAPH FROZEN (AUDIO LIVE)",
                   juce::Rectangle<float>(plot.getX() + 8.0f, plot.getBottom() - 18.0f, 180.0f, 15.0f),
                   juce::Justification::left);
    }

    g.setColour(palette::kHairline);
    g.drawRect(plot, 1.0f);
}

} // namespace vtt::ui
