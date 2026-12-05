#include "PluginProcessor.h"
#include "PluginEditor.h"

using namespace juce;

MastermindAudioProcessor::MastermindAudioProcessor()
    : AudioProcessor (BusesProperties().withInput ("Input", AudioChannelSet::stereo(), true)
                                       .withOutput ("Output", AudioChannelSet::stereo(), true)),
      apvts (*this, &undo, "Mastermind2State", mm::createLayout())
{
    auto e = std::make_unique<mm::EqModule> (apvts);   eq = e.get();   modules[mm::EQ] = std::move (e);
    auto d = std::make_unique<mm::DynModule> (apvts);  dyn = d.get();  modules[mm::Dyn] = std::move (d);
    auto x = std::make_unique<mm::ExcModule> (apvts);  exc = x.get();  modules[mm::Exc] = std::move (x);
    auto i = std::make_unique<mm::ImgModule> (apvts);  img = i.get();  modules[mm::Img] = std::move (i);
    auto l = std::make_unique<mm::LowModule> (apvts);  low = l.get();  modules[mm::Low] = std::move (l);
    auto c = std::make_unique<mm::ClipModule> (apvts); clip = c.get(); modules[mm::Clip] = std::move (c);
    auto m = std::make_unique<mm::MaxModule> (apvts);  maxi = m.get(); modules[mm::Max] = std::move (m);

    for (int k = 0; k < mm::NumModules; ++k)
        onParam[k] = apvts.getRawParameterValue (mm::moduleOnId (k));

    pIn = apvts.getRawParameterValue ("in_gain");   pOut = apvts.getRawParameterValue ("out_gain");
    pBypass = apvts.getRawParameterValue ("bypass"); pMatch = apvts.getRawParameterValue ("match");
    pDelta = apvts.getRawParameterValue ("delta");   pOs = apvts.getRawParameterValue ("os");
    pMaxCeil = apvts.getRawParameterValue ("max_ceil");

    setOrder (defaultOrder());
    startTimerHz (10);
}

MastermindAudioProcessor::~MastermindAudioProcessor() { stopTimer(); }

bool MastermindAudioProcessor::isBusesLayoutSupported (const BusesLayout& layouts) const
{
    return layouts.getMainOutputChannelSet() == AudioChannelSet::stereo()
        && layouts.getMainInputChannelSet() == AudioChannelSet::stereo();
}

//==============================================================================
std::array<int, mm::NumModules> MastermindAudioProcessor::getOrder() const
{
    std::array<int, mm::NumModules> o;
    for (int k = 0; k < mm::NumModules; ++k) o[(size_t) k] = order[(size_t) k].load();
    return o;
}

void MastermindAudioProcessor::setOrder (const std::array<int, mm::NumModules>& o)
{
    // valida que sea una permutación
    std::array<bool, mm::NumModules> seen {};
    for (auto v : o) { if (v < 0 || v >= mm::NumModules || seen[(size_t) v]) return; seen[(size_t) v] = true; }
    StringArray s;
    for (int k = 0; k < mm::NumModules; ++k) { order[(size_t) k].store (o[(size_t) k]); s.add (String (o[(size_t) k])); }
    apvts.state.setProperty ("order", s.joinIntoString (","), nullptr);
}

void MastermindAudioProcessor::moveModule (int fromPos, int toPos)
{
    auto o = getOrder();
    if (fromPos == toPos || fromPos < 0 || toPos < 0 || fromPos >= mm::NumModules || toPos >= mm::NumModules) return;
    const int m = o[(size_t) fromPos];
    std::vector<int> v (o.begin(), o.end());
    v.erase (v.begin() + fromPos);
    v.insert (v.begin() + toPos, m);
    std::copy (v.begin(), v.end(), o.begin());
    setOrder (o);
}

void MastermindAudioProcessor::readOrderFromState()
{
    const auto s = apvts.state.getProperty ("order").toString();
    auto parts = StringArray::fromTokens (s, ",", "");
    if (parts.size() != mm::NumModules) { setOrder (defaultOrder()); return; }
    std::array<int, mm::NumModules> o;
    for (int k = 0; k < mm::NumModules; ++k) o[(size_t) k] = parts[k].getIntValue();
    setOrder (o);
}

