#pragma once
#include <juce_audio_processors/juce_audio_processors.h>
#include <juce_dsp/juce_dsp.h>
#include "Biquad.h"
#include "../Params.h"

namespace mm
{
using APVTS = juce::AudioProcessorValueTreeState;

// tanh rápida (aproximación racional, error < 1e-4 en todo el rango útil)
inline float fastTanh (float x)
{
    x = juce::jlimit (-4.97f, 4.97f, x);
    return juce::dsp::FastMathApproximations::tanh (x);
}

// Base de todos los módulos. Trabajan en estéreo y a la frecuencia sobremuestreada.
struct Module
{
    virtual ~Module() = default;
    // prepare puede reservar memoria; setSampleRate no (se usa al cambiar el oversampling)
    virtual void prepare (double sampleRate, int maxBlock) { juce::ignoreUnused (maxBlock); setSampleRate (sampleRate); }
    virtual void setSampleRate (double sampleRate) { sr = sampleRate; reset(); }
    virtual void reset() {}
    virtual void process (float* L, float* R, int n) = 0;

    double sr = 44100.0;
};

// Divide en 3 bandas con Linkwitz-Riley de 4º orden. La suma de las bandas es plana (pasa-todo).
struct ThreeBandSplit
{
    juce::dsp::LinkwitzRileyFilter<float> lo, hi, apLow;
    float fLo = -1, fHi = -1;

    void prepare (double sampleRate)
    {
        juce::dsp::ProcessSpec spec { sampleRate, 512, 2 };
        lo.setType (juce::dsp::LinkwitzRileyFilterType::lowpass);
        hi.setType (juce::dsp::LinkwitzRileyFilterType::lowpass);
        apLow.setType (juce::dsp::LinkwitzRileyFilterType::allpass);
        lo.prepare (spec); hi.prepare (spec); apLow.prepare (spec);
        fLo = fHi = -1;
    }
    void setFreqs (float a, float b)
    {
        b = std::max (b, a * 1.5f);
        if (a != fLo) { lo.setCutoffFrequency (a); fLo = a; }
        if (b != fHi) { hi.setCutoffFrequency (b); apLow.setCutoffFrequency (b); fHi = b; }
    }
    void reset() { lo.reset(); hi.reset(); apLow.reset(); }

    inline void split (int ch, float x, float& l, float& m, float& h)
    {
        float rest, lRaw, dummyHigh;
        lo.processSample (ch, x, lRaw, rest);
        hi.processSample (ch, rest, m, h);
        l = apLow.processSample (ch, lRaw);
        juce::ignoreUnused (dummyHigh);
    }
};

//==============================================================================
struct EqModule : Module
{
    explicit EqModule (APVTS& s)
    {
        for (int b = 0; b < kNumEqBands; ++b)
        {
            freq[b] = s.getRawParameterValue (eqId (b, "freq"));
            gain[b] = s.getRawParameterValue (eqId (b, "gain"));
            q[b]    = s.getRawParameterValue (eqId (b, "q"));
            ms[b]   = s.getRawParameterValue (eqId (b, "ms"));
        }
        lowcut = s.getRawParameterValue ("eq_lowcut");
    }

    static BiquadCoeffs design (int band, double sr, float f, float qq, float g)
    {
        if (band == 0)               return BiquadCoeffs::lowShelf (sr, f, qq, g);
        if (band == kNumEqBands - 1) return BiquadCoeffs::highShelf (sr, f, qq, g);
        return BiquadCoeffs::peak (sr, f, qq, g);
    }

    void reset() override
    {
        for (auto& b : filt) for (auto& f : b) f.reset();
        for (auto& f : hp) f.reset();
        for (auto& c : cache) c = { -1, -1, -1 };
        hpCache = -1;
    }

    void process (float* L, float* R, int n) override
    {
        bool active[kNumEqBands];
        int mode[kNumEqBands];
        for (int b = 0; b < kNumEqBands; ++b)
        {
            const float f = freq[b]->load(), g = gain[b]->load(), qq = q[b]->load();
            active[b] = std::abs (g) > 0.01f;
            mode[b] = (int) ms[b]->load();
            if (f != cache[b][0] || g != cache[b][1] || qq != cache[b][2])
            {
                const auto c = design (b, sr, f, qq, g);
                filt[b][0].c = filt[b][1].c = c;
                cache[b] = { f, g, qq };
            }
        }
        const float lc = lowcut->load();
        const bool hpOn = lc > 10.5f;
        if (lc != hpCache)
        {
            for (int i = 0; i < 4; ++i)
                hp[i].c = BiquadCoeffs::highPass (sr, lc, i % 2 == 0 ? 0.5412 : 1.3066); // Butterworth 4º orden
            hpCache = lc;
        }

        for (int i = 0; i < n; ++i)
        {
            double l = L[i], r = R[i];
            if (hpOn)
            {
                l = hp[1].process (hp[0].process (l));
                r = hp[3].process (hp[2].process (r));
            }
            for (int b = 0; b < kNumEqBands; ++b)
            {
                if (! active[b]) continue;
                if (mode[b] == 0)
                {
                    l = filt[b][0].process (l);
                    r = filt[b][1].process (r);
                }
                else
                {
                    double m = 0.5 * (l + r), s = 0.5 * (l - r);
                    if (mode[b] == 1) m = filt[b][0].process (m);
                    else              s = filt[b][1].process (s);
                    l = m + s; r = m - s;
                }
            }
            L[i] = (float) l; R[i] = (float) r;
        }
    }

