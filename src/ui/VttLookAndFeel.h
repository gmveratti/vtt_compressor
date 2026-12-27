#pragma once

#include <juce_gui_basics/juce_gui_basics.h>

namespace vtt::ui
{

namespace palette
{
inline const juce::Colour kBg           = juce::Colour(0xFF15171A);
inline const juce::Colour kPanel        = juce::Colour(0xFF1C1F24);
inline const juce::Colour kSurface      = juce::Colour(0xFF23272E);
inline const juce::Colour kSurfaceHover = juce::Colour(0xFF2B3038);
inline const juce::Colour kHairline     = juce::Colour(0xFF313741);
inline const juce::Colour kGrid         = juce::Colour(0xFF262B33);
inline const juce::Colour kGridMajor    = juce::Colour(0xFF343B46);

inline const juce::Colour kCopper       = juce::Colour(0xFFD67B44);
inline const juce::Colour kCopperBright = juce::Colour(0xFFED965F);
inline const juce::Colour kCopperFill   = juce::Colour(0x3AD67B44);

inline const juce::Colour kSlate        = juce::Colour(0xFF6E90AC);
inline const juce::Colour kSlateBright  = juce::Colour(0xFF8EB3D1);
inline const juce::Colour kSlateFill    = juce::Colour(0x2A6E90AC);

inline const juce::Colour kIvory        = juce::Colour(0xFFEDE9E0);
inline const juce::Colour kIvoryDim     = juce::Colour(0xFFA9A49A);
inline const juce::Colour kMuted        = juce::Colour(0xFF706C65);
inline const juce::Colour kWarn         = juce::Colour(0xFFD9A04A);
} // namespace palette

class VttLookAndFeel final : public juce::LookAndFeel_V4
{
public:
    VttLookAndFeel()
    {
        setColour(juce::ResizableWindow::backgroundColourId, palette::kBg);
        setColour(juce::Label::textColourId, palette::kIvory);
        setColour(juce::TextButton::buttonColourId, palette::kSurface);
        setColour(juce::TextButton::buttonOnColourId, palette::kCopper);
        setColour(juce::TextButton::textColourOffId, palette::kIvoryDim);
        setColour(juce::TextButton::textColourOnId, palette::kBg);
        setColour(juce::ComboBox::backgroundColourId, palette::kSurface);
        setColour(juce::ComboBox::outlineColourId, palette::kHairline);
        setColour(juce::ComboBox::textColourId, palette::kIvory);
        setColour(juce::ComboBox::arrowColourId, palette::kIvoryDim);
        setColour(juce::PopupMenu::backgroundColourId, palette::kPanel);
        setColour(juce::PopupMenu::textColourId, palette::kIvory);
        setColour(juce::PopupMenu::highlightedBackgroundColourId, palette::kCopper);
        setColour(juce::PopupMenu::highlightedTextColourId, palette::kBg);
        setColour(juce::TextEditor::backgroundColourId, palette::kBg);
        setColour(juce::TextEditor::textColourId, palette::kIvory);
        setColour(juce::TextEditor::outlineColourId, palette::kCopper);
    }