//==============================================================================
void MastermindAudioProcessor::prepareToPlay (double sampleRate, int samplesPerBlock)
{
    baseSr = sampleRate;
    maxBlock = std::max (samplesPerBlock, 32);

    for (int k = 0; k < 3; ++k)
    {
        os[k] = std::make_unique<dsp::Oversampling<float>> (2, (size_t) k,
                    dsp::Oversampling<float>::filterHalfBandFIREquiripple, true, true);
        os[k]->initProcessing ((size_t) maxBlock);
    }
    for (auto& m : modules) m->prepare (sampleRate * 4.0, maxBlock * 4);

    const int maxDelay = 4096 + (int) std::ceil (sampleRate * 0.006) + maxBlock;
    for (int c = 0; c < 2; ++c)
    {
        dryBuf[c].assign ((size_t) maxDelay, 0.0f);
        dryTmp[c].assign ((size_t) maxBlock, 0.0f);
    }
    dryW = 0;

    inGainSm.reset (sampleRate, 0.05); outGainSm.reset (sampleRate, 0.05);
    inGainSm.setCurrentAndTargetValue (mm::dbToGain (pIn->load()));
    outGainSm.setCurrentAndTargetValue (mm::dbToGain (pOut->load()));

    inMeter.prepare (sampleRate); outMeter.prepare (sampleRate); assistMeter.prepare (sampleRate);
    corrNum = corrL = corrR = 0; tpHold = 0; histAcc = 0; histPt = {};

    curOs = -1;
    applyOversampling ((int) pOs->load());
}

void MastermindAudioProcessor::applyOversampling (int sel)
{
    sel = jlimit (0, 2, sel);
    curOs = sel;
    const int f = 1 << sel;
    os[sel]->reset();
    maxi->osFactor = f;
    for (auto& m : modules) m->setSampleRate (baseSr * f);

    const int osLat = (int) std::round (os[sel]->getLatencyInSamples());
    dryDelay = osLat + maxi->latencySamples() / f;
    for (auto& b : dryBuf) std::fill (b.begin(), b.end(), 0.0f);
    setLatencySamples (dryDelay);
}

