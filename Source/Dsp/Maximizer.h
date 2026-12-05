#pragma once
#include "Modules.h"
#include <vector>

namespace mm
{
// Limitador con lookahead.
// La ganancia necesaria se calcula por muestra, se mantiene el mínimo en una ventana (min-hold),
// se aplica el release y luego un promedio móvil de la misma longitud: así la ganancia nunca
// supera lo necesario cuando llega el pico, y la bajada es una rampa suave sin distorsión.
struct MaxModule : Module
{
    static constexpr double kLookaheadMs = 5.0;   // latencia fija, igual en los tres modos

    explicit MaxModule (APVTS& s)
    {
        thr = s.getRawParameterValue ("max_thr");    ceil = s.getRawParameterValue ("max_ceil");
        chr = s.getRawParameterValue ("max_char");   trans = s.getRawParameterValue ("max_trans");
        mode = s.getRawParameterValue ("max_mode");  link = s.getRawParameterValue ("max_link");
    }

    void prepare (double sampleRate, int maxBlock) override
    {
        juce::ignoreUnused (maxBlock);
        const int maxD = (int) std::ceil (kLookaheadMs * 0.001 * 192000.0 * 4.0) + 8;
        for (auto& d : delay) d.assign ((size_t) maxD + 1, 0.0f);
        reqDelay.assign ((size_t) maxD + 1, 1.0f);
        dqVal.assign ((size_t) maxD + 2, 1.0f);
        dqIdx.assign ((size_t) maxD + 2, 0);
        avgBuf.assign ((size_t) maxD + 1, 1.0f);
        setSampleRate (sampleRate);
    }

    void setSampleRate (double s) override
    {
        sr = s;
        // D múltiplo del factor de oversampling, para que la latencia sea entera a la frecuencia base
        D = std::max (1, (int) std::round (kLookaheadMs * 0.001 * sr / osFactor)) * osFactor;
        tfA = std::exp (-1.0 / (0.0005 * sr)); tfR = std::exp (-1.0 / (0.020 * sr));
        tsA = std::exp (-1.0 / (0.030 * sr)); tsR = std::exp (-1.0 / (0.200 * sr));
        susUp = std::exp (-1.0 / (0.100 * sr)); susDn = std::exp (-1.0 / (0.800 * sr));
        reset();
    }

    void reset() override
    {
        for (auto& d : delay) std::fill (d.begin(), d.end(), 0.0f);
        std::fill (reqDelay.begin(), reqDelay.end(), 1.0f);
        std::fill (avgBuf.begin(), avgBuf.end(), 1.0f);
        wpos = 0; dqHead = dqTail = 0; n0 = 0;
        relGain = 1.0; avgSum = 0; avgPos = 0; A = 0;
        envF = envS = 0; susEnv = 0;
    }

    int latencySamples() const { return D; }   // a la frecuencia sobremuestreada
    int osFactor = 1;
    float clubHeadroom = 1.12f, clubKnee = 0.15f;  // Club: el clip suave se encarga de hasta 1 dB sobre el techo

