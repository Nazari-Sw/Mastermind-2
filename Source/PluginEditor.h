#pragma once
#include <juce_audio_processors/juce_audio_processors.h>
#include <juce_dsp/juce_dsp.h>
#include "PluginProcessor.h"
#include "UI/Widgets.h"

//==============================================================================
// Un módulo en la barra de la cadena: se selecciona con clic, se arrastra para reordenar,
// y el punto de color lo activa o lo pone en bypass.
class ChainTile : public juce::Component, public juce::DragAndDropTarget, public juce::SettableTooltipClient
{
public:
    ChainTile (MastermindAudioProcessor& p, int moduleIndex);
    void setPosition (int pos, int module);
    void paint (juce::Graphics&) override;
    void mouseDown (const juce::MouseEvent&) override;
    void mouseDrag (const juce::MouseEvent&) override;
    bool isInterestedInDragSource (const SourceDetails&) override { return true; }
    void itemDragEnter (const SourceDetails&) override { dropHover = true; repaint(); }
    void itemDragExit (const SourceDetails&) override { dropHover = false; repaint(); }
    void itemDropped (const SourceDetails&) override;

    std::function<void (int module)> onSelect;
    std::function<void (int fromPos, int toPos)> onMove;
    bool selected = false;
    juce::String info;
    int module = 0, position = 0;

private:
    juce::Rectangle<float> dotArea() const;
    MastermindAudioProcessor& proc;
    std::unique_ptr<juce::ParameterAttachment> onAtt;
    bool isOn = true, dropHover = false, dragging = false;
};

//==============================================================================
// Pantalla central: cambia según el módulo seleccionado
class Display : public juce::Component
{
public:
    explicit Display (MastermindAudioProcessor& p);
    void setModule (int m) { module = m; repaint(); }
    bool pullData();          // lo llama el timer del editor; true si llegaron datos nuevos
    void paint (juce::Graphics&) override;
    void mouseDown (const juce::MouseEvent&) override;
    void mouseDrag (const juce::MouseEvent&) override;
    void mouseUp (const juce::MouseEvent&) override;
    void mouseWheelMove (const juce::MouseEvent&, const juce::MouseWheelDetails&) override;
    void mouseDoubleClick (const juce::MouseEvent&) override;

    int selectedBand = 2;
    std::function<void (int)> onBandSelected;

private:
    float xForFreq (float f, float lo = 20.0f, float hi = 20000.0f) const;
    float freqForX (float x, float lo = 20.0f, float hi = 20000.0f) const;
    float yForDb (float db, float range) const;
    juce::Rectangle<float> plot() const;
    void drawFreqGrid (juce::Graphics&, float lo, float hi);
    void drawSpectrum (juce::Graphics&, float lo, float hi);
    void drawEq (juce::Graphics&);
    void drawHistory (juce::Graphics&, bool clipMode);
    void drawClipCurve (juce::Graphics&);
    void drawImager (juce::Graphics&);
    void drawBands (juce::Graphics&, const char* xloId, const char* xhiId, const float values[3], float maxV,
                    const juce::String& unit, bool fromTop);
    float param (const juce::String& id) const;
    int bandAt (juce::Point<float> p) const;
    juce::Point<float> nodePos (int band) const;

    MastermindAudioProcessor& proc;
    int module = mm::Max;

    static constexpr int fftOrder = 12, fftSize = 1 << fftOrder;
    juce::dsp::FFT fft { fftOrder };
    juce::dsp::WindowingFunction<float> window { (size_t) fftSize, juce::dsp::WindowingFunction<float>::hann };
    std::vector<float> ring = std::vector<float> ((size_t) fftSize, 0.0f), fftData = std::vector<float> ((size_t) fftSize * 2, 0.0f);
    std::vector<float> spec = std::vector<float> ((size_t) fftSize / 2, -120.0f);
    int ringPos = 0, newSamples = 0;

    std::vector<HistoryPoint> history = std::vector<HistoryPoint> (240);
    int histPos = 0;
    std::vector<float> scope = std::vector<float> (2048, 0.0f);
    int scopePos = 0;

    int dragBand = -1;
    juce::Path eqPath[2];
    juce::String eqKey;
};

//==============================================================================
class MeterPanel : public juce::Component
{
public:
    MeterPanel (MastermindAudioProcessor& p);
    void paint (juce::Graphics&) override;
    void resized() override;
    void mouseDown (const juce::MouseEvent&) override;
    void update();

private:
    MastermindAudioProcessor& proc;
    ui::Segmented target;
    float pk[4] { -60, -60, -60, -60 }, hold[4] { -60, -60, -60, -60 };
    int textTick = 0;
    juce::String lastTextKey;
    juce::Rectangle<int> bigArea;
};

//==============================================================================
class MainContent : public juce::Component, public juce::DragAndDropContainer, private juce::Timer
{
public:
    explicit MainContent (MastermindAudioProcessor&);
    ~MainContent() override;
    void paint (juce::Graphics&) override;
    void resized() override;
    std::function<void (float)> onScale;

private:
    void timerCallback() override;
    void selectModule (int m);
    void layoutChain();
    void layoutKnobs();
    void bindEqBand (int band);
    void showSettings();
    void updateTileInfo();
    void setAccent (int idx);
    juce::String moduleSubtitle() const;

    MastermindAudioProcessor& proc;
    ui::Look look;

    juce::Image title, company, two;
    juce::ComboBox presetBox;
    ui::FlatButton assistant { "Asistente", true }, slotA { "A" }, slotB { "B" }, undoBtn { "" }, settingsBtn { "" }, addBtn { "+" };
    juce::OwnedArray<ChainTile> tiles;
    Display display;
    MeterPanel meters;

    // perillas y selectores por módulo
    juce::OwnedArray<ui::Knob> knobs[mm::NumModules];
    std::unique_ptr<ui::Segmented> headerSeg[mm::NumModules];

    juce::Slider inSlider, outSlider;
    std::unique_ptr<juce::AudioProcessorValueTreeState::SliderAttachment> inAtt, outAtt;
    juce::ToggleButton bypassBtn { "Bypass" }, matchBtn, deltaBtn { "Delta" };
    std::unique_ptr<juce::AudioProcessorValueTreeState::ButtonAttachment> bypassAtt, matchAtt, deltaAtt;
    ui::Segmented osSeg;
    juce::TooltipWindow tooltips { this, 600 };

    int selected = mm::Max;
    int lastAssistSerial = 0;
    juce::String status;
    int statusTicks = 0;
    int transactionTicks = 0, idleTicks = 0;
    juce::String lastHeadKey, lastStatus;
    bool eqMsHeader = true;
};

//==============================================================================
class MastermindAudioProcessorEditor : public juce::AudioProcessorEditor
{
public:
    explicit MastermindAudioProcessorEditor (MastermindAudioProcessor&);
    void resized() override;
    void setUiScale (float s);

private:
    MastermindAudioProcessor& proc;
    MainContent content;
    float scale = 1.0f;
};
