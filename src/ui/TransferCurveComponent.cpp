#include "ui/TransferCurveComponent.h"

#include <algorithm>
#include <cmath>

namespace vtt::ui
{

TransferCurveComponent::TransferCurveComponent(juce::AudioProcessorValueTreeState& apvts)
    : apvts_(apvts)
{
    setRepaintsOnMouseActivity(true);
}

void TransferCurveComponent::setLiveReadings(float detectorDb, float smoothedGrDb) noexcept
{
    liveDetectorDb_   = std::clamp(detectorDb, -60.0f, 0.0f);
    liveSmoothedGrDb_ = std::max(0.0f, smoothedGrDb);

    if (liveDetectorDb_ > -59.0f)
    {
        const float outDb = std::clamp(liveDetectorDb_ - liveSmoothedGrDb_, -60.0f, 0.0f);
        measuredTrail_[trailWriteIdx_] = {liveDetectorDb_, outDb};
        trailWriteIdx_ = (trailWriteIdx_ + 1) % kMeasuredTrailLen;
        trailCount_    = std::min(trailCount_ + 1, kMeasuredTrailLen);
    }
}

juce::Rectangle<float> TransferCurveComponent::getPlotBounds() const noexcept
{
    auto b = getLocalBounds().toFloat();
    return b.withTrimmedLeft(34.0f).withTrimmedBottom(24.0f).withTrimmedTop(24.0f).withTrimmedRight(14.0f);
}

double TransferCurveComponent::dbToX(double db, juce::Rectangle<float> plot) noexcept
{
    const double norm = (db - kMinDb) / (kMaxDb - kMinDb);
    return static_cast<double>(plot.getX()) + norm * static_cast<double>(plot.getWidth());
}

double TransferCurveComponent::xToDb(double x, juce::Rectangle<float> plot) noexcept
{
    const double w = std::max(1e-6, static_cast<double>(plot.getWidth()));
    const double norm = (x - static_cast<double>(plot.getX())) / w;
    return kMinDb + norm * (kMaxDb - kMinDb);
}

double TransferCurveComponent::dbToY(double db, juce::Rectangle<float> plot) noexcept
{
    const double norm = (db - kMinDb) / (kMaxDb - kMinDb);
    return static_cast<double>(plot.getBottom()) - norm * static_cast<double>(plot.getHeight());
}

double TransferCurveComponent::yToDb(double y, juce::Rectangle<float> plot) noexcept
{
    const double h = std::max(1e-6, static_cast<double>(plot.getHeight()));
    const double norm = (static_cast<double>(plot.getBottom()) - y) / h;
    return kMinDb + norm * (kMaxDb - kMinDb);
}

double TransferCurveComponent::evaluateStaticOutputDb(double inputDb) const noexcept
{
    const int mode = static_cast<int>(std::lround(apvts_.getRawParameterValue(plugin::param_ids::kMode)->load()));
    if (mode == 0) // Clean v1
    {
        const double thresh = static_cast<double>(apvts_.getRawParameterValue(plugin::param_ids::kThreshold)->load());
        const double ratio  = static_cast<double>(apvts_.getRawParameterValue(plugin::param_ids::kRatio)->load());
        const double knee   = static_cast<double>(apvts_.getRawParameterValue(plugin::param_ids::kKnee)->load());
        return vtt::clean_v1::computeStaticOutputDb(inputDb, thresh, ratio, knee);
    }
    if (mode == 1) // FET nominal curve (steady-state feedback law with fixed -18 dBFS reference & input drive)
    {
        static constexpr double kFetRatios[4] = {4.0, 8.0, 12.0, 20.0};
        const int rIdx = std::clamp(static_cast<int>(std::lround(apvts_.getRawParameterValue(plugin::param_ids::kFetRatio)->load())), 0, 3);
        const double r = kFetRatios[rIdx];
        const double inDrive = static_cast<double>(apvts_.getRawParameterValue(plugin::param_ids::kFetInput)->load());
        const double effThresh = -18.0 - inDrive;
        const double gr = (1.0 - 1.0 / r) * std::max(0.0, inputDb - effThresh);
        return inputDb - gr;
    }

    // Opto nominal wide-knee progressive curve
    const double amount = static_cast<double>(apvts_.getRawParameterValue(plugin::param_ids::kOptoAmount)->load()) * 0.01;
    const bool limit    = apvts_.getRawParameterValue(plugin::param_ids::kOptoLimit)->load() >= 0.5f;
    const double thresh = -6.0 - amount * 36.0; // [-6, -42] dBFS
    const double ratio  = limit ? 10.0 : 3.5;
    const double knee   = 18.0; // Wide opto knee
    return vtt::clean_v1::computeStaticOutputDb(inputDb, thresh, ratio, knee);
}

juce::Point<float> TransferCurveComponent::getThresholdHandlePos(juce::Rectangle<float> plot) const noexcept
{
    const double thresh = static_cast<double>(apvts_.getRawParameterValue(plugin::param_ids::kThreshold)->load());
    const double outDb  = evaluateStaticOutputDb(thresh);
    return {static_cast<float>(dbToX(thresh, plot)), static_cast<float>(dbToY(outDb, plot))};
}

juce::Point<float> TransferCurveComponent::getRatioHandlePos(juce::Rectangle<float> plot) const noexcept
{
    const double thresh = static_cast<double>(apvts_.getRawParameterValue(plugin::param_ids::kThreshold)->load());
    // Place ratio handle safely above threshold, avoiding division by zero near 0 dBFS
    const double handleXDb = (thresh <= -10.0)
                                 ? std::min(-2.0, thresh + 18.0)
                                 : std::min(0.0, thresh + std::max(4.0, (0.0 - thresh) * 0.65));
    const double clampedX  = std::clamp(handleXDb, thresh + 2.0, 0.0);
    const double outDb     = evaluateStaticOutputDb(clampedX);
    return {static_cast<float>(dbToX(clampedX, plot)), static_cast<float>(dbToY(outDb, plot))};
}

double TransferCurveComponent::computeRatioFromHandlePoint(double threshDb, double handleXDb, double handleYDb) noexcept
{
    const double dx = handleXDb - threshDb;
    if (dx < 2.0)
        return 1.0;

    const double dy    = std::clamp(handleYDb - threshDb, dx / 20.0, dx);
    const double slope = std::clamp(dy / dx, 1.0 / 20.0, 1.0);
    return std::clamp(1.0 / slope, 1.0, 20.0);
}

void TransferCurveComponent::paint(juce::Graphics& g)
{
    const auto bounds = getLocalBounds().toFloat();
    g.setColour(palette::kPanel);
    g.fillRoundedRectangle(bounds, 6.0f);
    g.setColour(palette::kHairline);
    g.drawRoundedRectangle(bounds.reduced(0.5f), 6.0f, 1.0f);

    const auto plot = getPlotBounds();
    const int mode  = static_cast<int>(std::lround(apvts_.getRawParameterValue(plugin::param_ids::kMode)->load()));

    // Header label
    g.setColour(palette::kIvoryDim);
    g.setFont(juce::Font(juce::FontOptions(11.0f, juce::Font::bold)));
    const juce::String title = (mode == 0) ? "TRANSFER CURVE  |  STATIC vs LIVE"
                               : (mode == 1) ? "FET TRANSFER  |  FEEDBACK NOMINAL"
                                             : "OPTO TRANSFER  |  NOMINAL vs MEASURED";
    g.drawText(title, juce::Rectangle<float>(plot.getX(), 5.0f, plot.getWidth(), 16.0f), juce::Justification::left);

    // Plot interior background
    g.setColour(palette::kBg);
    g.fillRect(plot);

    // Grid lines (-60 to 0 dB every 12 dB)
    g.setFont(juce::Font(juce::FontOptions(9.5f, juce::Font::plain)));
    for (int db = -60; db <= 0; db += 12)
    {
        const float x = static_cast<float>(dbToX(db, plot));
        const float y = static_cast<float>(dbToY(db, plot));

        g.setColour((db == -12 || db == -24 || db == -36) ? palette::kGridMajor : palette::kGrid);
        g.drawVerticalLine(static_cast<int>(std::lround(x)), plot.getY(), plot.getBottom());
        g.drawHorizontalLine(static_cast<int>(std::lround(y)), plot.getX(), plot.getRight());

        // Axis labels
        g.setColour(palette::kMuted);
        g.drawText(juce::String(db),
                   juce::Rectangle<float>(2.0f, y - 6.0f, 28.0f, 12.0f),
                   juce::Justification::right);
        g.drawText(juce::String(db),
                   juce::Rectangle<float>(x - 14.0f, plot.getBottom() + 4.0f, 28.0f, 14.0f),
                   juce::Justification::centred);
    }

    // 1:1 Reference diagonal
    g.setColour(palette::kHairline.brighter(0.18f));
    {
        const float dashes[2] = {4.0f, 4.0f};
        juce::Line<float> diag(plot.getBottomLeft(), plot.getTopRight());
        g.drawDashedLine(diag, dashes, 2, 1.0f);
    }

    // Clean mode knee region shading + threshold guide
    if (mode == 0)
    {
        const double thresh = static_cast<double>(apvts_.getRawParameterValue(plugin::param_ids::kThreshold)->load());
        const double knee   = static_cast<double>(apvts_.getRawParameterValue(plugin::param_ids::kKnee)->load());

        if (knee > 0.05)
        {
            const float x0 = static_cast<float>(dbToX(std::clamp(thresh - 0.5 * knee, kMinDb, kMaxDb), plot));
            const float x1 = static_cast<float>(dbToX(std::clamp(thresh + 0.5 * knee, kMinDb, kMaxDb), plot));
            g.setColour(palette::kSlateFill.withAlpha(0.14f));
            g.fillRect(juce::Rectangle<float>(x0, plot.getY(), std::max(1.0f, x1 - x0), plot.getHeight()));
        }

        const float tx = static_cast<float>(dbToX(thresh, plot));
        g.setColour(palette::kSlate.withAlpha(0.45f));
        g.drawVerticalLine(static_cast<int>(std::lround(tx)), plot.getY(), plot.getBottom());
    }

    // Static transfer curve derived directly from DSP
    juce::Path curvePath;
    constexpr int kSteps = 120;
    for (int i = 0; i <= kSteps; ++i)
    {
        const double inDb  = kMinDb + (kMaxDb - kMinDb) * (static_cast<double>(i) / kSteps);
        const double outDb = std::clamp(evaluateStaticOutputDb(inDb), kMinDb, kMaxDb);
        const float px     = static_cast<float>(dbToX(inDb, plot));
        const float py     = static_cast<float>(dbToY(outDb, plot));
        if (i == 0)
            curvePath.startNewSubPath(px, py);
        else
            curvePath.lineTo(px, py);
    }

    // Subtle shaded area between 1:1 diagonal and static curve (static GR zone)
    juce::Path grZonePath = curvePath;
    grZonePath.lineTo(plot.getTopRight());
    grZonePath.lineTo(plot.getBottomLeft());
    grZonePath.closeSubPath();
    g.setColour(palette::kCopperFill.withAlpha(0.14f));
    g.fillPath(grZonePath);

    g.setColour(palette::kIvory);
    g.strokePath(curvePath, juce::PathStrokeType(2.0f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));

    // Measured trail (especially informative in Opto mode where memory shifts instantaneous curve)
    if (trailCount_ > 0)
    {
        for (size_t i = 0; i < trailCount_; ++i)
        {
            const size_t idx = (trailWriteIdx_ + kMeasuredTrailLen - 1 - i) % kMeasuredTrailLen;
            const auto pt    = measuredTrail_[idx];
            const float px   = static_cast<float>(dbToX(pt.x, plot));
            const float py   = static_cast<float>(dbToY(pt.y, plot));
            const float alpha = 0.55f * (1.0f - static_cast<float>(i) / static_cast<float>(kMeasuredTrailLen));
            g.setColour(palette::kCopperBright.withAlpha(alpha));
            g.fillEllipse(px - 2.2f, py - 2.2f, 4.4f, 4.4f);
        }
    }

    // Live detected level marker vs instantaneous smoothed GR
    if (liveDetectorDb_ > -59.5f)
    {
        const double detDb       = static_cast<double>(liveDetectorDb_);
        const double staticOutDb = std::clamp(evaluateStaticOutputDb(detDb), kMinDb, kMaxDb);
        const double liveOutDb   = std::clamp(detDb - static_cast<double>(liveSmoothedGrDb_), kMinDb, kMaxDb);

        const float lx        = static_cast<float>(dbToX(detDb, plot));
        const float yDiag     = static_cast<float>(dbToY(detDb, plot));
        const float yStatic   = static_cast<float>(dbToY(staticOutDb, plot));
        const float yInstant  = static_cast<float>(dbToY(liveOutDb, plot));

        // Vertical drop bar showing real instantaneous GR (copper)
        g.setColour(palette::kCopper.withAlpha(0.85f));
        g.drawLine(lx, yDiag, lx, yInstant, 2.0f);

        // Static curve target ring (slate blue)
        g.setColour(palette::kSlateBright);
        g.drawEllipse(lx - 4.5f, yStatic - 4.5f, 9.0f, 9.0f, 1.6f);

        // Instantaneous smoothed operating point (solid copper)
        g.setColour(palette::kCopperBright);
        g.fillEllipse(lx - 4.0f, yInstant - 4.0f, 8.0f, 8.0f);
    }

    // Interactive handles in Clean mode
    if (mode == 0)
    {
        const auto thPt = getThresholdHandlePos(plot);
        const auto rtPt = getRatioHandlePos(plot);

        const bool thHi = (activeDrag_ == DragTarget::Threshold || hoverTarget_ == DragTarget::Threshold);
        const bool rtHi = (activeDrag_ == DragTarget::Ratio || hoverTarget_ == DragTarget::Ratio);

        // Threshold handle (slate blue ring + ivory core)
        g.setColour(thHi ? palette::kSlateBright : palette::kSlate);
        g.fillEllipse(thPt.x - 6.0f, thPt.y - 6.0f, 12.0f, 12.0f);
        g.setColour(palette::kBg);
        g.fillEllipse(thPt.x - 2.5f, thPt.y - 2.5f, 5.0f, 5.0f);

        // Ratio handle (copper diamond/circle above threshold)
        g.setColour(rtHi ? palette::kCopperBright : palette::kCopper);
        g.fillEllipse(rtPt.x - 5.5f, rtPt.y - 5.5f, 11.0f, 11.0f);
        g.setColour(palette::kBg);
        g.fillEllipse(rtPt.x - 2.2f, rtPt.y - 2.2f, 4.4f, 4.4f);

        // Compact numeric readout badge inside top-left of plot
        const float th = apvts_.getRawParameterValue(plugin::param_ids::kThreshold)->load();
        const float rt = apvts_.getRawParameterValue(plugin::param_ids::kRatio)->load();
        const float kn = apvts_.getRawParameterValue(plugin::param_ids::kKnee)->load();

        const juce::String badge = "TH " + juce::String(th, 1) + " dB   "
                                   + juce::String(rt, 1) + ":1   KN " + juce::String(kn, 1) + " dB";
        g.setColour(palette::kPanel.withAlpha(0.86f));
        g.fillRoundedRectangle(plot.getX() + 6.0f, plot.getY() + 6.0f, 206.0f, 18.0f, 3.0f);
        g.setColour(palette::kIvoryDim);
        g.setFont(juce::Font(juce::FontOptions(10.0f, juce::Font::plain)));
        g.drawText(badge,
                   juce::Rectangle<float>(plot.getX() + 10.0f, plot.getY() + 6.0f, 198.0f, 18.0f),
                   juce::Justification::left);
    }
    else if (mode == 1)
    {
        static constexpr const char* kRatioLabels[4] = {"4:1", "8:1", "12:1", "20:1"};
        const int rIdx  = std::clamp(static_cast<int>(std::lround(apvts_.getRawParameterValue(plugin::param_ids::kFetRatio)->load())), 0, 3);
        const float atk = apvts_.getRawParameterValue(plugin::param_ids::kFetAttackUs)->load();
        const float rel = apvts_.getRawParameterValue(plugin::param_ids::kFetReleaseMs)->load();
        const juce::String badge = juce::String("FET ") + kRatioLabels[rIdx]
                                   + "   ATK " + juce::String(static_cast<int>(std::lround(atk))) + " us   REL "
                                   + juce::String(static_cast<int>(std::lround(rel))) + " ms";
        g.setColour(palette::kPanel.withAlpha(0.86f));
        g.fillRoundedRectangle(plot.getX() + 6.0f, plot.getY() + 6.0f, 224.0f, 18.0f, 3.0f);
        g.setColour(palette::kIvoryDim);
        g.setFont(juce::Font(juce::FontOptions(10.0f, juce::Font::plain)));
        g.drawText(badge,
                   juce::Rectangle<float>(plot.getX() + 10.0f, plot.getY() + 6.0f, 216.0f, 18.0f),
                   juce::Justification::left);
    }
    else
    {
        const float amt = apvts_.getRawParameterValue(plugin::param_ids::kOptoAmount)->load();
        const float tm  = apvts_.getRawParameterValue(plugin::param_ids::kOptoTime)->load();
        const bool lim  = apvts_.getRawParameterValue(plugin::param_ids::kOptoLimit)->load() >= 0.5f;
        const juce::String badge = juce::String("OPTO ") + (lim ? "LIMIT" : "COMP")
                                   + "   AMT " + juce::String(amt, 0) + "%   TIME " + juce::String(tm, 2) + "x";
        g.setColour(palette::kPanel.withAlpha(0.86f));
        g.fillRoundedRectangle(plot.getX() + 6.0f, plot.getY() + 6.0f, 224.0f, 18.0f, 3.0f);
        g.setColour(palette::kIvoryDim);
        g.setFont(juce::Font(juce::FontOptions(10.0f, juce::Font::plain)));
        g.drawText(badge,
                   juce::Rectangle<float>(plot.getX() + 10.0f, plot.getY() + 6.0f, 216.0f, 18.0f),
                   juce::Justification::left);
    }

    // Plot border
    g.setColour(palette::kHairline);
    g.drawRect(plot, 1.0f);
}

void TransferCurveComponent::mouseMove(const juce::MouseEvent& e)
{
    const int mode = static_cast<int>(std::lround(apvts_.getRawParameterValue(plugin::param_ids::kMode)->load()));
    if (mode != 0)
    {
        hoverTarget_ = DragTarget::None;
        setMouseCursor(juce::MouseCursor::NormalCursor);
        return;
    }

    const auto plot = getPlotBounds();
    const auto pt   = e.position;
    const auto thPt = getThresholdHandlePos(plot);
    const auto rtPt = getRatioHandlePos(plot);

    if (pt.getDistanceFrom(thPt) <= 13.0f)
    {
        hoverTarget_ = DragTarget::Threshold;
        setMouseCursor(juce::MouseCursor::DraggingHandCursor);
    }
    else if (pt.getDistanceFrom(rtPt) <= 13.0f)
    {
        hoverTarget_ = DragTarget::Ratio;
        setMouseCursor(juce::MouseCursor::UpDownResizeCursor);
    }
    else
    {
        hoverTarget_ = DragTarget::None;
        setMouseCursor(juce::MouseCursor::NormalCursor);
    }
}

void TransferCurveComponent::mouseDown(const juce::MouseEvent& e)
{
    const int mode = static_cast<int>(std::lround(apvts_.getRawParameterValue(plugin::param_ids::kMode)->load()));
    if (mode != 0)
        return;

    const auto plot = getPlotBounds();
    const auto pt   = e.position;
    const auto thPt = getThresholdHandlePos(plot);
    const auto rtPt = getRatioHandlePos(plot);

    dragStartPos_ = pt;

    if (pt.getDistanceFrom(thPt) <= 14.0f)
    {
        activeDrag_     = DragTarget::Threshold;
        dragStartValue_ = static_cast<double>(apvts_.getRawParameterValue(plugin::param_ids::kThreshold)->load());
        beginGesture(plugin::param_ids::kThreshold);
    }
    else if (pt.getDistanceFrom(rtPt) <= 14.0f)
    {
        activeDrag_     = DragTarget::Ratio;
        dragStartValue_ = static_cast<double>(apvts_.getRawParameterValue(plugin::param_ids::kRatio)->load());
        ratioHandleXDb_ = xToDb(static_cast<double>(rtPt.x), plot);
        beginGesture(plugin::param_ids::kRatio);
    }
    else if (plot.contains(pt))
    {
        // Clicking directly near the threshold line drags threshold
        activeDrag_     = DragTarget::Threshold;
        dragStartValue_ = std::clamp(xToDb(static_cast<double>(pt.x), plot), kMinDb, kMaxDb);
        beginGesture(plugin::param_ids::kThreshold);
        setParamPlain(plugin::param_ids::kThreshold, static_cast<float>(dragStartValue_));
    }
}

void TransferCurveComponent::mouseDrag(const juce::MouseEvent& e)
{
    if (activeDrag_ == DragTarget::None)
        return;

    const auto plot   = getPlotBounds();
    const double fine = e.mods.isShiftDown() ? 0.2 : 1.0;

    if (activeDrag_ == DragTarget::Threshold)
    {
        const double deltaX = static_cast<double>(e.position.x - dragStartPos_.x) * fine;
        const double dDb    = (deltaX / std::max(1.0, static_cast<double>(plot.getWidth()))) * (kMaxDb - kMinDb);
        const double newTh  = std::clamp(dragStartValue_ + dDb, kMinDb, kMaxDb);
        setParamPlain(plugin::param_ids::kThreshold, static_cast<float>(newTh));
    }
    else if (activeDrag_ == DragTarget::Ratio)
    {
        const double thresh = static_cast<double>(apvts_.getRawParameterValue(plugin::param_ids::kThreshold)->load());
        if (e.mods.isShiftDown())
        {
            const double deltaY = static_cast<double>(e.position.y - dragStartPos_.y);
            const double newR   = std::clamp(dragStartValue_ + deltaY * 0.03, 1.0, 20.0);
            setParamPlain(plugin::param_ids::kRatio, static_cast<float>(newR));
        }
        else
        {
            const double handleYDb = std::clamp(yToDb(static_cast<double>(e.position.y), plot), kMinDb, kMaxDb);
            const double newR      = computeRatioFromHandlePoint(thresh, ratioHandleXDb_, handleYDb);
            setParamPlain(plugin::param_ids::kRatio, static_cast<float>(newR));
        }
    }
    repaint();
}

void TransferCurveComponent::mouseUp(const juce::MouseEvent&)
{
    if (activeDrag_ == DragTarget::Threshold)
        endGesture(plugin::param_ids::kThreshold);
    else if (activeDrag_ == DragTarget::Ratio)
        endGesture(plugin::param_ids::kRatio);

    activeDrag_ = DragTarget::None;
}

void TransferCurveComponent::mouseDoubleClick(const juce::MouseEvent& e)
{
    const int mode = static_cast<int>(std::lround(apvts_.getRawParameterValue(plugin::param_ids::kMode)->load()));
    if (mode != 0)
        return;

    const auto plot = getPlotBounds();
    const auto pt   = e.position;
    if (pt.getDistanceFrom(getRatioHandlePos(plot)) <= 16.0f)
        resetParamToDefault(plugin::param_ids::kRatio);
    else if (pt.getDistanceFrom(getThresholdHandlePos(plot)) <= 16.0f)
        resetParamToDefault(plugin::param_ids::kThreshold);
    else if (plot.contains(pt))
        resetParamToDefault(plugin::param_ids::kKnee);
}

void TransferCurveComponent::mouseWheelMove(const juce::MouseEvent& e, const juce::MouseWheelDetails& wheel)
{
    const int mode = static_cast<int>(std::lround(apvts_.getRawParameterValue(plugin::param_ids::kMode)->load()));
    if (mode != 0 || !getPlotBounds().contains(e.position))
        return;

    const double step  = e.mods.isShiftDown() ? 0.25 : 1.5;
    const double curKn = static_cast<double>(apvts_.getRawParameterValue(plugin::param_ids::kKnee)->load());
    const double next  = std::clamp(curKn + static_cast<double>(wheel.deltaY) * step * 4.0, 0.0, 24.0);

    beginGesture(plugin::param_ids::kKnee);
    setParamPlain(plugin::param_ids::kKnee, static_cast<float>(next));
    endGesture(plugin::param_ids::kKnee);
    repaint();
}

void TransferCurveComponent::beginGesture(const char* paramId)
{
    if (auto* p = apvts_.getParameter(paramId))
        p->beginChangeGesture();
}

void TransferCurveComponent::endGesture(const char* paramId)
{
    if (auto* p = apvts_.getParameter(paramId))
        p->endChangeGesture();
}

void TransferCurveComponent::setParamPlain(const char* paramId, float plainVal)
{
    if (auto* p = apvts_.getParameter(paramId))
        p->setValueNotifyingHost(p->convertTo0to1(plainVal));
}

void TransferCurveComponent::resetParamToDefault(const char* paramId)
{
    if (auto* p = apvts_.getParameter(paramId))
    {
        p->beginChangeGesture();
        p->setValueNotifyingHost(p->getDefaultValue());
        p->endChangeGesture();
    }
}

} // namespace vtt::ui
