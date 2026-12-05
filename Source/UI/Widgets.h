#pragma once
#include <juce_audio_processors/juce_audio_processors.h>
#include "Look.h"

namespace ui
{
inline juce::Colour accentOf (const juce::Component& c)
{
    if (auto* l = dynamic_cast<Look*> (&c.getLookAndFeel())) return l->accent;
    return col::accent;
}

//==============================================================================
// Perilla con tarjeta, valor y etiqueta (como en la propuesta)
class Knob : public juce::Component
{
public:
    using Formatter = std::function<juce::String (float)>;

    Knob (juce::AudioProcessorValueTreeState& s, const juce::String& id, const juce::String& labelText, Formatter f)
        : state (s), label (labelText), fmt (std::move (f))
    {
        slider.setSliderStyle (juce::Slider::RotaryHorizontalVerticalDrag);
        slider.setTextBoxStyle (juce::Slider::NoTextBox, false, 0, 0);
        slider.setRotaryParameters (juce::MathConstants<float>::pi * 1.25f, juce::MathConstants<float>::pi * 2.75f, true);
        slider.setMouseDragSensitivity (220);
        slider.setVelocityBasedMode (false);
        slider.onValueChange = [this] { repaint (valueArea); };
        addAndMakeVisible (slider);
        setOpaque (true);
        attach (id);
    }

    void attach (const juce::String& id)
    {
        att.reset();
        paramId = id;
        att = std::make_unique<juce::AudioProcessorValueTreeState::SliderAttachment> (state, id, slider);
        if (auto* p = state.getParameter (id))
            slider.setDoubleClickReturnValue (true, p->convertFrom0to1 (p->getDefaultValue()));
        slider.setTooltip (label + u8 (" \xc2\xb7 doble clic para restablecer"));
        repaint();
    }

    void setLabel (const juce::String& l) { label = l; repaint(); }

    void paint (juce::Graphics& g) override
    {
        g.fillAll (col::bg);
        auto b = getLocalBounds().toFloat().reduced (0.5f);
        g.setColour (col::panel); g.fillRoundedRectangle (b, 10.0f);
        g.setColour (col::outline); g.drawRoundedRectangle (b, 10.0f, 1.0f);
        g.setColour (col::text); g.setFont (monoFont (14.0f));
        g.drawText (fmt ((float) slider.getValue()), valueArea, juce::Justification::centred);
        g.setColour (col::dim); g.setFont (uiFont (10.5f));
        g.drawFittedText (upper (label), labelArea, juce::Justification::centred, 1, 0.8f);
    }

    void resized() override
    {
        auto b = getLocalBounds().reduced (6, 12);
        const int k = std::min (80, b.getHeight() - 44);
        slider.setBounds (b.removeFromTop (k).withSizeKeepingCentre (k, k));
        b.removeFromTop (6);
        valueArea = b.removeFromTop (18);
        b.removeFromTop (4);
        labelArea = b.removeFromTop (14);
    }

    juce::Slider slider;
    juce::String paramId;

private:
    juce::AudioProcessorValueTreeState& state;
    juce::String label;
    Formatter fmt;
    std::unique_ptr<juce::AudioProcessorValueTreeState::SliderAttachment> att;
    juce::Rectangle<int> valueArea, labelArea;
};

//==============================================================================
// Botones segmentados ligados a un parámetro de opciones (o booleano)
class Segmented : public juce::Component, public juce::SettableTooltipClient
{
public:
    Segmented (juce::AudioProcessorValueTreeState& s, juce::StringArray labelsIn, bool smallIn = false)
        : state (s), labels (std::move (labelsIn)), small (smallIn) {}

    void attach (const juce::String& id)
    {
        att.reset();
        param = state.getParameter (id);
        if (param == nullptr) return;
        att = std::make_unique<juce::ParameterAttachment> (*param, [this] (float v) { current = juce::roundToInt (v); repaint(); }, state.undoManager);
        att->sendInitialUpdate();
    }

    void paint (juce::Graphics& g) override
    {
        const int n = labels.size();
        const float gap = 6.0f, w = ((float) getWidth() - gap * (n - 1)) / n;
        const auto acc = accentOf (*this);
        for (int i = 0; i < n; ++i)
        {
            auto r = juce::Rectangle<float> (i * (w + gap), 0.0f, w, (float) getHeight()).reduced (0.5f);
            const bool on = i == current;
            g.setColour (on ? acc : col::card); g.fillRoundedRectangle (r, 6.0f);
            g.setColour (on ? acc : col::outline2); g.drawRoundedRectangle (r, 6.0f, 1.0f);
            g.setColour (on ? col::ink : juce::Colour (0xffb4b6bb));
            g.setFont (uiFont (small ? 11.0f : 12.0f, on));
            g.drawText (labels[i], r, juce::Justification::centred);
        }
    }

    void mouseDown (const juce::MouseEvent& e) override
    {
        if (att == nullptr) return;
        const int i = juce::jlimit (0, labels.size() - 1, (int) (e.position.x / ((float) getWidth() / labels.size())));
        att->setValueAsCompleteGesture ((float) i);
    }

private:
    juce::AudioProcessorValueTreeState& state;
    juce::StringArray labels;
    bool small;
    juce::RangedAudioParameter* param = nullptr;
    std::unique_ptr<juce::ParameterAttachment> att;
    int current = 0;
};

//==============================================================================
// Botón de texto con el estilo del plugin
class FlatButton : public juce::Button
{
public:
    explicit FlatButton (const juce::String& t, bool outlinedAccent = false) : juce::Button (t), accentStyle (outlinedAccent) {}
    std::function<void (juce::Graphics&, juce::Rectangle<float>, juce::Colour)> icon;
    bool active = false;

    void paintButton (juce::Graphics& g, bool over, bool down) override
    {
        auto b = getLocalBounds().toFloat().reduced (0.5f);
        const auto acc = accentOf (*this);
        const auto fg = accentStyle ? acc : (active ? col::text : (over ? col::text : col::dim));
        g.setColour (active ? col::cardHi : (accentStyle ? col::bg.withAlpha (0.0f) : col::card));
        if (down) g.setColour (col::cardHi);
        g.fillRoundedRectangle (b, 6.0f);
        g.setColour (accentStyle ? acc : col::outline2);
        g.drawRoundedRectangle (b, 6.0f, 1.0f);
        auto content = b.reduced (10.0f, 0.0f);
        if (icon != nullptr)
        {
            if (getButtonText().isEmpty()) { icon (g, b.withSizeKeepingCentre (14, 14), fg); return; }
            icon (g, content.removeFromLeft (14).withSizeKeepingCentre (14, 14), fg);
            content.removeFromLeft (8);
        }
        g.setColour (fg);
        g.setFont (uiFont (13.0f, accentStyle || active));
        g.drawText (getButtonText(), content, icon != nullptr ? juce::Justification::centredLeft : juce::Justification::centred);
    }

private:
    bool accentStyle;
};
} // namespace ui