    void process (float* L, float* R, int n) override
    {
        const int m = (int) mode->load();
        const float pre = dbToGain (-thr->load());
        const float cOut = dbToGain (ceil->load());
        // Modo Club: el limitador deja pasar hasta +1 dB sobre el techo y un clip suave
        // lleva ese exceso al techo. Así el recorte nunca pasa de 1 dB y suena más denso.
        const float c = m == 2 ? cOut * clubHeadroom : cOut;
        const float lk = link->load() * 0.01f;
        const float tr = trans->load() * 0.01f;

        // Modo: longitud de la rampa de ataque y escala del release
        const double rampMs[] = { 3.0, 2.0, 1.0 };
        const double relScale[] = { 0.85, 0.75, 0.5 };
        const int newA = juce::jlimit (1, D, (int) std::round (rampMs[m] * 0.001 * sr));
        if (newA != A) resetRamp (newA);

        // Carácter 0..10 -> release 400 ms .. 20 ms
        const double relMs = 400.0 * std::pow (0.05, chr->load() / 10.0) * relScale[m];
        // Release adaptativo: rápido cuando solo hay picos sueltos (más volumen),
        // lento cuando la reducción es sostenida (sin bombeo ni distorsión en los graves)
        const double rcFast = std::exp (-1.0 / (relMs * 0.5 * 0.001 * sr));
        const double rcSlow = std::exp (-1.0 / (relMs * 2.0 * 0.001 * sr));
        const int readOffset = D - A;              // la ganancia se calcula A muestras antes de la salida
        const int size = (int) delay[0].size();
        float minG = 1.0f, inPk = 0.0f;

        for (int i = 0; i < n; ++i)
        {
            float l = L[i] * pre, r = R[i] * pre;

            // Énfasis de transientes antes de limitar
            if (tr > 0.001f)
            {
                const double lvl = std::max (std::abs (l), std::abs (r));
                envF = lvl > envF ? tfA * envF + (1 - tfA) * lvl : tfR * envF + (1 - tfR) * lvl;
                envS = lvl > envS ? tsA * envS + (1 - tsA) * lvl : tsR * envS + (1 - tsR) * lvl;
                const double ratioT = envS > 1e-6 ? envF / envS : 1.0;
                const float g = 1.0f + tr * 0.7f * (float) juce::jlimit (0.0, 1.0, ratioT - 1.0);
                l *= g; r *= g;
            }
            inPk = std::max (inPk, std::max (std::abs (l), std::abs (r)));

            delay[0][(size_t) wpos] = l;
            delay[1][(size_t) wpos] = r;

            // Ganancia necesaria por canal, con link estéreo
            const int rp = (wpos - readOffset + size) % size;
            const float dl = std::abs (delay[0][(size_t) rp]), dr = std::abs (delay[1][(size_t) rp]);
            const float gl = dl > c ? c / dl : 1.0f, gr = dr > c ? c / dr : 1.0f;
            const float linked = std::min (gl, gr);
            const float gL = lk * linked + (1 - lk) * gl;
            const float gR = lk * linked + (1 - lk) * gr;
            // Se limita sobre el canal más exigente; el link controla cuánto se comparte
            const float req = std::min (gL, gR);

            // min-hold en una ventana de A+1 muestras (deque monótona)
            pushMin (req);
            const double h = dqVal[(size_t) dqHead];

            // release adaptativo
            susEnv = (1.0 - h) > susEnv ? susUp * susEnv + (1.0 - susUp) * (1.0 - h) : susDn * susEnv + (1.0 - susDn) * (1.0 - h);
            const double w = juce::jlimit (0.0, 1.0, susEnv / 0.3);
            const double rc = rcFast + (rcSlow - rcFast) * w;
            relGain = h < relGain ? h : relGain * rc + h * (1.0 - rc);
            if (relGain > h) relGain = h;

            // promedio móvil de A muestras
            avgSum += relGain - avgBuf[(size_t) avgPos];
            avgBuf[(size_t) avgPos] = (float) relGain;
            avgPos = (avgPos + 1) % A;
            const float gNow = (float) std::min (1.0, avgSum / A);

            const int op = (wpos - D + size) % size;   // salida retrasada exactamente D muestras
            float ol = delay[0][(size_t) op] * gNow, orr = delay[1][(size_t) op] * gNow;
            if (m == 2)
            {
                const float k = clubKnee;
                ol = cOut * softClip (ol / cOut, k);
                orr = cOut * softClip (orr / cOut, k);
            }
            // seguridad: nunca sobre el techo
            ol = juce::jlimit (-cOut, cOut, ol); orr = juce::jlimit (-cOut, cOut, orr);
            L[i] = ol; R[i] = orr;
            minG = std::min (minG, gNow);
            wpos = (wpos + 1) % size;
            ++n0;
            if ((n0 & 0xFFFF) == 0) recomputeSum();
        }
        grDb.store (-gainToDb (minG));
        inPeak.store (inPk);
    }

    // Con el Maximizer en bypass se mantiene el mismo retraso, para que la latencia no cambie
    void processDelayOnly (float* L, float* R, int n)
    {
        const int size = (int) delay[0].size();
        for (int i = 0; i < n; ++i)
        {
            delay[0][(size_t) wpos] = L[i];
            delay[1][(size_t) wpos] = R[i];
            const int op = (wpos - D + size) % size;
            L[i] = delay[0][(size_t) op];
            R[i] = delay[1][(size_t) op];
            wpos = (wpos + 1) % size;
        }
        grDb.store (0.0f); inPeak.store (0.0f);
    }

    std::atomic<float> grDb { 0 }, inPeak { 0 };

private:
    void resetRamp (int newA)
    {
        A = newA;
        std::fill (avgBuf.begin(), avgBuf.end(), 1.0f);
        avgSum = A; avgPos = 0;
        dqHead = dqTail = 0; relGain = 1.0;
    }
    void recomputeSum()
    {
        double s = 0; for (int k = 0; k < A; ++k) s += avgBuf[(size_t) k];
        avgSum = s;
    }
    void pushMin (float v)
    {
        const int cap = (int) dqVal.size();
        while (dqTail != dqHead && dqVal[(size_t) ((dqTail - 1 + cap) % cap)] >= v)
            dqTail = (dqTail - 1 + cap) % cap;
        dqVal[(size_t) dqTail] = v;
        dqIdx[(size_t) dqTail] = n0;
        dqTail = (dqTail + 1) % cap;
        while (dqIdx[(size_t) dqHead] < n0 - A)       // ventana de A+1 muestras
            dqHead = (dqHead + 1) % cap;
    }

    std::atomic<float>* thr; std::atomic<float>* ceil; std::atomic<float>* chr;
    std::atomic<float>* trans; std::atomic<float>* mode; std::atomic<float>* link;

    std::vector<float> delay[2], reqDelay, dqVal, avgBuf;
    std::vector<long long> dqIdx;
    int D = 1, A = 0, wpos = 0, dqHead = 0, dqTail = 0, avgPos = 0;
    long long n0 = 0;
    double susEnv = 0, susUp = 0, susDn = 0;
    double relGain = 1.0, avgSum = 0, envF = 0, envS = 0, tfA = 0, tfR = 0, tsA = 0, tsR = 0;
};
} // namespace mm