    void drawRotarySlider(juce::Graphics& g,
                          int x,
                          int y,
                          int width,
                          int height,
                          float sliderPosProportional,
                          float rotaryStartAngle,
                          float rotaryEndAngle,
                          juce::Slider& slider) override
    {
        const auto bounds = juce::Rectangle<float>(static_cast<float>(x), static_cast<float>(y),
                                                   static_cast<float>(width), static_cast<float>(height)).reduced(3.0f);
        const float radius = std::min(bounds.getWidth(), bounds.getHeight()) * 0.5f;
        const auto centre  = bounds.getCentre();
        const float arcR   = radius - 2.5f;
        const float angle  = rotaryStartAngle + sliderPosProportional * (rotaryEndAngle - rotaryStartAngle);

        const bool isEnabled = slider.isEnabled();
        const auto accent    = slider.findColour(juce::Slider::rotarySliderFillColourId).isTransparent()
                                   ? palette::kCopper
                                   : slider.findColour(juce::Slider::rotarySliderFillColourId);

        // Background track arc
        juce::Path bgArc;
        bgArc.addCentredArc(centre.x, centre.y, arcR, arcR, 0.0f, rotaryStartAngle, rotaryEndAngle, true);
        g.setColour(palette::kHairline.withAlpha(isEnabled ? 1.0f : 0.4f));
        g.strokePath(bgArc, juce::PathStrokeType(2.4f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));

        // Active value arc
        juce::Path valArc;
        valArc.addCentredArc(centre.x, centre.y, arcR, arcR, 0.0f, rotaryStartAngle, angle, true);
        g.setColour(accent.withAlpha(isEnabled ? 1.0f : 0.35f));
        g.strokePath(valArc, juce::PathStrokeType(2.6f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));

        // Matte graphite knob cap
        const float capR = std::max(4.0f, radius - 7.0f);
        g.setColour(palette::kSurface);
        g.fillEllipse(centre.x - capR, centre.y - capR, capR * 2.0f, capR * 2.0f);
        g.setColour(palette::kHairline);
        g.drawEllipse(centre.x - capR, centre.y - capR, capR * 2.0f, capR * 2.0f, 1.0f);

        // Pointer tick
        const float innerR = capR * 0.25f;
        const float outerR = capR * 0.84f;
        const float sinA   = std::sin(angle);
        const float cosA   = -std::cos(angle);
        g.setColour(isEnabled ? palette::kIvory : palette::kMuted);
        g.drawLine(centre.x + sinA * innerR,
                   centre.y + cosA * innerR,
                   centre.x + sinA * outerR,
                   centre.y + cosA * outerR,
                   2.0f);
    }

    void drawButtonBackground(juce::Graphics& g,
                              juce::Button& button,
                              const juce::Colour& backgroundColour,
                              bool shouldDrawButtonAsHighlighted,
                              bool shouldDrawButtonAsDown) override
    {
        auto bounds = button.getLocalBounds().toFloat().reduced(0.5f);
        auto col    = backgroundColour;
        if (button.getToggleState())
            col = button.findColour(juce::TextButton::buttonOnColourId);
        else if (shouldDrawButtonAsDown)
            col = palette::kSurfaceHover.brighter(0.08f);
        else if (shouldDrawButtonAsHighlighted)
            col = palette::kSurfaceHover;

        g.setColour(col);
        g.fillRoundedRectangle(bounds, 4.0f);
        g.setColour(button.getToggleState() ? col.brighter(0.15f) : palette::kHairline);
        g.drawRoundedRectangle(bounds, 4.0f, 1.0f);
    }

    void drawComboBox(juce::Graphics& g,
                      int width,
                      int height,
                      bool,
                      int,
                      int,
                      int,
                      int,
                      juce::ComboBox& box) override
    {
        auto bounds = juce::Rectangle<float>(0.5f, 0.5f, static_cast<float>(width) - 1.0f, static_cast<float>(height) - 1.0f);
        g.setColour(palette::kSurface);
        g.fillRoundedRectangle(bounds, 4.0f);
        g.setColour(palette::kHairline);
        g.drawRoundedRectangle(bounds, 4.0f, 1.0f);

        // Minimal chevron
        const float cx = static_cast<float>(width) - 13.0f;
        const float cy = static_cast<float>(height) * 0.5f;
        juce::Path p;
        p.startNewSubPath(cx - 3.5f, cy - 1.5f);
        p.lineTo(cx, cy + 2.5f);
        p.lineTo(cx + 3.5f, cy - 1.5f);
        g.setColour(box.isEnabled() ? palette::kIvoryDim : palette::kMuted);
        g.strokePath(p, juce::PathStrokeType(1.4f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
    }

    juce::Font getTextButtonFont(juce::TextButton&, int buttonHeight) override
    {
        return juce::Font(juce::FontOptions(std::clamp(buttonHeight * 0.50f, 10.5f, 12.5f), juce::Font::plain));
    }

    juce::Font getComboBoxFont(juce::ComboBox&) override
    {
        return juce::Font(juce::FontOptions(12.0f, juce::Font::plain));
    }
};

} // namespace vtt::ui
