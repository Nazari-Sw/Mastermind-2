#pragma once
#include <juce_audio_processors/juce_audio_processors.h>

namespace mm
{
constexpr const char* kVersion = "2.0.0";

// Módulos de la cadena. El orden de procesamiento lo decide el usuario (se guarda aparte).
enum ModuleId { EQ = 0, Dyn, Exc, Img, Low, Clip, Max, NumModules };

inline const char* moduleName (int m)
{
    static const char* n[] = { "EQ", "Dynamics", "Exciter", "Imager", "Low End", "Clipper", "Maximizer" };
    return n[m];
}
inline const char* moduleDescription (int m)
{
    static const char* d[] = { "EQ de 6 bandas con modo estéreo / mid / side",
                               "Compresión multibanda de 3 bandas",
                               "Armónicos por banda",
                               "Ancho estéreo por banda",
                               "Foco mono y control del sub",
                               "Recorta transientes antes del limitador",
                               "Limitador final con techo de true peak" };
    return d[m];
}
inline const char* moduleOnId (int m)
{
    static const char* ids[] = { "eq_on", "dyn_on", "exc_on", "img_on", "low_on", "clip_on", "max_on" };
    return ids[m];
}

constexpr int kNumEqBands = 6;
inline juce::String eqId (int band, const char* what) { return "eq" + juce::String (band + 1) + "_" + what; }

inline juce::AudioProcessorValueTreeState::ParameterLayout createLayout()
{
    using namespace juce;
    AudioProcessorValueTreeState::ParameterLayout L;
    int v = 1;

    auto fl = [&] (const String& id, const String& name, float lo, float hi, float def, const String& unit, float skewCentre = 0.0f, int decimals = 1)
    {
        NormalisableRange<float> r (lo, hi);
        if (skewCentre > 0.0f) r.setSkewForCentre (skewCentre);
        L.add (std::make_unique<AudioParameterFloat> (ParameterID { id, v }, name, r, def,
            AudioParameterFloatAttributes().withLabel (unit)
                .withStringFromValueFunction ([decimals] (float x, int) { return String (x, decimals); })));
    };
    auto bl = [&] (const String& id, const String& name, bool def)
    { L.add (std::make_unique<AudioParameterBool> (ParameterID { id, v }, name, def)); };
    auto ch = [&] (const String& id, const String& name, StringArray opts, int def)
    { L.add (std::make_unique<AudioParameterChoice> (ParameterID { id, v }, name, opts, def)); };

    // Globales
    fl ("in_gain",  "Entrada", -24.0f, 24.0f, 0.0f, "dB");
    fl ("out_gain", "Salida",  -24.0f, 24.0f, 0.0f, "dB");
    bl ("bypass", "Bypass", false);
    bl ("match",  "Igualar volumen", true);
    bl ("delta",  "Delta", false);
    ch ("os", "Oversampling", { "1x", "2x", "4x" }, 1);
    ch ("target", "Objetivo", { "Club", "Streaming" }, 0);

    for (int m = 0; m < NumModules; ++m)
        bl (moduleOnId (m), String (moduleName (m)) + " On", true);

    // EQ: banda 1 = low shelf, 2-5 = campana, 6 = high shelf
    const float eqF[] = { 80.0f, 200.0f, 800.0f, 2500.0f, 6000.0f, 12000.0f };
    for (int b = 0; b < kNumEqBands; ++b)
    {
        const String n = "EQ " + String (b + 1) + " ";
        fl (eqId (b, "freq"), n + "Frecuencia", 20.0f, 20000.0f, eqF[b], "Hz", 1000.0f, 0);
        fl (eqId (b, "gain"), n + "Ganancia", -12.0f, 12.0f, 0.0f, "dB");
        fl (eqId (b, "q"),    n + "Q", 0.3f, 6.0f, (b == 0 || b == kNumEqBands - 1) ? 0.7f : 1.0f, "", 1.2f, 2);
        ch (eqId (b, "ms"),   n + "Canal", { "Estereo", "Mid", "Side" }, 0);
    }
    fl ("eq_lowcut", "EQ Low cut", 10.0f, 200.0f, 10.0f, "Hz", 40.0f, 0);

    // Dynamics multibanda
    fl ("dyn_xlo", "Dyn Cruce bajo", 40.0f, 600.0f, 120.0f, "Hz", 150.0f, 0);
    fl ("dyn_xhi", "Dyn Cruce alto", 1000.0f, 12000.0f, 4000.0f, "Hz", 4000.0f, 0);
    fl ("dyn_thr_lo",  "Dyn Umbral graves", -40.0f, 0.0f, -18.0f, "dB");
    fl ("dyn_thr_mid", "Dyn Umbral medios", -40.0f, 0.0f, -18.0f, "dB");
    fl ("dyn_thr_hi",  "Dyn Umbral agudos", -40.0f, 0.0f, -18.0f, "dB");
    fl ("dyn_ratio", "Dyn Ratio", 1.0f, 10.0f, 2.0f, ":1", 3.0f);
    fl ("dyn_att",   "Dyn Ataque", 0.1f, 100.0f, 10.0f, "ms", 10.0f);
    fl ("dyn_rel",   "Dyn Release", 10.0f, 1000.0f, 150.0f, "ms", 150.0f, 0);
    fl ("dyn_mix",   "Dyn Mix", 0.0f, 100.0f, 100.0f, "%", 0.0f, 0);

    // Exciter
    fl ("exc_lo",  "Exc Graves", 0.0f, 100.0f, 0.0f, "%", 0.0f, 0);
    fl ("exc_mid", "Exc Medios", 0.0f, 100.0f, 20.0f, "%", 0.0f, 0);
    fl ("exc_hi",  "Exc Agudos", 0.0f, 100.0f, 15.0f, "%", 0.0f, 0);
    ch ("exc_mode", "Exc Modo", { "Tape", "Tube", "Warm" }, 0);
    fl ("exc_mix", "Exc Mix", 0.0f, 100.0f, 100.0f, "%", 0.0f, 0);

    // Imager
    fl ("img_lo",  "Img Graves", 0.0f, 200.0f, 100.0f, "%", 0.0f, 0);
    fl ("img_mid", "Img Medios", 0.0f, 200.0f, 105.0f, "%", 0.0f, 0);
    fl ("img_hi",  "Img Agudos", 0.0f, 200.0f, 120.0f, "%", 0.0f, 0);
    fl ("img_xlo", "Img Cruce bajo", 60.0f, 800.0f, 200.0f, "Hz", 200.0f, 0);
    fl ("img_xhi", "Img Cruce alto", 1500.0f, 12000.0f, 4000.0f, "Hz", 4000.0f, 0);

    // Low End
    fl ("low_mono",   "Low Mono bajo", 0.0f, 300.0f, 120.0f, "Hz", 0.0f, 0);
    fl ("low_weight", "Low Peso del sub", -6.0f, 6.0f, 0.0f, "dB");
    fl ("low_wfreq",  "Low Frecuencia sub", 30.0f, 120.0f, 55.0f, "Hz", 0.0f, 0);
    fl ("low_punch",  "Low Punch", 0.0f, 100.0f, 0.0f, "%", 0.0f, 0);

    // Clipper
    fl ("clip_drive", "Clip Drive", 0.0f, 12.0f, 1.5f, "dB");
    fl ("clip_ceil",  "Clip Techo", -6.0f, 0.0f, -0.5f, "dB");
    fl ("clip_knee",  "Clip Suavidad", 0.0f, 100.0f, 50.0f, "%", 0.0f, 0);

    // Maximizer
    fl ("max_thr",   "Max Threshold", -24.0f, 0.0f, -4.0f, "dB");
    fl ("max_ceil",  "Max Ceiling", -3.0f, 0.0f, -1.0f, "dB");
    fl ("max_char",  "Max Caracter", 0.0f, 10.0f, 4.0f, "");
    fl ("max_trans", "Max Transientes", 0.0f, 100.0f, 0.0f, "%", 0.0f, 0);
    ch ("max_mode",  "Max Modo", { "Transparente", "Punch", "Club" }, 1);
    fl ("max_link",  "Max Link estereo", 0.0f, 100.0f, 75.0f, "%", 0.0f, 0);

    return L;
}
} // namespace mm
