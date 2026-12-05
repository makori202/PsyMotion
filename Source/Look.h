#pragma once
#include <juce_gui_basics/juce_gui_basics.h>

namespace ui {

inline juce::Colour bg()       { return juce::Colour (0xff0d0b14); }
inline juce::Colour panel()    { return juce::Colour (0xff17141f); }
inline juce::Colour panel2()   { return juce::Colour (0xff201c2b); }
inline juce::Colour line()     { return juce::Colour (0xff332d42); }
inline juce::Colour text()     { return juce::Colour (0xffe8e2f2); }
inline juce::Colour dim()      { return juce::Colour (0xff8f86a3); }
inline juce::Colour accent()   { return juce::Colour (0xffb5ff3b); }   // acid green

inline juce::Colour laneColour (int i)
{
    static const juce::uint32 c[] = { 0xffb5ff3b, 0xff3bf0ff, 0xffff3bd2, 0xffffb13b, 0xff8a7bff, 0xff3bff9a, 0xffff5a5a, 0xfff4ff6b };
    return juce::Colour (c[i & 7]);
}

inline juce::Font font (float h, bool bold = false)
{
    return juce::Font (juce::FontOptions (h, bold ? juce::Font::bold : juce::Font::plain));
}

class Look : public juce::LookAndFeel_V4
{
public:
    Look()
    {
        setColour (juce::ResizableWindow::backgroundColourId, bg());
        setColour (juce::Label::textColourId, text());
        setColour (juce::ComboBox::backgroundColourId, panel2());
        setColour (juce::ComboBox::outlineColourId, line());
        setColour (juce::ComboBox::textColourId, text());
        setColour (juce::ComboBox::arrowColourId, dim());
        setColour (juce::PopupMenu::backgroundColourId, panel2());
        setColour (juce::PopupMenu::textColourId, text());
        setColour (juce::PopupMenu::highlightedBackgroundColourId, accent().withAlpha (0.25f));
        setColour (juce::PopupMenu::highlightedTextColourId, text());
        setColour (juce::TextButton::buttonColourId, panel2());
        setColour (juce::TextButton::buttonOnColourId, accent().withAlpha (0.35f));
        setColour (juce::TextButton::textColourOffId, text());
        setColour (juce::TextButton::textColourOnId, text());
        setColour (juce::ToggleButton::textColourId, text());
        setColour (juce::ToggleButton::tickColourId, accent());
        setColour (juce::ToggleButton::tickDisabledColourId, dim());
        setColour (juce::Slider::textBoxTextColourId, text());
        setColour (juce::Slider::textBoxOutlineColourId, juce::Colours::transparentBlack);
        setColour (juce::Slider::textBoxBackgroundColourId, juce::Colours::transparentBlack);
        setColour (juce::Slider::trackColourId, accent());
        setColour (juce::Slider::backgroundColourId, line());
        setColour (juce::Slider::thumbColourId, text());
        setColour (juce::Slider::rotarySliderFillColourId, accent());
        setColour (juce::Slider::rotarySliderOutlineColourId, line());
        setColour (juce::TooltipWindow::backgroundColourId, panel2());
        setColour (juce::TooltipWindow::textColourId, text());
    }

    void drawRotarySlider (juce::Graphics& g, int x, int y, int w, int h, float pos, float a0, float a1, juce::Slider& s) override
    {
        auto r = juce::Rectangle<float> ((float) x, (float) y, (float) w, (float) h).reduced (4.0f);
        const float rad = juce::jmin (r.getWidth(), r.getHeight()) * 0.5f;
        const auto c = r.getCentre();
        const float ang = a0 + pos * (a1 - a0);
        const auto col = s.findColour (juce::Slider::rotarySliderFillColourId);

        juce::Path track; track.addCentredArc (c.x, c.y, rad - 2, rad - 2, 0, a0, a1, true);
        g.setColour (line()); g.strokePath (track, juce::PathStrokeType (3.0f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
        juce::Path val; val.addCentredArc (c.x, c.y, rad - 2, rad - 2, 0, a0, ang, true);
        g.setColour (col); g.strokePath (val, juce::PathStrokeType (3.0f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));

        g.setColour (panel2()); g.fillEllipse (c.x - rad * 0.62f, c.y - rad * 0.62f, rad * 1.24f, rad * 1.24f);
        juce::Path tick; tick.addRoundedRectangle (-1.5f, -rad * 0.6f, 3.0f, rad * 0.35f, 1.5f);
        g.setColour (text()); g.fillPath (tick, juce::AffineTransform::rotation (ang).translated (c.x, c.y));
    }

    void drawButtonBackground (juce::Graphics& g, juce::Button& b, const juce::Colour&, bool over, bool down) override
    {
        auto r = b.getLocalBounds().toFloat().reduced (0.5f);
        auto base = b.getToggleState() ? b.findColour (juce::TextButton::buttonOnColourId) : b.findColour (juce::TextButton::buttonColourId);
        if (over) base = base.brighter (0.15f);
        if (down) base = base.brighter (0.3f);
        g.setColour (base); g.fillRoundedRectangle (r, 5.0f);
        g.setColour (b.getToggleState() ? accent() : line()); g.drawRoundedRectangle (r, 5.0f, 1.0f);
    }

    juce::Font getTextButtonFont (juce::TextButton&, int h) override { return font (juce::jmin (14.0f, (float) h * 0.55f), true); }
    juce::Font getComboBoxFont (juce::ComboBox&) override { return font (13.0f); }
    juce::Font getPopupMenuFont() override { return font (14.0f); }
    juce::Font getLabelFont (juce::Label&) override { return font (12.5f); }
};

} // namespace ui
