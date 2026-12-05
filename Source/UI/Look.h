#pragma once
#include <juce_gui_basics/juce_gui_basics.h>
#include "BinaryData.h"

namespace ui
{
namespace col
{
    const juce::Colour bg       { 0xff0e0f11 };
    const juce::Colour panel    { 0xff121316 };
    const juce::Colour card     { 0xff17191c };
    const juce::Colour cardHi   { 0xff24272c };
    const juce::Colour outline  { 0xff23262b };
    const juce::Colour outline2 { 0xff2e3238 };
    const juce::Colour track    { 0xff2a2d33 };
    const juce::Colour knobFace { 0xff1c1e22 };
    const juce::Colour text     { 0xffe8e6e1 };
    const juce::Colour dim      { 0xff8c8f96 };
    const juce::Colour wave     { 0xff3b414a };
    const juce::Colour cool     { 0xff5a6070 };
    const juce::Colour accent   { 0xfff2a541 };
    const juce::Colour ink      { 0xff141413 };   // texto sobre el acento
}

struct Fonts
{
    Fonts()
    {
        regular = juce::Typeface::createSystemTypefaceFor (BinaryData::InterRegular_ttf, BinaryData::InterRegular_ttfSize);
        semi    = juce::Typeface::createSystemTypefaceFor (BinaryData::InterSemiBold_ttf, BinaryData::InterSemiBold_ttfSize);
        mono    = juce::Typeface::createSystemTypefaceFor (BinaryData::JetBrainsMonoSemiBold_ttf, BinaryData::JetBrainsMonoSemiBold_ttfSize);
    }
    juce::Typeface::Ptr regular, semi, mono;
};

inline juce::Font uiFont (float h, bool semibold = false)
{
    juce::SharedResourcePointer<Fonts> f;
    return juce::Font (semibold ? f->semi : f->regular).withHeight (h);
}
inline juce::Font monoFont (float h)
{
    juce::SharedResourcePointer<Fonts> f;
    return juce::Font (f->mono).withHeight (h);
}
inline juce::String u8 (const char* s) { return juce::String::fromUTF8 (s); }

// Mayúsculas que también convierten las vocales con tilde y la ñ
inline juce::String upper (const juce::String& s)
{
    juce::String r = s.toUpperCase();
    const juce::juce_wchar lo[] = { 0xe1, 0xe9, 0xed, 0xf3, 0xfa, 0xf1, 0xfc };
    const juce::juce_wchar up[] = { 0xc1, 0xc9, 0xcd, 0xd3, 0xda, 0xd1, 0xdc };
    for (int i = 0; i < 7; ++i) r = r.replaceCharacter (lo[i], up[i]);
    return r;
}

// Formato de valores: signo menos tipográfico, como en la propuesta
inline juce::String fmtNum (float v, int dec, bool plus = false)
{
    juce::String s = juce::String (std::abs (v), dec);
    if (v < -0.00049f && s != juce::String (0.0f, dec)) return u8 ("\xe2\x88\x92") + s;
    return (plus && v > 0.00049f ? "+" : "") + s;
}
inline juce::String fmtHz (float v)
{
    return v >= 1000.0f ? fmtNum (v / 1000.0f, v >= 10000.0f ? 1 : 2) + " kHz" : juce::String (juce::roundToInt (v)) + " Hz";
}

class Look : public juce::LookAndFeel_V4
{
public:
    Look()
    {
        setColour (juce::PopupMenu::backgroundColourId, col::card);
        setColour (juce::PopupMenu::textColourId, col::text);
        setColour (juce::PopupMenu::highlightedBackgroundColourId, col::cardHi);
        setColour (juce::PopupMenu::highlightedTextColourId, col::accent);
        setColour (juce::ComboBox::backgroundColourId, col::card);
        setColour (juce::ComboBox::outlineColourId, col::outline2);
        setColour (juce::ComboBox::textColourId, col::text);
        setColour (juce::TooltipWindow::backgroundColourId, col::cardHi);
        setColour (juce::TooltipWindow::textColourId, col::text);
        setColour (juce::TooltipWindow::outlineColourId, col::outline2);
    }

    juce::Font getPopupMenuFont() override { return uiFont (14.0f); }
    juce::Font getComboBoxFont (juce::ComboBox&) override { return uiFont (13.0f); }

