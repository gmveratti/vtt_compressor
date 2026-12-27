#pragma once

#include "ui/VttLookAndFeel.h"
#include <juce_gui_basics/juce_gui_basics.h>
#include <algorithm>
#include <cmath>

namespace vtt::ui
{

/**
 * Vertical Input (slate), GR (copper top-down), and Output (ivory) meters with peak hold.
 */
class MetersComponent final : public juce::Component
{
public:
    void update(float inL, float inR, float grDb, float outL, float outR) noexcept
    {
        inL_  = smoothFall(inL_, inL, 1.6f);
        inR_  = smoothFall(inR_, inR, 1.6f);
        outL_ = smoothFall(outL_, outL, 1.6f);
        outR_ = smoothFall(outR_, outR, 1.6f);
        gr_   = smoothFall(gr_, grDb, 0.9f);

        updatePeakHold(peakIn_, holdIn_, std::max(inL, inR));
        updatePeakHold(peakOut_, holdOut_, std::max(outL, outR));
        updatePeakHold(peakGr_, holdGr_, grDb);
    }

    void paint(juce::Graphics& g) override
    {
        const auto bounds = getLocalBounds().toFloat();
        g.setColour(palette::kPanel);
        g.fillRoundedRectangle(bounds, 6.0f);
        g.setColour(palette::kHairline);
        g.drawRoundedRectangle(bounds.reduced(0.5f), 6.0f, 1.0f);

        auto area = bounds.reduced(6.0f, 6.0f);
        auto topLabels = area.removeFromTop(14.0f);
        auto botReadout = area.removeFromBottom(18.0f);
        area.reduce(0.0f, 4.0f);

        const float colW = area.getWidth() / 3.0f;
        auto colIn  = juce::Rectangle<float>(area.getX(), area.getY(), colW, area.getHeight()).reduced(3.0f, 0.0f);
        auto colGr  = juce::Rectangle<float>(area.getX() + colW, area.getY(), colW, area.getHeight()).reduced(3.0f, 0.0f);
        auto colOut = juce::Rectangle<float>(area.getX() + 2.0f * colW, area.getY(), colW, area.getHeight()).reduced(3.0f, 0.0f);

        g.setFont(juce::Font(juce::FontOptions(10.0f, juce::Font::bold)));
        g.setColour(palette::kSlateBright);
        g.drawText("IN", topLabels.withWidth(colW), juce::Justification::centred);
        g.setColour(palette::kCopperBright);
        g.drawText("GR", topLabels.withX(topLabels.getX() + colW).withWidth(colW), juce::Justification::centred);
        g.setColour(palette::kIvory);
        g.drawText("OUT", topLabels.withX(topLabels.getX() + 2.0f * colW).withWidth(colW), juce::Justification::centred);

        drawStereoBar(g, colIn, inL_, inR_, peakIn_, palette::kSlate);
        drawGrBar(g, colGr, gr_, peakGr_);
        drawStereoBar(g, colOut, outL_, outR_, peakOut_, palette::kIvory.withAlpha(0.85f));

        // Numeric peak readouts
        g.setFont(juce::Font(juce::FontOptions(9.5f, juce::Font::plain)));
        g.setColour(palette::kIvoryDim);
        g.drawText(formatDb(peakIn_), botReadout.withWidth(colW), juce::Justification::centred);
        g.setColour(palette::kCopperBright);
        g.drawText(peakGr_ > 0.05f ? ("-" + juce::String(peakGr_, 1)) : "0.0",
                   botReadout.withX(botReadout.getX() + colW).withWidth(colW),
                   juce::Justification::centred);
        g.setColour(palette::kIvoryDim);
        g.drawText(formatDb(peakOut_), botReadout.withX(botReadout.getX() + 2.0f * colW).withWidth(colW), juce::Justification::centred);
    }

private:
    static float smoothFall(float cur, float target, float decayPerTick) noexcept
    {
        return (target >= cur) ? target : std::max(target, cur - decayPerTick);
    }

    static void updatePeakHold(float& peak, int& holdCounter, float value) noexcept
    {
        if (value >= peak)
        {
            peak        = value;
            holdCounter = 45; // ~1.5 s at 30 Hz UI tick
        }
        else if (holdCounter > 0)
        {
            --holdCounter;
        }
        else
        {
            peak = std::max(value, peak - 0.6f);
        }
    }

    static juce::String formatDb(float db)
    {
        if (db <= -59.5f)
            return "-inf";
        return juce::String(db, 1);
    }

    static void drawStereoBar(juce::Graphics& g,
                              juce::Rectangle<float> r,
                              float dbL,
                              float dbR,
                              float peakDb,
                              juce::Colour col)
    {
        g.setColour(palette::kBg);
        g.fillRoundedRectangle(r, 2.5f);

        const float gap  = 2.0f;
        const float barW = (r.getWidth() - gap - 2.0f) * 0.5f;
        auto drawCh = [&](float x, float db) {
            const float norm = std::clamp((db + 60.0f) / 60.0f, 0.0f, 1.0f);
            const float h    = norm * (r.getHeight() - 2.0f);
            g.setColour(col);
            g.fillRect(x, r.getBottom() - 1.0f - h, barW, h);
        };
        drawCh(r.getX() + 1.0f, dbL);
        drawCh(r.getX() + 1.0f + barW + gap, dbR);

        if (peakDb > -59.0f)
        {
            const float norm = std::clamp((peakDb + 60.0f) / 60.0f, 0.0f, 1.0f);
            const float py   = r.getBottom() - 1.0f - norm * (r.getHeight() - 2.0f);
            g.setColour(palette::kIvory);
            g.fillRect(r.getX() + 1.0f, py, r.getWidth() - 2.0f, 1.8f);
        }
    }

    static void drawGrBar(juce::Graphics& g, juce::Rectangle<float> r, float grDb, float peakGr)
    {
        g.setColour(palette::kBg);
        g.fillRoundedRectangle(r, 2.5f);

        const float norm = std::clamp(grDb / 24.0f, 0.0f, 1.0f);
        const float h    = norm * (r.getHeight() - 2.0f);
        g.setColour(palette::kCopper);
        g.fillRect(r.getX() + 1.0f, r.getY() + 1.0f, r.getWidth() - 2.0f, h);

        if (peakGr > 0.1f)
        {
            const float pNorm = std::clamp(peakGr / 24.0f, 0.0f, 1.0f);
            const float py    = r.getY() + 1.0f + pNorm * (r.getHeight() - 2.0f);
            g.setColour(palette::kCopperBright);
            g.fillRect(r.getX() + 1.0f, py, r.getWidth() - 2.0f, 2.0f);
        }
    }

    float inL_ = -60.0f, inR_ = -60.0f;
    float outL_ = -60.0f, outR_ = -60.0f;
    float gr_ = 0.0f;

    float peakIn_ = -60.0f, peakOut_ = -60.0f, peakGr_ = 0.0f;
    int holdIn_ = 0, holdOut_ = 0, holdGr_ = 0;
};

} // namespace vtt::ui
