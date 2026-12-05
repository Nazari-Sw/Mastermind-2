// Mide loudness y distorsión de cada modo del Maximizer con el mismo Threshold
#include "PluginProcessor.h"
#include "Presets.h"
using namespace juce;
static void setP (MastermindAudioProcessor& p, const String& id, float v)
{ auto* r = p.apvts.getParameter (id); r->setValueNotifyingHost (r->convertTo0to1 (v)); }

// THD (%) de un seno de frecuencia f en la señal x (Goertzel sobre armónicos 2..10)
static double thd (const std::vector<float>& x, double sr, double f)
{
    auto power = [&] (double fr) {
        const double w = 2 * mm::kPi * fr / sr, c = 2 * std::cos (w); double s1 = 0, s2 = 0;
        for (size_t i = 0; i < x.size(); ++i) {
            const double win = 0.5 - 0.5 * std::cos (2 * mm::kPi * i / (x.size() - 1));
            const double s = x[i] * win + c * s1 - s2; s2 = s1; s1 = s; }
        return s1 * s1 + s2 * s2 - c * s1 * s2; };
    const double p1 = power (f); double ph = 0;
    for (int h = 2; h <= 10; ++h) if (h * f < sr / 2) ph += power (h * f);
    return 100.0 * std::sqrt (ph / p1);
}

int main()
{
    ScopedJuceInitialiser_GUI init;
    const double sr = 48000.0; const int bs = 512;
    const char* modes[] = { "Transparente", "Punch", "Club" };
    for (float thr : { -4.0f, -8.0f })
    {
        std::cout << "== Threshold " << thr << " dB ==" << std::endl;
        for (int m = 0; m < 3; ++m)
        {
            // música sintética
            double lufs, grAvg = 0; int grN = 0;
            {
                MastermindAudioProcessor p; p.prepareToPlay (sr, bs);
                for (int k = 0; k < mm::NumModules; ++k) setP (p, mm::moduleOnId (k), k == mm::Max ? 1.f : 0.f);
                setP (p, "os", 1); setP (p, "max_mode", (float) m); setP (p, "max_thr", thr); setP (p, "max_ceil", -1.0f);
                Random r (5); AudioBuffer<float> b (2, bs); MidiBuffer mi; long n = 0;
                for (int blk = 0; blk < (int) (12 * sr / bs); ++blk)
                {
                    for (int i = 0; i < bs; ++i, ++n)
                    {
                        const double t = n / sr, beat = std::fmod (t, 0.5);
                        const float kick = (float) (std::exp (-beat * 14.0) * std::sin (2 * mm::kPi * (48 + 90 * std::exp (-beat * 35.0)) * beat));
                        const float bass = 0.25f * (float) std::sin (2 * mm::kPi * 55 * t) * (float) (beat > 0.12 ? 1.0 : beat / 0.12);
                        const float pad = 0.08f * (float) (std::sin (2 * mm::kPi * 330 * t) + std::sin (2 * mm::kPi * 440 * t));
                        const float hat = (std::fmod (t, 0.125) < 0.015 ? 0.25f : 0.02f) * (r.nextFloat() * 2 - 1);
                        b.setSample (0, i, 0.55f * kick + bass + pad + hat); b.setSample (1, i, 0.55f * kick + bass + pad * 0.9f + hat * 0.7f);
                    }
                    p.processBlock (b, mi);
                    if (n > sr * 2) { grAvg += p.maxi->grDb.load(); ++grN; }
                }
                lufs = p.outI.load();
            }
            // senos: 60 Hz y 1 kHz a -6 dBFS
            double th[2];
            const double freqs[2] = { 60.0, 1000.0 };
            for (int fi = 0; fi < 2; ++fi)
            {
                MastermindAudioProcessor p; p.prepareToPlay (sr, bs);
                for (int k = 0; k < mm::NumModules; ++k) setP (p, mm::moduleOnId (k), k == mm::Max ? 1.f : 0.f);
                setP (p, "os", 1); setP (p, "max_mode", (float) m); setP (p, "max_thr", thr); setP (p, "max_ceil", -1.0f);
                AudioBuffer<float> b (2, bs); MidiBuffer mi; long n = 0; std::vector<float> out;
                for (int blk = 0; blk < (int) (4 * sr / bs); ++blk)
                {
                    for (int i = 0; i < bs; ++i, ++n) { const float v = 0.5f * (float) std::sin (2 * mm::kPi * freqs[fi] * n / sr); b.setSample (0, i, v); b.setSample (1, i, v); }
                    p.processBlock (b, mi);
                    if (n > sr * 2) for (int i = 0; i < bs; ++i) out.push_back (b.getSample (0, i));
                }
                th[fi] = thd (out, sr, freqs[fi]);
            }
            printf ("  %-13s LUFS %6.2f   GR medio %5.2f dB   THD 60 Hz %6.2f%%   THD 1 kHz %6.2f%%\n", modes[m], lufs, grAvg / grN, th[0], th[1]);
        }
    }
}
