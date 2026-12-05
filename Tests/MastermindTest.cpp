// Pruebas offline de Mastermind 2: calibración del medidor, techo del limitador,
// latencia, estabilidad numérica y captura de la interfaz.
#include "PluginProcessor.h"
#include "PluginEditor.h"
#include "Presets.h"

using namespace juce;

static int failures = 0;
static void check (bool ok, const String& what)
{
    std::cout << (ok ? "  OK    " : "  FALLA ") << what << std::endl;
    if (! ok) ++failures;
}

static void setP (MastermindAudioProcessor& p, const String& id, float v)
{
    auto* r = p.apvts.getParameter (id);
    r->setValueNotifyingHost (r->convertTo0to1 (v));
}

static void allModules (MastermindAudioProcessor& p, bool on)
{
    for (int m = 0; m < mm::NumModules; ++m) setP (p, mm::moduleOnId (m), on ? 1.0f : 0.0f);
}

struct Run
{
    float maxAbs = 0; bool finite = true; std::vector<float> outL;
};

template <typename Gen>
static Run run (MastermindAudioProcessor& p, double sr, double seconds, Gen gen, bool keep = false)
{
    Run r;
    const int bs = 512;
    AudioBuffer<float> buf (2, bs);
    MidiBuffer midi;
    const long total = (long) (seconds * sr);
    long t = 0;
    while (t < total)
    {
        const int n = (int) std::min<long> (bs, total - t);
        AudioBuffer<float> b (buf.getArrayOfWritePointers(), 2, n);
        for (int i = 0; i < n; ++i) { float l, rr; gen (t + i, l, rr); b.setSample (0, i, l); b.setSample (1, i, rr); }
        p.processBlock (b, midi);
        for (int i = 0; i < n; ++i)
        {
            const float l = b.getSample (0, i), rr = b.getSample (1, i);
            if (! std::isfinite (l) || ! std::isfinite (rr)) r.finite = false;
            if (t + i > (long) (0.5 * sr)) r.maxAbs = std::max (r.maxAbs, std::max (std::abs (l), std::abs (rr)));
            if (keep) r.outL.push_back (l);
        }
        t += n;
    }
    return r;
}

