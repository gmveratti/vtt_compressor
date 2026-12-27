#pragma once

#include "plugin/Telemetry.h"
#include "ui/VttLookAndFeel.h"

#include <juce_gui_basics/juce_gui_basics.h>
#include <vector>

namespace vtt::ui
{

/**
 * Synchronized scrolling history of Input (slate blue), Output (ivory),
 * and Gain Reduction (copper, top-down own scale 0..24 dB).
 * Supports 2s, 5s, 10s windows and visual Freeze without affecting audio.
 */
class HistoryGraphComponent final : public juce::Component
{
public:
    static constexpr double kFrameRateHz = 120.0;
    static constexpr int kMaxHistoryFrames = 1200; // 10 s at 120 Hz

    HistoryGraphComponent();

    void pushFrame(const plugin::TelemetryFrame& frame) noexcept;
    void setWindowSeconds(int seconds);
    void setFrozen(bool frozen) noexcept { frozen_ = frozen; }
    [[nodiscard]] bool isFrozen() const noexcept { return frozen_; }
    [[nodiscard]] int getWindowSeconds() const noexcept { return windowSeconds_; }

    void paint(juce::Graphics& g) override;
    void resized() override;

private:
    std::vector<plugin::TelemetryFrame> ring_;
    int writePos_      = 0;
    int validCount_    = 0;
    int windowSeconds_ = 5;
    bool frozen_       = false;

    juce::TextButton btn2s_{"2s"};
    juce::TextButton btn5s_{"5s"};
    juce::TextButton btn10s_{"10s"};
    juce::TextButton btnFreeze_{"FREEZE"};
};

} // namespace vtt::ui