    void drawRotarySlider (juce::Graphics& g, int x, int y, int w, int h, float pos,
                           float startA, float endA, juce::Slider& s) override
    {
        juce::ignoreUnused (s);
        const auto b = juce::Rectangle<float> ((float) x, (float) y, (float) w, (float) h).reduced (4.0f);
        const float r = std::min (b.getWidth(), b.getHeight()) * 0.5f;
        const auto c = b.getCentre();
        const float stroke = r * 0.14f, ar = r - stroke * 0.5f;

        juce::Path bgArc; bgArc.addCentredArc (c.x, c.y, ar, ar, 0.0f, startA, endA, true);
        g.setColour (col::track);
        g.strokePath (bgArc, juce::PathStrokeType (stroke, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));

        const float a = startA + pos * (endA - startA);
        if (pos > 0.002f)
        {
            juce::Path v; v.addCentredArc (c.x, c.y, ar, ar, 0.0f, startA, a, true);
            g.setColour (accent);
            g.strokePath (v, juce::PathStrokeType (stroke, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
        }
        const float fr = r * 0.65f;
        g.setColour (col::knobFace);
        g.fillEllipse (c.x - fr, c.y - fr, fr * 2, fr * 2);
        g.setColour (juce::Colour (0xff33373d));
        g.drawEllipse (c.x - fr, c.y - fr, fr * 2, fr * 2, 1.0f);
        const auto p1 = c.getPointOnCircumference (fr * 0.25f, a), p2 = c.getPointOnCircumference (fr * 0.8f, a);
        g.setColour (col::text);
        g.drawLine ({ p1, p2 }, 2.5f);
    }

    void drawComboBox (juce::Graphics& g, int w, int h, bool, int, int, int, int, juce::ComboBox&) override
    {
        const auto b = juce::Rectangle<float> (0, 0, (float) w, (float) h).reduced (0.5f);
        g.setColour (col::card); g.fillRoundedRectangle (b, 6.0f);
        g.setColour (col::outline2); g.drawRoundedRectangle (b, 6.0f, 1.0f);
        juce::Path arrow;
        const float ax = (float) w - 18.0f, ay = (float) h * 0.5f;
        arrow.startNewSubPath (ax - 4, ay - 2); arrow.lineTo (ax, ay + 2); arrow.lineTo (ax + 4, ay - 2);
        g.setColour (col::dim); g.strokePath (arrow, juce::PathStrokeType (1.5f));
    }
    void positionComboBoxText (juce::ComboBox& box, juce::Label& label) override
    {
        label.setBounds (8, 1, box.getWidth() - 30, box.getHeight() - 2);
        label.setFont (getComboBoxFont (box));
    }

    void drawLinearSlider (juce::Graphics& g, int x, int y, int w, int h, float, float, float,
                           const juce::Slider::SliderStyle, juce::Slider& s) override
    {
        // Slider compacto del pie: "Entrada 0.0 dB", se arrastra horizontalmente
        const auto b = juce::Rectangle<float> ((float) x, (float) y, (float) w, (float) h).reduced (0.5f);
        g.setColour (col::card); g.fillRoundedRectangle (b, 6.0f);
        const float frac = (float) s.valueToProportionOfLength (s.getValue());
        const float mid = (float) s.valueToProportionOfLength (0.0);
        auto fill = b.reduced (2.0f);
        const float x0 = fill.getX() + fill.getWidth() * std::min (frac, mid), x1 = fill.getX() + fill.getWidth() * std::max (frac, mid);
        if (x1 - x0 > 1.0f)
        {
            g.setColour (accent.withAlpha (0.25f));
            g.fillRoundedRectangle (x0, fill.getY(), x1 - x0, fill.getHeight(), 4.0f);
        }
        g.setColour (col::outline2); g.drawRoundedRectangle (b, 6.0f, 1.0f);
        auto t = b.reduced (10.0f, 0.0f);
        g.setColour (col::dim); g.setFont (uiFont (12.0f));
        g.drawText (s.getName(), t, juce::Justification::centredLeft);
        g.setColour (col::text); g.setFont (monoFont (12.0f));
        g.drawText (fmtNum ((float) s.getValue(), 1, true) + " dB", t, juce::Justification::centredRight);
    }

    void drawToggleButton (juce::Graphics& g, juce::ToggleButton& b, bool over, bool) override
    {
        const auto box = juce::Rectangle<float> (2.0f, (float) b.getHeight() * 0.5f - 8.0f, 16.0f, 16.0f);
        g.setColour (b.getToggleState() ? accent : col::card);
        g.fillRoundedRectangle (box, 3.5f);
        g.setColour (b.getToggleState() ? accent : (over ? col::dim : col::outline2));
        g.drawRoundedRectangle (box, 3.5f, 1.0f);
        if (b.getToggleState())
        {
            juce::Path tick;
            tick.startNewSubPath (box.getX() + 4, box.getCentreY()); tick.lineTo (box.getX() + 7, box.getCentreY() + 3);
            tick.lineTo (box.getRight() - 4, box.getY() + 5);
            g.setColour (col::ink); g.strokePath (tick, juce::PathStrokeType (1.8f));
        }
        g.setColour (b.getToggleState() ? col::text : col::dim);
        g.setFont (uiFont (12.5f));
        g.drawText (b.getButtonText(), b.getLocalBounds().withTrimmedLeft (26), juce::Justification::centredLeft);
    }

    juce::Colour accent = col::accent;
};
} // namespace ui