//==============================================================================
void MastermindAudioProcessor::processBlock (AudioBuffer<float>& buffer, MidiBuffer&)
{
    ScopedNoDenormals noDenormals;
    const int n = buffer.getNumSamples();
    if (n == 0 || buffer.getNumChannels() < 2) return;

    // Algunos hosts mandan bloques más grandes que los anunciados: se procesa por partes
    if (n > maxBlock)
    {
        for (int start = 0; start < n; start += maxBlock)
        {
            const int len = std::min (maxBlock, n - start);
            AudioBuffer<float> sub (buffer.getArrayOfWritePointers(), 2, start, len);
            MidiBuffer dummy;
            processBlock (sub, dummy);
        }
        return;
    }

    if ((int) pOs->load() != curOs) applyOversampling ((int) pOs->load());
    if (resetLoudnessPending.exchange (false)) { outMeter.resetIntegrated(); inMeter.resetIntegrated(); tpHold = 0; }
    if (assistResetPending.exchange (false)) { assistMeter.reset(); assistSamples = 0; }

    float* L = buffer.getWritePointer (0);
    float* R = buffer.getWritePointer (1);

    // Ganancia de entrada
    inGainSm.setTargetValue (mm::dbToGain (pIn->load()));
    for (int i = 0; i < n; ++i) { const float g = inGainSm.getNextValue(); L[i] *= g; R[i] *= g; }

    float ipk[2] = { 0, 0 };
    for (int i = 0; i < n; ++i) { ipk[0] = std::max (ipk[0], std::abs (L[i])); ipk[1] = std::max (ipk[1], std::abs (R[i])); }
    inPk[0].store (ipk[0]); inPk[1].store (ipk[1]);
    inMeter.process (L, R, n);

    // Señal seca alineada con la latencia (para bypass, delta e igualar volumen)
    const int dsz = (int) dryBuf[0].size();
    for (int i = 0; i < n; ++i)
    {
        dryBuf[0][(size_t) dryW] = L[i];
        dryBuf[1][(size_t) dryW] = R[i];
        const int rp = (dryW - dryDelay + dsz) % dsz;
        dryTmp[0][(size_t) i] = dryBuf[0][(size_t) rp];
        dryTmp[1][(size_t) i] = dryBuf[1][(size_t) rp];
        dryW = (dryW + 1) % dsz;
    }

    const bool bypass = pBypass->load() > 0.5f, match = pMatch->load() > 0.5f, delta = pDelta->load() > 0.5f;
    const float matchLin = match ? mm::dbToGain (matchDb.load()) : 1.0f;
    outGainSm.setTargetValue (mm::dbToGain (pOut->load()));
    float tpBlock = 0;

    if (bypass)
    {
        for (int i = 0; i < n; ++i) { L[i] = dryTmp[0][(size_t) i] * matchLin; R[i] = dryTmp[1][(size_t) i] * matchLin; }
        outGainSm.skip (n);
        for (int i = 0; i < n; ++i) tpBlock = std::max (tpBlock, std::max (std::abs (L[i]), std::abs (R[i])));
    }
    else
    {
        dsp::AudioBlock<float> block (buffer);
        auto& o = *os[curOs];
        auto up = o.processSamplesUp (block);
        float* uL = up.getChannelPointer (0);
        float* uR = up.getChannelPointer (1);
        const int un = (int) up.getNumSamples();

        for (int k = 0; k < mm::NumModules; ++k)
        {
            const int m = order[(size_t) k].load();
            if (onParam[m]->load() > 0.5f) modules[m]->process (uL, uR, un);
            else if (m == mm::Max)         maxi->processDelayOnly (uL, uR, un);
        }
        const float og = mm::dbToGain (pOut->load());
        for (int i = 0; i < un; ++i) tpBlock = std::max (tpBlock, std::max (std::abs (uL[i]), std::abs (uR[i])));
        tpBlock *= og;   // true peak aproximado (pico en la señal sobremuestreada)

        o.processSamplesDown (block);

        const bool maxOn = onParam[mm::Max]->load() > 0.5f;
        const float ceilLin = mm::dbToGain (pMaxCeil->load());
        for (int i = 0; i < n; ++i)
        {
            const float g = outGainSm.getNextValue();
            L[i] *= g; R[i] *= g;
            if (maxOn && og <= 1.0001f) { L[i] = jlimit (-ceilLin, ceilLin, L[i]); R[i] = jlimit (-ceilLin, ceilLin, R[i]); }
            if (delta)
            {
                L[i] -= dryTmp[0][(size_t) i] * matchLin;
                R[i] -= dryTmp[1][(size_t) i] * matchLin;
            }
        }
    }

    // --- Medición de salida -------------------------------------------------
    float opk[2] = { 0, 0 };
    double sLR = 0, sLL = 0, sRR = 0;
    for (int i = 0; i < n; ++i)
    {
        opk[0] = std::max (opk[0], std::abs (L[i])); opk[1] = std::max (opk[1], std::abs (R[i]));
        sLR += (double) L[i] * R[i]; sLL += (double) L[i] * L[i]; sRR += (double) R[i] * R[i];
    }
    outPk[0].store (opk[0]); outPk[1].store (opk[1]);
    tpBlock = std::max (tpBlock, std::max (opk[0], opk[1]));
    tpHold = std::max (tpHold, tpBlock);
    truePeak.store (mm::gainToDb (tpHold));

    const double a = std::exp (-(double) n / (0.3 * baseSr));
    corrNum = a * corrNum + sLR; corrL = a * corrL + sLL; corrR = a * corrR + sRR;
    corr.store (corrL > 1e-9 && corrR > 1e-9 ? (float) (corrNum / std::sqrt (corrL * corrR)) : 1.0f);

    if (outMeter.process (L, R, n))
    {
        outM.store (outMeter.momentary); outS.store (outMeter.shortTerm);
        outI.store (outMeter.integrated); outLra.store (outMeter.lra);
        inS.store (inMeter.shortTerm); inI.store (inMeter.integrated);
        // Diferencia de loudness entrada/salida para comparar el bypass a igual volumen
        if (! bypass && ! delta && outMeter.shortTerm > -60.0f && inMeter.shortTerm > -60.0f)
        {
            const float target = jlimit (-24.0f, 24.0f, outMeter.shortTerm - inMeter.shortTerm);
            matchDb.store (matchDb.load() + 0.08f * (target - matchDb.load()));
        }
    }

    // Asistente
    if (assistState.load() == 1 && ! bypass)
    {
        assistMeter.process (L, R, n);
        assistSamples += n;
        assistProgress.store ((float) jmin (1.0, assistSamples / (8.0 * baseSr)));
        if (assistSamples >= 8.0 * baseSr)
        {
            if (assistMeter.integrated > -60.0f) { assistResult.store (assistMeter.integrated); assistState.store (2); }
            else if (assistSamples >= 20.0 * baseSr) assistState.store (3);
        }
    }

    // Datos para la interfaz
    float mid[4096];
    for (int start = 0; start < n; start += 4096)
    {
        const int len = std::min (4096, n - start);
        for (int i = 0; i < len; ++i) mid[i] = 0.5f * (L[start + i] + R[start + i]);
        spectrumFifo.push (mid, len);
    }
    {
        float sc[512];
        const int step = std::max (1, n / 256);
        int k = 0;
        for (int i = 0; i < n && k < 510; i += step) { sc[k++] = L[i]; sc[k++] = R[i]; }
        scopeFifo.push (sc, k);
    }
    histPt.peak = std::max (histPt.peak, maxi->inPeak.load());
    if (onParam[mm::Max]->load() > 0.5f) histPt.grMax = std::max (histPt.grMax, maxi->grDb.load());
    if (onParam[mm::Clip]->load() > 0.5f) histPt.grClip = std::max (histPt.grClip, clip->clipDb.load());
    histAcc += n;
    if (histAcc >= (int) (baseSr / 30.0))
    {
        historyFifo.push (&histPt, 1);
        histPt = {}; histAcc = 0;
    }
}

