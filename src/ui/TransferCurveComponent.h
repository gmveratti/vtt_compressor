#pragma once

#include "dsp/CleanV1.h"
#include "dsp/VttCompEngine.h"
#include "plugin/Parameters.h"
#include "ui/VttLookAndFeel.h"

#include <juce_audio_processors/juce_audio_processors.h>
#include <juce_gui_basics/juce_gui_basics.h>
#include <array>

namespace vtt::ui
{

class TransferCurveComponent final : public juce::Component
{
public:
    static constexpr double kMinDb = -60.0;
    static constexpr double kMaxDb = 0.0;

    explicit TransferCurveComponent(juce::AudioProcessorValueTreeState& apvts);

    void setLiveReadings(float detectorDb, float smoothedGrDb) noexcept;

    // Coordinate transforms exposed for exact round-trip unit tests
    [[nodiscard]] static double dbToX(double db, juce::Rectangle<float> plot) noexcept;
    [[nodiscard]] static double xToDb(double x, juce::Rectangle<float> plot) noexcept;
    [[nodiscard]] static double dbToY(double db, juce::Rectangle<float> plot) noexcept;
    [[nodiscard]] static double yToDb(double y, juce::Rectangle<float> plot) noexcept;

    [[nodiscard]] juce::Rectangle<float> getPlotBounds() const noexcept;

    // Static curve query derived directly from real DSP laws
    [[nodiscard]] double evaluateStaticOutputDb(double inputDb) const noexcept;

    // Exposed handle math for automated edge/gesture tests
    [[nodiscard]] juce::Point<float> getThresholdHandlePos(juce::Rectangle<float> plot) const noexcept;
    [[nodiscard]] juce::Point<float> getRatioHandlePos(juce::Rectangle<float> plot) const noexcept;
    [[nodiscard]] static double computeRatioFromHandlePoint(double threshDb, double handleXDb, double handleYDb) noexcept;

    void paint(juce::Graphics& g) override;
    void mouseMove(const juce::MouseEvent& e) override;
    void mouseDown(const juce::MouseEvent& e) override;
    void mouseDrag(const juce::MouseEvent& e) override;
    void mouseUp(const juce::MouseEvent& e) override;
    void mouseDoubleClick(const juce::MouseEvent& e) override;
    void mouseWheelMove(const juce::MouseEvent& e, const juce::MouseWheelDetails& wheel) override;

private:
    enum class DragTarget
    {
        None,
        Threshold,
        Ratio
    };

    void beginGesture(const char* paramId);
    void endGesture(const char* paramId);
    void setParamPlain(const char* paramId, float plainVal);
    void resetParamToDefault(const char* paramId);

    juce::AudioProcessorValueTreeState& apvts_;

    float liveDetectorDb_   = -60.0f;
    float liveSmoothedGrDb_ = 0.0f;

    // Recent measured (input, output) operating points for Opto / live dynamic display
    static constexpr size_t kMeasuredTrailLen = 28;
    std::array<juce::Point<float>, kMeasuredTrailLen> measuredTrail_{};
    size_t trailWriteIdx_ = 0;
    size_t trailCount_    = 0;

    DragTarget activeDrag_ = DragTarget::None;
    DragTarget hoverTarget_ = DragTarget::None;
    double dragStartValue_  = 0.0;
    juce::Point<float> dragStartPos_{};
    double ratioHandleXDb_  = 0.0;
};

} // namespace vtt::ui