    std::atomic<float>* freq[kNumEqBands]; std::atomic<float>* gain[kNumEqBands];
    std::atomic<float>* q[kNumEqBands];    std::atomic<float>* ms[kNumEqBands];
    std::atomic<float>* lowcut;
    Biquad filt[kNumEqBands][2];
    Biquad hp[4];
    std::array<float, 3> cache[kNumEqBands];
    float hpCache = -1;
};

//==============================================================================
struct DynModule : Module
{
    explicit DynModule (APVTS& s)
    {
        xlo = s.getRawParameterValue ("dyn_xlo");   xhi = s.getRawParameterValue ("dyn_xhi");
        thr[0] = s.getRawParameterValue ("dyn_thr_lo"); thr[1] = s.getRawParameterValue ("dyn_thr_mid");
        thr[2] = s.getRawParameterValue ("dyn_thr_hi");
        ratio = s.getRawParameterValue ("dyn_ratio"); att = s.getRawParameterValue ("dyn_att");
        rel = s.getRawParameterValue ("dyn_rel");     mix = s.getRawParameterValue ("dyn_mix");
    }
    void setSampleRate (double s) override { sr = s; split.prepare (s); reset(); }
    void reset() override { split.reset(); for (auto& e : env) e = 0; }

    void process (float* L, float* R, int n) override
    {
        split.setFreqs (xlo->load(), xhi->load());
        const float rt = ratio->load(), slope = 1.0f - 1.0f / rt, knee = 6.0f;
        const float aC = (float) std::exp (-1.0 / (att->load() * 0.001 * sr));
        const float rC = (float) std::exp (-1.0 / (rel->load() * 0.001 * sr));
        const float wet = mix->load() * 0.01f;
        float t[3], tLin[3];
        for (int b = 0; b < 3; ++b) { t[b] = thr[b]->load(); tLin[b] = dbToGain (t[b] - knee * 0.5f); }
        float maxGr[3] = { 0, 0, 0 };

        for (int i = 0; i < n; ++i)
        {
            float bl[3], br[3];
            split.split (0, L[i], bl[0], bl[1], bl[2]);
            split.split (1, R[i], br[0], br[1], br[2]);
            float outL = 0, outR = 0, dryL = 0, dryR = 0;
            for (int b = 0; b < 3; ++b)
            {
                const float lvl = std::max (std::abs (bl[b]), std::abs (br[b]));
                env[b] = lvl > env[b] ? aC * env[b] + (1 - aC) * lvl : rC * env[b] + (1 - rC) * lvl;
                float grDb = 0.0f, g = 1.0f;
                if (env[b] > tLin[b])          // por debajo de la rodilla no hay compresión: se evita log/pow
                {
                    const float over = gainToDb (env[b]) - t[b];
                    if (over > knee * 0.5f) grDb = slope * over;
                    else                    grDb = slope * (over + knee * 0.5f) * (over + knee * 0.5f) / (2.0f * knee);
                    g = dbToGain (-grDb);
                }
                maxGr[b] = std::max (maxGr[b], grDb);
                outL += bl[b] * g; outR += br[b] * g;
                dryL += bl[b];     dryR += br[b];
            }
            L[i] = dryL + wet * (outL - dryL);
            R[i] = dryR + wet * (outR - dryR);
        }
        for (int b = 0; b < 3; ++b) grDb[b].store (maxGr[b]);
    }

    std::atomic<float> grDb[3] { {0}, {0}, {0} };
    std::atomic<float>* xlo; std::atomic<float>* xhi; std::atomic<float>* thr[3];
    std::atomic<float>* ratio; std::atomic<float>* att; std::atomic<float>* rel; std::atomic<float>* mix;
    ThreeBandSplit split;
    float env[3] {};
};

//==============================================================================
struct ExcModule : Module
{
    explicit ExcModule (APVTS& s)
    {
        drive[0] = s.getRawParameterValue ("exc_lo"); drive[1] = s.getRawParameterValue ("exc_mid");
        drive[2] = s.getRawParameterValue ("exc_hi");
        mode = s.getRawParameterValue ("exc_mode"); mix = s.getRawParameterValue ("exc_mix");
    }
    void setSampleRate (double s) override
    {
        sr = s; split.prepare (s); split.setFreqs (200.0f, 4000.0f);
        dcCoef = (float) std::exp (-2.0 * kPi * 12.0 / s);
        reset();
    }
    void reset() override { split.reset(); for (auto& d : dc) d = { 0, 0 }; }