//==============================================================================
void MastermindAudioProcessor::startAssistant()
{
    assistResetPending.store (true);
    assistProgress.store (0);
    assistState.store (1);
}

void MastermindAudioProcessor::timerCallback()
{
    const int st = assistState.load();
    if (st == 2)
    {
        const float measured = assistResult.load();
        const float target = getTargetLufs();
        auto* thr = apvts.getParameter ("max_thr");
        auto* ceil = apvts.getParameter ("max_ceil");
        auto* on = apvts.getParameter (mm::moduleOnId (mm::Max));
        const float oldThr = apvts.getRawParameterValue ("max_thr")->load();
        const float newThr = jlimit (-24.0f, 0.0f, oldThr - (target - measured));
        auto set = [] (RangedAudioParameter* p, float v)
        { p->beginChangeGesture(); p->setValueNotifyingHost (p->convertTo0to1 (v)); p->endChangeGesture(); };
        undo.beginNewTransaction();
        set (thr, newThr);
        set (ceil, -1.0f);
        set (on, 1.0f);
        lastAssistantMessage = "Medido " + String (measured, 1) + String::fromUTF8 (" LUFS \xc2\xb7 Threshold ")
                             + String (newThr, 1) + " dB" + (newThr <= -23.9f ? String::fromUTF8 (" (al l\xc3\xadmite)") : String());
        ++assistantMessageSerial;
        assistState.store (0);
    }
    else if (st == 3)
    {
        lastAssistantMessage = String::fromUTF8 ("No lleg\xc3\xb3 se\xc3\xb1" "al: dale play y vuelve a intentarlo");
        ++assistantMessageSerial;
        assistState.store (0);
    }
}

//==============================================================================
void MastermindAudioProcessor::selectSlot (int s)
{
    s = jlimit (0, 1, s);
    if (s == curSlot) return;
    slots[curSlot] = apvts.copyState();
    if (slots[s].isValid()) apvts.replaceState (slots[s].createCopy());
    curSlot = s;
    readOrderFromState();
}

void MastermindAudioProcessor::getStateInformation (MemoryBlock& dest)
{
    auto state = apvts.copyState();
    ValueTree root ("Mastermind2");
    root.setProperty ("slot", curSlot, nullptr);
    root.appendChild (state, nullptr);
    if (slots[1 - curSlot].isValid())
    {
        ValueTree other ("OtherSlot");
        other.appendChild (slots[1 - curSlot].createCopy(), nullptr);
        root.appendChild (other, nullptr);
    }
    if (auto xml = root.createXml()) copyXmlToBinary (*xml, dest);
}

void MastermindAudioProcessor::setStateInformation (const void* data, int size)
{
    auto xml = getXmlFromBinary (data, size);
    if (xml == nullptr) return;
    auto root = ValueTree::fromXml (*xml);
    if (! root.hasType ("Mastermind2")) return;
    auto state = root.getChildWithName (apvts.state.getType());
    if (state.isValid()) apvts.replaceState (state);
    curSlot = jlimit (0, 1, (int) root.getProperty ("slot", 0));
    slots[0] = slots[1] = {};
    auto other = root.getChildWithName ("OtherSlot");
    if (other.isValid() && other.getNumChildren() > 0) slots[1 - curSlot] = other.getChild (0).createCopy();
    readOrderFromState();
}

#ifndef MASTERMIND_TEST
AudioProcessor* JUCE_CALLTYPE createPluginFilter() { return new MastermindAudioProcessor(); }
#endif
