#include "Presets.h"
#include "PluginProcessor.h"

using namespace juce;

namespace mm
{
namespace
{
struct Preset
{
    const char* name;
    std::vector<std::pair<const char*, float>> values;   // lo que no aparece vuelve a su valor por defecto
};

const std::vector<Preset>& presets()
{
    static const std::vector<Preset> p = {
        { "Init", {} },
        { "Club Master \xc2\xb7 Techno", {
            { "target", 0 }, { "eq_lowcut", 25 }, { "eq1_freq", 60 }, { "eq1_gain", 1.0f },
            { "eq3_freq", 350 }, { "eq3_gain", -1.0f }, { "eq3_q", 1.2f }, { "eq6_gain", 1.5f },
            { "dyn_thr_lo", -16 }, { "dyn_thr_mid", -20 }, { "dyn_thr_hi", -22 }, { "dyn_ratio", 2.0f },
            { "dyn_att", 15 }, { "dyn_rel", 120 },
            { "exc_lo", 10 }, { "exc_mid", 15 }, { "exc_hi", 20 }, { "exc_mode", 0 },
            { "img_lo", 100 }, { "img_mid", 105 }, { "img_hi", 120 },
            { "low_mono", 120 }, { "low_punch", 25 },
            { "clip_drive", 2.5f }, { "clip_ceil", -0.3f }, { "clip_knee", 40 },
            { "max_thr", -6.0f }, { "max_ceil", -1.0f }, { "max_char", 5.0f }, { "max_mode", 2 }, { "max_link", 75 } } },
        { "Club Master \xc2\xb7 House", {
            { "target", 0 }, { "eq_lowcut", 22 }, { "eq1_freq", 70 }, { "eq1_gain", 1.5f },
            { "eq4_freq", 2800 }, { "eq4_gain", -0.8f }, { "eq6_freq", 11000 }, { "eq6_gain", 2.0f },
            { "dyn_thr_lo", -18 }, { "dyn_thr_mid", -20 }, { "dyn_thr_hi", -20 }, { "dyn_ratio", 1.8f },
            { "exc_mid", 20 }, { "exc_hi", 25 }, { "exc_mode", 1 },
            { "img_mid", 110 }, { "img_hi", 125 }, { "low_mono", 110 }, { "low_weight", 1.0f }, { "low_punch", 15 },
            { "clip_drive", 2.0f }, { "clip_ceil", -0.4f },
            { "max_thr", -5.5f }, { "max_ceil", -1.0f }, { "max_char", 4.5f }, { "max_mode", 1 } } },
        { "Streaming \xc2\xb7 Balanceado", {
            { "target", 1 }, { "eq_lowcut", 20 }, { "eq6_gain", 1.0f },
            { "dyn_thr_lo", -20 }, { "dyn_thr_mid", -22 }, { "dyn_thr_hi", -22 }, { "dyn_ratio", 1.6f },
            { "exc_mid", 10 }, { "exc_hi", 10 }, { "img_hi", 110 }, { "low_mono", 100 },
            { "clip_drive", 0.5f }, { "clip_ceil", -0.5f },
            { "max_thr", -2.0f }, { "max_ceil", -1.0f }, { "max_char", 3.0f }, { "max_mode", 0 } } },
        { "Loud & Wide", {
            { "target", 0 }, { "eq_lowcut", 28 }, { "eq6_gain", 2.5f }, { "eq6_ms", 2 },
            { "dyn_thr_lo", -14 }, { "dyn_thr_mid", -18 }, { "dyn_thr_hi", -20 }, { "dyn_ratio", 2.5f },
            { "exc_mid", 25 }, { "exc_hi", 30 }, { "img_mid", 115 }, { "img_hi", 140 }, { "low_mono", 150 },
            { "low_punch", 30 }, { "clip_drive", 3.5f }, { "clip_ceil", -0.3f },
            { "max_thr", -8.0f }, { "max_ceil", -1.0f }, { "max_char", 6.0f }, { "max_mode", 2 }, { "max_trans", 20 } } },
        { "Glue suave", {
            { "target", 1 }, { "dyn_thr_lo", -24 }, { "dyn_thr_mid", -24 }, { "dyn_thr_hi", -24 }, { "dyn_ratio", 1.4f },
            { "dyn_att", 30 }, { "dyn_rel", 250 }, { "exc_mid", 5 }, { "exc_hi", 5 },
            { "clip_on", 0 }, { "clip_drive", 0.0f }, { "max_thr", -1.5f }, { "max_char", 2.0f }, { "max_mode", 0 } } },
    };
    return p;
}
} // namespace

StringArray presetNames()
{
    StringArray s;
    for (auto& p : presets()) s.add (String::fromUTF8 (p.name));
    return s;
}

void applyPreset (MastermindAudioProcessor& proc, int index)
{
    if (index < 0 || index >= (int) presets().size()) return;
    const auto& pr = presets()[(size_t) index];
    proc.undo.beginNewTransaction();
    static const StringArray keep { "in_gain", "out_gain", "bypass", "match", "delta", "os" };
    for (auto* p : proc.getParameters())
    {
        auto* rp = dynamic_cast<RangedAudioParameter*> (p);
        if (rp == nullptr || keep.contains (rp->getParameterID())) continue;
        float norm = rp->getDefaultValue();
        for (auto& kv : pr.values)
            if (rp->getParameterID() == kv.first) norm = rp->convertTo0to1 (kv.second);
        rp->beginChangeGesture();
        rp->setValueNotifyingHost (norm);
        rp->endChangeGesture();
    }
    proc.setOrder (MastermindAudioProcessor::defaultOrder());
}
} // namespace mm