    static inline float shape (int m, float x)
    {
        switch (m)
        {
            case 0:  return fastTanh (x);                                       // Tape: impares, suave
            case 1:  return fastTanh (x + 0.3f) - 0.29131261f;                  // Tube: asimétrico (pares)
            default: { const float c = juce::jlimit (-1.5f, 1.5f, x);           // Warm: cúbica + algo de pares
                       return c - c * c * c / 6.75f + 0.08f * c * c; }
        }
    }

    void process (float* L, float* R, int n) override
    {
        const int m = (int) mode->load();
        const float wet = mix->load() * 0.01f;
        float amt[3], pre[3];
        for (int b = 0; b < 3; ++b)
        {
            amt[b] = drive[b]->load() * 0.01f;
            pre[b] = 1.0f + 5.0f * amt[b];
        }
        float act = 0;
        float* ch[2] = { L, R };
        for (int i = 0; i < n; ++i)
        {
            for (int c = 0; c < 2; ++c)
            {
                float b3[3];
                split.split (c, ch[c][i], b3[0], b3[1], b3[2]);
                float y = 0, harm = 0;
                for (int b = 0; b < 3; ++b)
                {
                    float h = 0;
                    if (amt[b] > 0.001f)
                        h = (shape (m, b3[b] * pre[b]) / pre[b] - b3[b]) * amt[b] * 1.6f;
                    harm += h;
                    y += b3[b];
                }
                // filtro de continua para la parte armónica
                auto& d = dc[c];
                const float hp = harm - d[0] + dcCoef * d[1];
                d[0] = harm; d[1] = hp;
                act = std::max (act, std::abs (hp));
                ch[c][i] = y + wet * hp;
            }
        }
        activity.store (act);
    }

    std::atomic<float> activity { 0 };
    std::atomic<float>* drive[3]; std::atomic<float>* mode; std::atomic<float>* mix;
    ThreeBandSplit split;
    std::array<float, 2> dc[2] {};
    float dcCoef = 0.999f;
};

//==============================================================================
struct ImgModule : Module
{
    explicit ImgModule (APVTS& s)
    {
        width[0] = s.getRawParameterValue ("img_lo"); width[1] = s.getRawParameterValue ("img_mid");
        width[2] = s.getRawParameterValue ("img_hi");
        xlo = s.getRawParameterValue ("img_xlo"); xhi = s.getRawParameterValue ("img_xhi");
    }
    void setSampleRate (double s) override { sr = s; split.prepare (s); reset(); }
    void reset() override { split.reset(); }

    void process (float* L, float* R, int n) override
    {
        split.setFreqs (xlo->load(), xhi->load());
        float w[3]; for (int b = 0; b < 3; ++b) w[b] = width[b]->load() * 0.01f;
        for (int i = 0; i < n; ++i)
        {
            float bl[3], br[3];
            split.split (0, L[i], bl[0], bl[1], bl[2]);
            split.split (1, R[i], br[0], br[1], br[2]);
            float l = 0, r = 0;
            for (int b = 0; b < 3; ++b)
            {
                const float m = 0.5f * (bl[b] + br[b]), s = 0.5f * (bl[b] - br[b]) * w[b];
                l += m + s; r += m - s;
            }
            L[i] = l; R[i] = r;
        }
    }

    std::atomic<float>* width[3]; std::atomic<float>* xlo; std::atomic<float>* xhi;
    ThreeBandSplit split;
};

//==============================================================================
struct LowModule : Module
{
    explicit LowModule (APVTS& s)
    {
        mono = s.getRawParameterValue ("low_mono");   weight = s.getRawParameterValue ("low_weight");
        wfreq = s.getRawParameterValue ("low_wfreq"); punch = s.getRawParameterValue ("low_punch");
    }
    void setSampleRate (double s) override
    {
        sr = s;
        juce::dsp::ProcessSpec spec { s, 512, 2 };
        monoX.setType (juce::dsp::LinkwitzRileyFilterType::lowpass);  monoX.prepare (spec);
        punchX.setType (juce::dsp::LinkwitzRileyFilterType::lowpass); punchX.prepare (spec);
        punchX.setCutoffFrequency (150.0f);
        fA = std::exp (-1.0 / (0.002 * s)); fR = std::exp (-1.0 / (0.030 * s));
        sA = std::exp (-1.0 / (0.040 * s)); sR = std::exp (-1.0 / (0.250 * s));
        monoCache = -1; shelfCache = { -100, -1 };
        reset();
    }
    void reset() override
    {
        monoX.reset(); punchX.reset(); shelf[0].reset(); shelf[1].reset();
        envF = envS = 0;
    }