int main (int argc, char** argv)
{
    ScopedJuceInitialiser_GUI init;
    const double sr = 48000.0;
    Random rnd (1234);

    std::cout << "== Medidor de loudness ==" << std::endl;
    {
        MastermindAudioProcessor p; p.prepareToPlay (sr, 512);
        allModules (p, false); setP (p, "os", 0);
        auto sine = [&] (long i, float& l, float& r) { l = r = 0.1f * std::sin (2.0 * mm::kPi * 1000.0 * i / sr); };
        run (p, sr, 10.0, sine);
        std::cout << "  1 kHz -20 dBFS estereo -> integrado " << p.outI.load() << " LUFS, short-term " << p.outS.load() << std::endl;
        check (std::abs (p.outI.load() + 20.0f) < 0.15f, "1 kHz a -20 dBFS mide -20 LUFS");
    }

    std::cout << "== Latencia (impulso) ==" << std::endl;
    for (int os = 0; os < 3; ++os)
    {
        MastermindAudioProcessor p; p.prepareToPlay (sr, 512);
        allModules (p, false); setP (p, "os", (float) os);
        setP (p, mm::moduleOnId (mm::Max), 1.0f); setP (p, "max_thr", 0.0f);
        run (p, sr, 0.05, [] (long, float& l, float& r) { l = r = 0; });   // aplica el oversampling
        const int lat = p.getLatencySamples();
        auto res = run (p, sr, 0.5, [] (long i, float& l, float& r) { l = r = (i == 1000 ? 0.5f : 0.0f); }, true);
        int peakIdx = 0; float pk = 0;
        for (size_t i = 0; i < res.outL.size(); ++i) if (std::abs (res.outL[i]) > pk) { pk = std::abs (res.outL[i]); peakIdx = (int) i; }
        std::cout << "  OS " << (1 << os) << "x: latencia reportada " << lat << ", pico en " << (peakIdx - 1000) << std::endl;
        check (std::abs ((peakIdx - 1000) - lat) <= 1, "latencia correcta con oversampling " + String (1 << os) + "x");
    }

    std::cout << "== Techo del limitador y estabilidad ==" << std::endl;
    for (int preset = 0; preset < mm::presetNames().size(); ++preset)
        for (int os = 0; os < 3; ++os)
        {
            MastermindAudioProcessor p; p.prepareToPlay (sr, 512);
            mm::applyPreset (p, preset); setP (p, "os", (float) os); setP (p, "in_gain", 6.0f);
            // "música" sintética: bombo, bajo, ruido con transientes, a nivel alto
            auto gen = [&] (long i, float& l, float& r)
            {
                const double t = i / sr, beat = std::fmod (t, 0.5);
                const float kick = (float) (std::exp (-beat * 18.0) * std::sin (2.0 * mm::kPi * (50.0 + 80.0 * std::exp (-beat * 30.0)) * beat));
                const float bass = 0.4f * (float) std::sin (2.0 * mm::kPi * 55.0 * t);
                const float hat = (std::fmod (t, 0.125) < 0.02 ? 0.5f : 0.05f) * (rnd.nextFloat() * 2 - 1);
                l = 0.9f * kick + bass + hat; r = 0.9f * kick + bass + 0.8f * hat;
            };
            auto res = run (p, sr, 4.0, gen);
            const float ceil = mm::dbToGain (p.apvts.getRawParameterValue ("max_ceil")->load());
            check (res.finite && res.maxAbs <= ceil + 1e-4f,
                   mm::presetNames()[preset] + " OS " + String (1 << os) + "x: pico " + String (mm::gainToDb (res.maxAbs), 2)
                   + " dB (techo " + String (mm::gainToDb (ceil), 2) + "), LUFS " + String (p.outS.load(), 1)
                   + ", TP " + String (p.truePeak.load(), 2));
        }

    std::cout << "== Silencio, ruido a fondo de escala y onda cuadrada ==" << std::endl;
    {
        MastermindAudioProcessor p; p.prepareToPlay (sr, 512);
        mm::applyPreset (p, 4); setP (p, "os", 2);
        auto a = run (p, sr, 1.0, [] (long, float& l, float& r) { l = r = 0; });
        auto b = run (p, sr, 1.0, [&] (long, float& l, float& r) { l = rnd.nextFloat() * 2 - 1; r = rnd.nextFloat() * 2 - 1; });
        auto c = run (p, sr, 1.0, [] (long i, float& l, float& r) { l = r = ((i / 40) % 2) ? 1.0f : -1.0f; });
        auto d = run (p, sr, 1.0, [] (long, float& l, float& r) { l = r = 1e-30f; });
        check (a.finite && a.maxAbs < 1e-6f, "silencio entra, silencio sale");
        check (b.finite && c.finite && d.finite, "sin NaN/Inf con ruido, cuadrada y denormales");
    }

    std::cout << "== Bypass con volumen igualado y Delta ==" << std::endl;
    {
        MastermindAudioProcessor p; p.prepareToPlay (sr, 512);
        allModules (p, false); setP (p, "os", 1);
        auto sine = [&] (long i, float& l, float& r) { l = r = 0.25f * std::sin (2.0 * mm::kPi * 440.0 * i / sr); };
        setP (p, "delta", 1.0f);
        auto dres = run (p, sr, 2.0, sine);
        std::cout << "  cadena vacia en Delta: residuo " << mm::gainToDb (dres.maxAbs) << " dB" << std::endl;
        check (dres.maxAbs < 0.01f, "Delta con la cadena vacia casi cancela (dry alineado)");
    }

    // Captura de la interfaz
    if (argc > 1)
    {
        MastermindAudioProcessor p; p.prepareToPlay (sr, 512);
        mm::applyPreset (p, 1);
        auto gen = [&] (long i, float& l, float& r)
        {
            const double t = i / sr, beat = std::fmod (t, 0.5);
            const float kick = (float) (std::exp (-beat * 18.0) * std::sin (2.0 * mm::kPi * (50.0 + 80.0 * std::exp (-beat * 30.0)) * beat));
            const float pad = 0.15f * (float) (std::sin (2.0 * mm::kPi * 220.0 * t) + std::sin (2.0 * mm::kPi * 330.0 * t + 0.4));
            const float hat = (std::fmod (t, 0.125) < 0.02 ? 0.3f : 0.03f) * (rnd.nextFloat() * 2 - 1);
            l = 0.7f * kick + pad + hat; r = 0.7f * kick + pad * 0.8f + hat * 0.6f;
        };
        std::unique_ptr<AudioProcessorEditor> ed (p.createEditor());
        auto* content = ed->getChildComponent (0);
        const String modules[] = { "max", "eq", "dyn", "img", "exc", "low", "clip" };
        const int sel[] = { mm::Max, mm::EQ, mm::Dyn, mm::Img, mm::Exc, mm::Low, mm::Clip };
        for (int k = 0; k < 7; ++k)
        {
            // simula unos segundos de audio con la interfaz recibiendo datos
            for (int s = 0; s < 30; ++s)
            {
                run (p, sr, 0.27, gen);
                MessageManager::getInstance()->runDispatchLoopUntil (5);
            }
            // selecciona el módulo haciendo clic en su recuadro de la cadena
            for (auto* c : content->getChildren())
                if (auto* t = dynamic_cast<ChainTile*> (c))
                    if (t->module == sel[k] && t->onSelect) t->onSelect (sel[k]);
            for (int s = 0; s < 10; ++s) { run (p, sr, 0.1, gen); MessageManager::getInstance()->runDispatchLoopUntil (40); }
            auto img = content->createComponentSnapshot (content->getLocalBounds(), true, 1.0f);
            File f (String (argv[1]) + "_" + modules[k] + ".png");
            f.deleteFile();
            FileOutputStream os (f);
            PNGImageFormat().writeImageToStream (img, os);
            std::cout << "  captura: " << f.getFullPathName() << std::endl;
        }
    }

    std::cout << (failures == 0 ? "TODO OK" : String (failures) + " FALLAS") << std::endl;
    return failures == 0 ? 0 : 1;
}
