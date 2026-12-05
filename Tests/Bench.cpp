#include "PluginProcessor.h"
#include "PluginEditor.h"
#include "Presets.h"
#include <time.h>
#include <thread>
#include <atomic>
using namespace juce;
static void setP (MastermindAudioProcessor& p, const String& id, float v)
{ auto* r = p.apvts.getParameter (id); r->setValueNotifyingHost (r->convertTo0to1 (v)); }
int main()
{
    ScopedJuceInitialiser_GUI init;
    const double sr = 48000.0; const int bs = 512;
    Random rnd (1);
    for (int os = 0; os < 3; ++os)
    {
        MastermindAudioProcessor p; p.prepareToPlay (sr, bs);
        mm::applyPreset (p, 1); setP (p, "os", (float) os);
        AudioBuffer<float> b (2, bs); MidiBuffer m;
        const int blocks = (int) (10.0 * sr / bs);
        auto fill = [&] { for (int c = 0; c < 2; ++c) for (int i = 0; i < bs; ++i) b.setSample (c, i, 0.3f * (rnd.nextFloat() * 2 - 1)); };
        fill(); p.processBlock (b, m);
        double tm[mm::NumModules + 1] = {};
        auto t0 = Time::getHighResolutionTicks();
        for (int k = 0; k < blocks; ++k) { fill(); p.processBlock (b, m); }
        const double total = Time::highResolutionTicksToSeconds (Time::getHighResolutionTicks() - t0);
        std::cout << "OS " << (1 << os) << "x: " << total * 1000 / 10.0 << " ms por segundo de audio (" << total * 10.0 << "% de un nucleo)" << std::endl;
        // por modulo: activar uno solo
        for (int mod = 0; mod < mm::NumModules; ++mod)
        {
            for (int q = 0; q < mm::NumModules; ++q) setP (p, mm::moduleOnId (q), q == mod ? 1.f : 0.f);
            auto t1 = Time::getHighResolutionTicks();
            for (int k = 0; k < blocks / 4; ++k) { fill(); p.processBlock (b, m); }
            std::cout << "   " << mm::moduleName (mod) << ": " << Time::highResolutionTicksToSeconds (Time::getHighResolutionTicks() - t1) * 4 * 10.0 << "%" << std::endl;
        }
        for (int q = 0; q < mm::NumModules; ++q) setP (p, mm::moduleOnId (q), 0.f);
        auto t2 = Time::getHighResolutionTicks();
        for (int k = 0; k < blocks / 4; ++k) { fill(); p.processBlock (b, m); }
        std::cout << "   (sin modulos): " << Time::highResolutionTicksToSeconds (Time::getHighResolutionTicks() - t2) * 4 * 10.0 << "%" << std::endl;
    }
    // Interfaz
    MastermindAudioProcessor p; p.prepareToPlay (sr, bs); mm::applyPreset (p, 1);
    std::unique_ptr<AudioProcessorEditor> ed (p.createEditor());
    auto* content = ed->getChildComponent (0);
    Image img (Image::ARGB, 1200, 760, true);
    for (int k = 0; k < 5; ++k) { Graphics g (img); content->paintEntireComponent (g, false); }
    auto t3 = Time::getHighResolutionTicks();
    const int frames = 60;
    for (int k = 0; k < frames; ++k) { Graphics g (img); content->paintEntireComponent (g, false); }
    std::cout << "UI: pintar todo " << Time::highResolutionTicksToSeconds (Time::getHighResolutionTicks() - t3) * 1000 / frames << " ms por cuadro" << std::endl;
    for (auto* c : content->getChildren())
    {
        if (! c->isVisible()) continue;
        Image ci (Image::ARGB, std::max (1, c->getWidth()), std::max (1, c->getHeight()), true);
        auto t4 = Time::getHighResolutionTicks();
        for (int k = 0; k < 30; ++k) { Graphics g (ci); c->paintEntireComponent (g, false); }
        const double ms = Time::highResolutionTicksToSeconds (Time::getHighResolutionTicks() - t4) * 1000 / 30;
        if (ms > 0.3) std::cout << "   " << typeid (*c).name() << " " << c->getWidth() << "x" << c->getHeight() << ": " << ms << " ms" << std::endl;
    }

    // Costo por cuadro con datos reales
    {
        MastermindAudioProcessor pp; pp.prepareToPlay (sr, bs); mm::applyPreset (pp, 1);
        std::unique_ptr<AudioProcessorEditor> e2 (pp.createEditor());
        auto* ct = e2->getChildComponent (0);
        Display* disp = nullptr; MeterPanel* mp = nullptr;
        for (auto* c : ct->getChildren()) { if (auto* d = dynamic_cast<Display*> (c)) disp = d; if (auto* m = dynamic_cast<MeterPanel*> (c)) mp = m; }
        AudioBuffer<float> b (2, bs); MidiBuffer m; Random r (2); long n = 0;
        auto feed = [&] (int blocks) { for (int k = 0; k < blocks; ++k) {
            for (int i = 0; i < bs; ++i, ++n) { const double t = n / sr, beat = std::fmod (t, 0.5);
                const float kk = (float) (std::exp (-beat * 18.0) * std::sin (6.2831853 * (50.0 + 80.0 * std::exp (-beat * 30.0)) * beat));
                const float x = 0.7f * kk + 0.1f * (r.nextFloat() * 2 - 1); b.setSample (0, i, x); b.setSample (1, i, x * 0.9f); }
            pp.processBlock (b, m); } };
        for (int sel : { mm::Max, mm::EQ, mm::Dyn, mm::Img })
        {
            disp->setModule (sel);
            double tot = 0;
            for (int f = 0; f < 60; ++f)
            {
                feed (3); disp->pullData(); mp->update();
                Image di (Image::ARGB, disp->getWidth(), disp->getHeight(), true);
                auto t0 = Time::getHighResolutionTicks();
                { Graphics g (di); disp->paintEntireComponent (g, false); }
                Image mi (Image::ARGB, mp->getWidth(), mp->getHeight(), true);
                { Graphics g (mi); g.reduceClipRegion (0, 290, mp->getWidth(), mp->getHeight() - 290); mp->paintEntireComponent (g, false); }
                tot += Time::highResolutionTicksToSeconds (Time::getHighResolutionTicks() - t0);
            }
            std::cout << "Cuadro tipico (" << mm::moduleName (sel) << "): " << tot / 60 * 1000 << " ms -> a 30 fps " << tot / 60 * 30 * 100 << "% de un nucleo" << std::endl;
        }
        Image whole (Image::ARGB, 1200, 760, true);
        auto t0 = Time::getHighResolutionTicks();
        for (int k = 0; k < 30; ++k) { Graphics g (whole); ct->paint (g); }
        std::cout << "Fondo principal (antes se redibujaba en cada cuadro): " << Time::highResolutionTicksToSeconds (Time::getHighResolutionTicks() - t0) / 30 * 1000 << " ms" << std::endl;
    }
}