    void process (float* L, float* R, int n) override
    {
        const float mf = mono->load();
        const bool monoOn = mf >= 20.0f;
        if (monoOn && mf != monoCache) { monoX.setCutoffFrequency (mf); monoCache = mf; }
        const float wg = weight->load(), wf = wfreq->load();
        const bool shelfOn = std::abs (wg) > 0.01f;
        if (wg != shelfCache[0] || wf != shelfCache[1])
        {
            shelf[0].c = shelf[1].c = BiquadCoeffs::lowShelf (sr, wf, 0.8, wg);
            shelfCache = { wg, wf };
        }
        const float pAmt = punch->load() * 0.01f;
        float boostMax = 1.0f;

        for (int i = 0; i < n; ++i)
        {
            float l = L[i], r = R[i];
            if (monoOn)
            {
                float lLo, lHi, rLo, rHi;
                monoX.processSample (0, l, lLo, lHi);
                monoX.processSample (1, r, rLo, rHi);
                const float m = 0.5f * (lLo + rLo);
                l = m + lHi; r = m + rHi;
            }
            if (shelfOn)
            {
                l = (float) shelf[0].process (l);
                r = (float) shelf[1].process (r);
            }
            if (pAmt > 0.001f)
            {
                float lLo, lHi, rLo, rHi;
                punchX.processSample (0, l, lLo, lHi);
                punchX.processSample (1, r, rLo, rHi);
                const double lvl = std::max (std::abs (lLo), std::abs (rLo));
                envF = lvl > envF ? fA * envF + (1 - fA) * lvl : fR * envF + (1 - fR) * lvl;
                envS = lvl > envS ? sA * envS + (1 - sA) * lvl : sR * envS + (1 - sR) * lvl;
                const double ratioT = envS > 1e-6 ? envF / envS : 1.0;
                const float boost = 1.0f + pAmt * 0.6f * (float) juce::jlimit (0.0, 1.0, ratioT - 1.0);
                boostMax = std::max (boostMax, boost);
                l = lLo * boost + lHi; r = rLo * boost + rHi;
            }
            L[i] = l; R[i] = r;
        }
        punchDb.store (gainToDb (boostMax));
    }

    std::atomic<float> punchDb { 0 };
    std::atomic<float>* mono; std::atomic<float>* weight; std::atomic<float>* wfreq; std::atomic<float>* punch;
    juce::dsp::LinkwitzRileyFilter<float> monoX, punchX;
    Biquad shelf[2];
    float monoCache = -1;
    std::array<float, 2> shelfCache { -100, -1 };
    double envF = 0, envS = 0, fA = 0, fR = 0, sA = 0, sR = 0;
};

//==============================================================================
// Clipper suave: lineal hasta (1-k)·techo y luego curva tanh hasta el techo
inline float softClip (float u, float k)
{
    const float a = std::abs (u);
    const float t = 1.0f - k;
    if (a <= t) return u;
    if (k < 1e-4f) return u > 0 ? 1.0f : -1.0f;
    const float y = t + k * fastTanh ((a - t) / k);
    return u > 0 ? y : -y;
}

struct ClipModule : Module
{
    explicit ClipModule (APVTS& s)
    {
        drive = s.getRawParameterValue ("clip_drive"); ceil = s.getRawParameterValue ("clip_ceil");
        knee = s.getRawParameterValue ("clip_knee");
    }
    void process (float* L, float* R, int n) override
    {
        const float g = dbToGain (drive->load()), c = dbToGain (ceil->load());
        const float k = knee->load() * 0.01f * 0.6f;
        float inPk = 0, outPk = 0;
        for (int i = 0; i < n; ++i)
        {
            const float l = L[i] * g, r = R[i] * g;
            inPk = std::max (inPk, std::max (std::abs (l), std::abs (r)));
            L[i] = c * softClip (l / c, k);
            R[i] = c * softClip (r / c, k);
            outPk = std::max (outPk, std::max (std::abs (L[i]), std::abs (R[i])));
        }
        clipDb.store (outPk > 1e-6f ? std::max (0.0f, gainToDb (inPk / outPk)) : 0.0f);
    }
    std::atomic<float> clipDb { 0 };
    std::atomic<float>* drive; std::atomic<float>* ceil; std::atomic<float>* knee;
};
} // namespace mm
