#pragma once
#include <juce_audio_processors/juce_audio_processors.h>
#include <juce_dsp/juce_dsp.h>
#include "Params.h"
#include "Dsp/Modules.h"
#include "Dsp/Maximizer.h"
#include "Dsp/Loudness.h"

// FIFO simple de un productor / un consumidor
template <typename T, int Size>
struct SpscFifo
{
    juce::AbstractFifo fifo { Size };
    std::array<T, Size> data {};
    void push (const T* src, int n)
    {
        const auto w = fifo.write (n);
        for (int i = 0; i < w.blockSize1; ++i) data[(size_t) (w.startIndex1 + i)] = src[i];
        for (int i = 0; i < w.blockSize2; ++i) data[(size_t) (w.startIndex2 + i)] = src[w.blockSize1 + i];
    }
    int pop (T* dst, int maxN)
    {
        const auto r = fifo.read (std::min (maxN, fifo.getNumReady()));
        for (int i = 0; i < r.blockSize1; ++i) dst[i] = data[(size_t) (r.startIndex1 + i)];
        for (int i = 0; i < r.blockSize2; ++i) dst[r.blockSize1 + i] = data[(size_t) (r.startIndex2 + i)];
        return r.blockSize1 + r.blockSize2;
    }
};

struct HistoryPoint { float peak = 0, grMax = 0, grClip = 0; };

class MastermindAudioProcessor : public juce::AudioProcessor, private juce::Timer
{
public:
    MastermindAudioProcessor();
    ~MastermindAudioProcessor() override;

    void prepareToPlay (double sampleRate, int samplesPerBlock) override;
    void releaseResources() override {}
    bool isBusesLayoutSupported (const BusesLayout& layouts) const override;
    void processBlock (juce::AudioBuffer<float>&, juce::MidiBuffer&) override;
    using AudioProcessor::processBlock;

    juce::AudioProcessorEditor* createEditor() override;
    bool hasEditor() const override { return true; }
    const juce::String getName() const override { return "Mastermind 2"; }
    bool acceptsMidi() const override { return false; }
    bool producesMidi() const override { return false; }
    bool isMidiEffect() const override { return false; }
    double getTailLengthSeconds() const override { return 0.0; }
    int getNumPrograms() override { return 1; }
    int getCurrentProgram() override { return 0; }
    void setCurrentProgram (int) override {}
    const juce::String getProgramName (int) override { return {}; }
    void changeProgramName (int, const juce::String&) override {}
    void getStateInformation (juce::MemoryBlock&) override;
    void setStateInformation (const void*, int) override;

    // --- Para la interfaz ---------------------------------------------------
    juce::UndoManager undo;
    juce::AudioProcessorValueTreeState apvts;

    // Orden de la cadena (posición -> módulo)
    std::array<int, mm::NumModules> getOrder() const;
    void moveModule (int fromPos, int toPos);
    void setOrder (const std::array<int, mm::NumModules>& o);
    static std::array<int, mm::NumModules> defaultOrder() { return { mm::EQ, mm::Dyn, mm::Exc, mm::Img, mm::Low, mm::Clip, mm::Max }; }

    // A/B
    int getSlot() const { return curSlot; }
    void selectSlot (int s);

    // Asistente: escucha 8 s de la salida y ajusta el Threshold del Maximizer al objetivo
    void startAssistant();
    int  getAssistantState() const { return assistState.load(); }   // 0 inactivo, 1 escuchando, 2 listo, 3 sin señal
    float getAssistantProgress() const { return assistProgress.load(); }
    juce::String lastAssistantMessage;
    std::atomic<int> assistantMessageSerial { 0 };

    void resetLoudness() { resetLoudnessPending.store (true); }
    float getTargetLufs() const { return apvts.getRawParameterValue ("target")->load() < 0.5f ? -8.0f : -14.0f; }

    // Medidores
    std::atomic<float> outM { -100 }, outS { -100 }, outI { -100 }, outLra { 0 }, inS { -100 }, inI { -100 };
    std::atomic<float> truePeak { -100 }, corr { 1 }, matchDb { 0 };
    std::atomic<float> inPk[2] { {0}, {0} }, outPk[2] { {0}, {0} };
    double getSampleRateSafe() const { return baseSr; }

    SpscFifo<float, 32768> spectrumFifo;   // mono (mid) de la salida
    SpscFifo<float, 8192>  scopeFifo;      // L,R intercalados
    SpscFifo<HistoryPoint, 1024> historyFifo;

    mm::EqModule*  eq  = nullptr; mm::DynModule* dyn = nullptr; mm::ExcModule* exc = nullptr;
    mm::ImgModule* img = nullptr; mm::LowModule* low = nullptr; mm::ClipModule* clip = nullptr;
    mm::MaxModule* maxi = nullptr;

private:
    void timerCallback() override;
    void applyOversampling (int sel);
    void readOrderFromState();

    std::unique_ptr<mm::Module> modules[mm::NumModules];
    std::atomic<float>* onParam[mm::NumModules] {};
    std::array<std::atomic<int>, mm::NumModules> order;

    std::unique_ptr<juce::dsp::Oversampling<float>> os[3];
    int curOs = -1;
    double baseSr = 44100.0;
    int maxBlock = 512;

    std::vector<float> dryBuf[2], dryTmp[2];
    int dryW = 0, dryDelay = 0;

    juce::SmoothedValue<float> inGainSm, outGainSm;
    mm::LoudnessMeter inMeter, outMeter, assistMeter;
    double corrNum = 0, corrL = 0, corrR = 0;
    float tpHold = 0;
    int histAcc = 0; HistoryPoint histPt;

    std::atomic<float>* pIn; std::atomic<float>* pOut; std::atomic<float>* pBypass; std::atomic<float>* pMatch;
    std::atomic<float>* pDelta; std::atomic<float>* pOs; std::atomic<float>* pMaxCeil;

    std::atomic<int> assistState { 0 };
    std::atomic<bool> assistResetPending { false }, resetLoudnessPending { false };
    std::atomic<float> assistProgress { 0 }, assistResult { -100 };
    double assistSamples = 0;

    juce::ValueTree slots[2];
    int curSlot = 0;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (MastermindAudioProcessor)
};
