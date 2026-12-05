#pragma once
#include "Biquad.h"
#include <vector>
#include <algorithm>

namespace mm
{
// Medidor de loudness según ITU-R BS.1770-4 / EBU R128:
// momentáneo (400 ms), short-term (3 s), integrado con compuertas (-70 LUFS y -10 LU) y LRA.
struct LoudnessMeter
{
    static constexpr int kBins = 800;                 // histograma de 0,1 LU entre -70 y +10
    static constexpr double kMinL = -70.0, kStep = 0.1;

    void prepare (double sampleRate)
    {
        sr = sampleRate;
        // Etapa 1: shelving de alta frecuencia
        {
            const double f0 = 1681.974450955533, G = 3.999843853973347, Q = 0.7071752369554196;
            const double K = std::tan (kPi * f0 / sr), Vh = std::pow (10.0, G / 20.0), Vb = std::pow (Vh, 0.4996667741545416);
            const double a0 = 1.0 + K / Q + K * K;
            BiquadCoeffs c;
            c.b0 = (Vh + Vb * K / Q + K * K) / a0; c.b1 = 2.0 * (K * K - Vh) / a0; c.b2 = (Vh - Vb * K / Q + K * K) / a0;
            c.a1 = 2.0 * (K * K - 1.0) / a0;       c.a2 = (1.0 - K / Q + K * K) / a0;
            for (auto& s : st1) s.c = c;
        }
        // Etapa 2: pasa-altos RLB
        {
            const double f0 = 38.13547087602444, Q = 0.5003270373238773;
            const double K = std::tan (kPi * f0 / sr), a0 = 1.0 + K / Q + K * K;
            BiquadCoeffs c;
            c.b0 = 1.0; c.b1 = -2.0; c.b2 = 1.0;
            c.a1 = 2.0 * (K * K - 1.0) / a0; c.a2 = (1.0 - K / Q + K * K) / a0;
            for (auto& s : st2) s.c = c;
        }
        subLen = (int) std::round (sr * 0.1);
        reset();
    }

    void reset()
    {
        for (auto& s : st1) s.reset();
        for (auto& s : st2) s.reset();
        std::fill (std::begin (subs), std::end (subs), 0.0);
        subPos = 0; subCount = 0; acc = 0; accN = 0;
        resetIntegrated();
        momentary = shortTerm = -100.0f;
    }

    void resetIntegrated()
    {
        std::fill (std::begin (histE), std::end (histE), 0.0);
        std::fill (std::begin (histN), std::end (histN), 0);
        std::fill (std::begin (stHist), std::end (stHist), 0);
        integrated = -100.0f; lra = 0.0f; blocksSinceLra = 0;
    }

    // Devuelve true cada vez que se completa un bloque de 100 ms
    bool process (const float* L, const float* R, int n)
    {
        bool updated = false;
        for (int i = 0; i < n; ++i)
        {
            const double l = st2[0].process (st1[0].process (L[i]));
            const double r = st2[1].process (st1[1].process (R[i]));
            acc += l * l + r * r;
            if (++accN >= subLen)
            {
                pushSub (acc / accN);
                acc = 0; accN = 0;
                updated = true;
            }
        }
        return updated;
    }

    static double energyToLufs (double e) { return e > 1e-12 ? -0.691 + 10.0 * std::log10 (e) : -120.0; }

    float momentary = -100.0f, shortTerm = -100.0f, integrated = -100.0f, lra = 0.0f;

private:
    void pushSub (double e)
    {
        subs[subPos] = e;
        subPos = (subPos + 1) % 30;
        subCount = std::min (subCount + 1, 30);

        double m = 0; for (int k = 1; k <= 4; ++k) m += subs[(subPos - k + 30) % 30];
        m /= 4.0;
        double s = 0; for (int k = 0; k < 30; ++k) s += subs[k];
        s /= 30.0;
        momentary = (float) energyToLufs (m);
        shortTerm = (float) energyToLufs (s);

        // integrado: bloques de 400 ms con salto de 100 ms
        if (subCount >= 4)
        {
            const double lm = energyToLufs (m);
            if (lm > kMinL)
            {
                const int b = std::min (kBins - 1, (int) ((lm - kMinL) / kStep));
                histE[b] += m; histN[b] += 1;
            }
            computeIntegrated();
        }
        // LRA a partir del short-term
        if (subCount >= 30)
        {
            const double ls = energyToLufs (s);
            if (ls > kMinL) stHist[std::min (kBins - 1, (int) ((ls - kMinL) / kStep))] += 1;
            if (++blocksSinceLra >= 10) { computeLra(); blocksSinceLra = 0; }
        }
    }

    void computeIntegrated()
    {
        double e = 0; long long c = 0;
        for (int b = 0; b < kBins; ++b) { e += histE[b]; c += histN[b]; }
        if (c == 0) { integrated = -100.0f; return; }
        const double gate = energyToLufs (e / c) - 10.0;
        const int gb = std::max (0, (int) ((gate - kMinL) / kStep));
        e = 0; c = 0;
        for (int b = gb; b < kBins; ++b) { e += histE[b]; c += histN[b]; }
        integrated = c > 0 ? (float) energyToLufs (e / c) : -100.0f;
    }

    void computeLra()
    {
        long long total = 0; double e = 0;
        for (int b = 0; b < kBins; ++b) { total += stHist[b]; e += stHist[b] * std::pow (10.0, (kMinL + (b + 0.5) * kStep + 0.691) / 10.0); }
        if (total < 2) { lra = 0.0f; return; }
        const double gate = energyToLufs (e / total) - 20.0;
        const int gb = std::max (0, (int) ((gate - kMinL) / kStep));
        long long n = 0; for (int b = gb; b < kBins; ++b) n += stHist[b];
        if (n < 2) { lra = 0.0f; return; }
        auto percentile = [&] (double p)
        {
            const long long target = (long long) std::ceil (p * n);
            long long run = 0;
            for (int b = gb; b < kBins; ++b) { run += stHist[b]; if (run >= target) return kMinL + (b + 0.5) * kStep; }
            return kMinL;
        };
        lra = (float) (percentile (0.95) - percentile (0.10));
    }

    double sr = 48000.0;
    Biquad st1[2], st2[2];
    double subs[30] {};
    int subPos = 0, subCount = 0, subLen = 4800, accN = 0, blocksSinceLra = 0;
    double acc = 0;
    double histE[kBins] {};
    long long histN[kBins] {};
    long long stHist[kBins] {};
};
} // namespace mm
