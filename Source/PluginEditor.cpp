#include "PluginEditor.h"
#include "Presets.h"

using namespace juce;
using namespace ui;

namespace
{
constexpr int kW = 1200, kH = 760;
constexpr int kHeaderH = 56, kChainH = 80, kFooterH = 52, kMeterW = 272;

RangedAudioParameter* P (MastermindAudioProcessor& p, const String& id) { return p.apvts.getParameter (id); }

void setParam (MastermindAudioProcessor& p, const String& id, float v)
{
    if (auto* r = P (p, id)) r->setValueNotifyingHost (r->convertTo0to1 (v));
}

String fDb (float v)      { return fmtNum (v, 1, true) + " dB"; }
String fDbNeg (float v)   { return fmtNum (v, 1) + " dB"; }
String fPct (float v)     { return String (roundToInt (v)) + "%"; }
String fPctPlus (float v) { return (v > 0.5f ? "+" : "") + String (roundToInt (v)) + "%"; }
String fMs (float v)      { return v < 10.0f ? fmtNum (v, 1) + " ms" : String (roundToInt (v)) + " ms"; }

void iconUndo (Graphics& g, Rectangle<float> r, Colour c)
{
    Path p;
    const float x = r.getX(), y = r.getY(), s = r.getWidth() / 14.0f;
    p.startNewSubPath (x + 4 * s, y + 5 * s); p.lineTo (x + 9 * s, y + 5 * s);
    p.addArc (x + 6 * s, y + 5 * s, 6 * s, 6 * s, 0.0f, MathConstants<float>::pi);
    p.lineTo (x + 6 * s, y + 11 * s);
    p.startNewSubPath (x + 6 * s, y + 3 * s); p.lineTo (x + 4 * s, y + 5 * s); p.lineTo (x + 6 * s, y + 7 * s);
    g.setColour (c); g.strokePath (p, PathStrokeType (1.4f, PathStrokeType::curved, PathStrokeType::rounded));
}
void iconGear (Graphics& g, Rectangle<float> r, Colour c)
{
    const auto ctr = r.getCentre();
    g.setColour (c);
    g.drawEllipse (Rectangle<float> (4.4f, 4.4f).withCentre (ctr), 1.4f);
    for (int i = 0; i < 8; ++i)
    {
        const float a = i * MathConstants<float>::pi / 4.0f;
        g.drawLine (Line<float> (ctr.getPointOnCircumference (4.0f, a), ctr.getPointOnCircumference (6.5f, a)), 1.4f);
    }
}
void iconSpark (Graphics& g, Rectangle<float> r, Colour c)
{
    const auto ctr = r.getCentre();
    g.setColour (c);
    for (int i = 0; i < 8; ++i)
    {
        const float a = i * MathConstants<float>::pi / 4.0f;
        const float r0 = (i % 2 == 0) ? 3.0f : 2.0f, r1 = (i % 2 == 0) ? 6.5f : 4.5f;
        g.drawLine (Line<float> (ctr.getPointOnCircumference (r0, a), ctr.getPointOnCircumference (r1, a)), 1.4f);
    }
}
} // namespace

//==============================================================================
ChainTile::ChainTile (MastermindAudioProcessor& p, int m) : module (m), proc (p)
{
    onAtt = std::make_unique<ParameterAttachment> (*P (p, mm::moduleOnId (m)),
                [this] (float v) { isOn = v > 0.5f; repaint(); }, &p.undo);
    onAtt->sendInitialUpdate();
    setMouseCursor (MouseCursor::PointingHandCursor);
    setOpaque (true);
    setTooltip (u8 ("Clic: abrir \xc2\xb7 punto: activar/bypass \xc2\xb7 arrastrar: cambiar el orden"));
}

void ChainTile::setPosition (int pos, int) { position = pos; }

Rectangle<float> ChainTile::dotArea() const { return { 4.0f, 0.0f, 22.0f, (float) getHeight() }; }

void ChainTile::paint (Graphics& g)
{
    g.fillAll (col::bg);
    auto b = getLocalBounds().toFloat().reduced (0.5f);
    const auto acc = accentOf (*this);
    g.setColour (selected ? col::cardHi : col::card);
    g.fillRoundedRectangle (b, 8.0f);
    g.setColour (dropHover ? acc.withAlpha (0.8f) : (selected ? acc : col::track));
    g.drawRoundedRectangle (b, 8.0f, dropHover ? 2.0f : 1.0f);

    const auto dot = Rectangle<float> (8.0f, 8.0f).withCentre ({ 15.0f, b.getCentreY() });
    g.setColour (isOn ? acc : Colour (0xff4a4e55));
    g.fillEllipse (dot);

    auto t = b.withTrimmedLeft (28.0f).withTrimmedRight (6.0f);
    g.setColour (isOn ? col::text : col::dim);
    g.setFont (uiFont (13.0f, true));
    g.drawText (mm::moduleName (module), t.withTrimmedBottom (b.getHeight() * 0.42f).withTrimmedTop (6), Justification::bottomLeft);
    g.setColour (col::dim);
    g.setFont (monoFont (11.0f));
    g.drawFittedText (isOn ? info : String ("Bypass"), t.withTrimmedTop (b.getHeight() * 0.56f).toNearestInt(),
                      Justification::topLeft, 1, 0.85f);
}

void ChainTile::mouseDown (const MouseEvent& e)
{
    dragging = false;
    if (dotArea().contains (e.position))
        onAtt->setValueAsCompleteGesture (isOn ? 0.0f : 1.0f);
    else if (onSelect)
        onSelect (module);
}

void ChainTile::mouseDrag (const MouseEvent& e)
{
    if (dragging || e.getDistanceFromDragStart() < 8) return;
    if (auto* c = DragAndDropContainer::findParentDragContainerFor (this))
    {
        dragging = true;
        c->startDragging (var (position), this);
    }
}

void ChainTile::itemDropped (const SourceDetails& d)
{
    dropHover = false;
    repaint();
    if (onMove) onMove ((int) d.description, position);
}

//==============================================================================
Display::Display (MastermindAudioProcessor& p) : proc (p) { setOpaque (true); }

float Display::param (const String& id) const { return proc.apvts.getRawParameterValue (id)->load(); }

Rectangle<float> Display::plot() const { return getLocalBounds().toFloat().reduced (14.0f, 0.0f).withTrimmedTop (32.0f).withTrimmedBottom (24.0f); }

float Display::xForFreq (float f, float lo, float hi) const
{
    const auto p = plot();
    return p.getX() + p.getWidth() * std::log (jlimit (lo, hi, f) / lo) / std::log (hi / lo);
}
float Display::freqForX (float x, float lo, float hi) const
{
    const auto p = plot();
    return lo * std::pow (hi / lo, jlimit (0.0f, 1.0f, (x - p.getX()) / p.getWidth()));
}
float Display::yForDb (float db, float range) const
{
    const auto p = plot();
    return p.getCentreY() - (db / range) * p.getHeight() * 0.5f;
}

bool Display::pullData()
{
    bool any = false;
    float tmp[4096];
    for (;;)
    {
        const int got = proc.spectrumFifo.pop (tmp, 4096);
        if (got == 0) break;
        for (int i = 0; i < got; ++i) { ring[(size_t) ringPos] = tmp[i]; ringPos = (ringPos + 1) % fftSize; }
        newSamples += got;
        any = true;
    }
    if (newSamples >= 1024)
    {
        newSamples = 0;
        for (int i = 0; i < fftSize; ++i) fftData[(size_t) i] = ring[(size_t) ((ringPos + i) % fftSize)];
        std::fill (fftData.begin() + fftSize, fftData.end(), 0.0f);
        window.multiplyWithWindowingTable (fftData.data(), (size_t) fftSize);
        fft.performFrequencyOnlyForwardTransform (fftData.data());
        for (int i = 0; i < fftSize / 2; ++i)
        {
            const float db = Decibels::gainToDecibels (fftData[(size_t) i] * 4.0f / fftSize, -140.0f);
            auto& s = spec[(size_t) i];
            s = db > s ? 0.5f * s + 0.5f * db : std::max (db, s - 1.5f);
        }
    }

    float sc[2048];
    const int ns = proc.scopeFifo.pop (sc, 2048);
    for (int i = 0; i < ns; ++i) { scope[(size_t) scopePos] = sc[i]; scopePos = (scopePos + 1) % (int) scope.size(); }

    HistoryPoint hp[64];
    const int nh = proc.historyFifo.pop (hp, 64);
    for (int i = 0; i < nh; ++i) { history[(size_t) histPos] = hp[i]; histPos = (histPos + 1) % (int) history.size(); }
    return any || nh > 0 || ns > 0;
}

void Display::drawFreqGrid (Graphics& g, float lo, float hi)
{
    const auto p = plot();
    g.setFont (monoFont (10.0f));
    const float fs[] = { 30, 50, 100, 200, 300, 500, 1000, 2000, 5000, 10000, 20000 };
    for (float f : fs)
    {
        if (f < lo || f > hi) continue;
        const float x = xForFreq (f, lo, hi);
        g.setColour (col::outline);
        g.drawVerticalLine (roundToInt (x), p.getY(), p.getBottom());
        g.setColour (col::dim.withAlpha (0.8f));
        const String t = f >= 1000 ? String (roundToInt (f / 1000)) + "k" : String (roundToInt (f));
        g.drawText (t, Rectangle<float> (x - 20, p.getBottom() + 4, 40, 14), Justification::centred);
    }
}

void Display::drawSpectrum (Graphics& g, float lo, float hi)
{
    const auto p = plot();
    const double sr = proc.getSampleRateSafe();
    Path path;
    bool started = false;
    for (float x = p.getX(); x <= p.getRight(); x += 3.0f)
    {
        const float f0 = freqForX (x, lo, hi), f1 = freqForX (x + 3.0f, lo, hi);
        int b0 = (int) (f0 / sr * fftSize), b1 = (int) (f1 / sr * fftSize);
        b0 = jlimit (1, fftSize / 2 - 1, b0); b1 = jlimit (b0, fftSize / 2 - 1, b1);
        float db = -140.0f;
        for (int b = b0; b <= b1; ++b) db = std::max (db, spec[(size_t) b]);
        db += 3.0f * std::log2 (std::max (f0, 1.0f) / 1000.0f);        // inclinación de 3 dB/oct
        const float frac = jlimit (0.0f, 1.0f, (db + 84.0f) / 84.0f);
        const float y = p.getBottom() - frac * p.getHeight();
        if (! started) { path.startNewSubPath (x, p.getBottom()); started = true; }
        path.lineTo (x, y);
    }
    path.lineTo (p.getRight(), p.getBottom());
    path.closeSubPath();
    g.setColour (col::panel.interpolatedWith (col::wave, 0.55f));   // color opaco: rellenar es más barato
    g.fillPath (path);
    g.setColour (col::wave.brighter (0.3f));
    g.strokePath (path, PathStrokeType (1.0f));
}

juce::Point<float> Display::nodePos (int b) const
{
    return { xForFreq (param (mm::eqId (b, "freq"))), yForDb (param (mm::eqId (b, "gain")), 15.0f) };
}

int Display::bandAt (juce::Point<float> pt) const
{
    int best = -1; float bestD = 14.0f;
    for (int b = 0; b < mm::kNumEqBands; ++b)
    {
        const float d = nodePos (b).getDistanceFrom (pt);
        if (d < bestD) { bestD = d; best = b; }
    }
    return best;
}

void Display::drawEq (Graphics& g)
{
    const auto p = plot();
    const auto acc = accentOf (*this);
    drawFreqGrid (g, 20, 20000);
    drawSpectrum (g, 20, 20000);

    g.setFont (monoFont (10.0f));
    for (float db : { -12.0f, -6.0f, 0.0f, 6.0f, 12.0f })
    {
        const float y = yForDb (db, 15.0f);
        g.setColour (db == 0.0f ? col::outline2 : col::outline);
        g.drawHorizontalLine (roundToInt (y), p.getX(), p.getRight());
        g.setColour (col::dim);
        g.drawText (fmtNum (db, 0, true), Rectangle<float> (p.getRight() - 30, y - 14, 28, 12), Justification::centredRight);
    }

    const double sr = proc.getSampleRateSafe();
    mm::BiquadCoeffs c[mm::kNumEqBands];
    int ms[mm::kNumEqBands];
    for (int b = 0; b < mm::kNumEqBands; ++b)
    {
        c[b] = mm::EqModule::design (b, sr, param (mm::eqId (b, "freq")), param (mm::eqId (b, "q")), param (mm::eqId (b, "gain")));
        ms[b] = (int) param (mm::eqId (b, "ms"));
    }
    const float lc = param ("eq_lowcut");
    const auto hp1 = mm::BiquadCoeffs::highPass (sr, lc, 0.5412), hp2 = mm::BiquadCoeffs::highPass (sr, lc, 1.3066);

    // curva total (estéreo/mid) y curva side si hay bandas en side; se recalcula solo si cambian los parámetros
    String key = String (lc) + "|" + String (p.getWidth()) + "|" + String (sr);
    for (int b = 0; b < mm::kNumEqBands; ++b)
        key << "|" << param (mm::eqId (b, "freq")) << "," << param (mm::eqId (b, "gain")) << "," << param (mm::eqId (b, "q")) << "," << ms[b];
    const bool rebuild = key != eqKey;
    eqKey = key;
    for (int pass = 0; pass < 2; ++pass)
    {
        if (! rebuild)
        {
            if (! eqPath[pass].isEmpty())
            {
                g.setColour (pass == 0 ? acc : acc.withAlpha (0.45f));
                g.strokePath (eqPath[pass], PathStrokeType (pass == 0 ? 2.0f : 1.4f));
            }
            continue;
        }
        eqPath[pass].clear();
        bool any = pass == 0;
        for (int b = 0; b < mm::kNumEqBands; ++b) if (pass == 1 && ms[b] == 2 && std::abs (param (mm::eqId (b, "gain"))) > 0.01f) any = true;
        if (! any) continue;
        Path path;
        for (float x = p.getX(); x <= p.getRight(); x += 2.0f)
        {
            const float f = freqForX (x);
            double db = 0.0;
            if (lc > 10.5f) db += 20.0 * std::log10 (hp1.magnitude (f, sr) * hp2.magnitude (f, sr));
            for (int b = 0; b < mm::kNumEqBands; ++b)
            {
                const bool use = pass == 0 ? ms[b] != 2 : ms[b] == 2;
                if (use) db += 20.0 * std::log10 (std::max (1e-6, c[b].magnitude (f, sr)));
            }
            const float y = jlimit (p.getY(), p.getBottom(), yForDb ((float) db, 15.0f));
            if (x == p.getX()) path.startNewSubPath (x, y); else path.lineTo (x, y);
        }
        eqPath[pass] = path;
        g.setColour (pass == 0 ? acc : acc.withAlpha (0.45f));
        g.strokePath (path, PathStrokeType (pass == 0 ? 2.0f : 1.4f));
    }

    for (int b = 0; b < mm::kNumEqBands; ++b)
    {
        const auto pt = nodePos (b);
        const bool sel = b == selectedBand;
        const bool active = std::abs (param (mm::eqId (b, "gain"))) > 0.01f;
        const auto r = Rectangle<float> (sel ? 20.0f : 16.0f, sel ? 20.0f : 16.0f).withCentre (pt);
        g.setColour (active || sel ? acc : col::bg);
        g.fillEllipse (r);
        g.setColour (sel ? col::text : acc);
        g.drawEllipse (r, sel ? 2.0f : 1.2f);
        g.setColour (active || sel ? col::ink : acc);
        g.setFont (monoFont (10.5f));
        const String lbl = ms[b] == 1 ? "M" : ms[b] == 2 ? "S" : String (b + 1);
        g.drawText (lbl, r, Justification::centred);
    }
}

void Display::drawHistory (Graphics& g, bool clipMode)
{
    auto p = plot();
    if (clipMode) p = p.withTrimmedRight (p.getHeight() + 30.0f);   // deja sitio a la curva de transferencia
    const auto acc = accentOf (*this);
    const int n = (int) history.size();
    const float w = p.getWidth() / n;
    const float ceilDb = clipMode ? param ("clip_ceil") : param ("max_ceil");
    auto fracFor = [] (float db) { return jlimit (0.0f, 1.0f, (db + 36.0f) / 48.0f); };   // -36..+12 dB
    float grMaxSeen = 0;
    for (int i = 0; i < n; ++i)
    {
        const auto& h = history[(size_t) ((histPos + i) % n)];
        const float lvlDb = clipMode ? mm::gainToDb (mm::dbToGain (ceilDb) * mm::dbToGain (h.grClip)) : mm::gainToDb (h.peak);
        const float half = fracFor (lvlDb) * p.getHeight() * 0.5f;
        const float x = p.getX() + i * w;
        g.setColour (col::wave);
        g.fillRect (x, p.getCentreY() - half, std::max (1.0f, w - 1.0f), half * 2.0f);
        const float gr = clipMode ? h.grClip : h.grMax;
        grMaxSeen = std::max (grMaxSeen, gr);
        if (gr > 0.05f)
        {
            g.setColour (acc.withAlpha (0.55f));
            g.fillRect (x, p.getY(), std::max (1.0f, w - 1.0f), jmin (1.0f, gr / 12.0f) * p.getHeight() * 0.5f);
        }
    }
    const float yc = p.getCentreY() - fracFor (ceilDb) * p.getHeight() * 0.5f;
    g.setColour (acc.withAlpha (0.8f));
    const float dashes[] = { 4.0f, 4.0f };
    g.drawDashedLine (Line<float> (p.getX(), yc, p.getRight(), yc), dashes, 2, 1.0f);
    g.setFont (monoFont (11.0f));
    g.drawText ((clipMode ? "Techo " : "Ceiling ") + fmtNum (ceilDb, 1) + (clipMode ? " dB" : " dBTP"),
                Rectangle<float> (p.getRight() - 200, yc - 18, 196, 14), Justification::centredRight);
    g.setColour (col::text);
    g.drawText ((clipMode ? u8 ("Recorte m\xc3\xa1x ") : u8 ("GR m\xc3\xa1x ")) + fmtNum (-grMaxSeen, 1) + " dB",
                Rectangle<float> (p.getRight() - 200, (float) getHeight() - 22, 196, 16), Justification::centredRight);
}

void Display::drawClipCurve (Graphics& g)
{
    // Curva de transferencia del clipper en un recuadro a la derecha
    const auto acc = accentOf (*this);
    const auto p = plot();
    auto box = Rectangle<float> (p.getHeight(), p.getHeight()).withPosition (p.getRight() - p.getHeight(), p.getY());
    g.setColour (col::bg.withAlpha (0.85f)); g.fillRoundedRectangle (box.expanded (6), 6.0f);
    g.setColour (col::outline2); g.drawRoundedRectangle (box.expanded (6), 6.0f, 1.0f);
    const float c = mm::dbToGain (param ("clip_ceil")), gdrv = mm::dbToGain (param ("clip_drive"));
    const float k = param ("clip_knee") * 0.01f * 0.6f;
    auto map = [&] (float xin, float yout)
    { return juce::Point<float> (box.getX() + (xin + 1.5f) / 3.0f * box.getWidth(), box.getBottom() - (yout + 1.5f) / 3.0f * box.getHeight()); };
    g.setColour (col::outline2);
    g.drawLine (Line<float> (map (-1.5f, 0), map (1.5f, 0)), 1.0f);
    g.drawLine (Line<float> (map (0, -1.5f), map (0, 1.5f)), 1.0f);
    Path path;
    for (int i = 0; i <= 120; ++i)
    {
        const float x = -1.5f + 3.0f * i / 120.0f;
        const float y = c * mm::softClip (x * gdrv / c, k);
        const auto pt = map (x, y);
        if (i == 0) path.startNewSubPath (pt); else path.lineTo (pt);
    }
    g.setColour (acc); g.strokePath (path, PathStrokeType (2.0f));
    g.setColour (col::dim); g.setFont (uiFont (10.5f));
    g.drawText ("Transferencia", box.withHeight (14).translated (0, -2), Justification::centredLeft);
}

void Display::drawImager (Graphics& g)
{
    const auto acc = accentOf (*this);
    const auto p = plot();
    auto sq = Rectangle<float> (p.getHeight(), p.getHeight()).withPosition (p.getX(), p.getY());
    const auto c = sq.getCentre();
    const float r = sq.getWidth() * 0.5f;
    g.setColour (col::outline);
    g.drawEllipse (sq.reduced (2.0f), 1.0f);
    g.drawLine (c.x, sq.getY(), c.x, sq.getBottom(), 1.0f);
    g.drawLine (sq.getX(), c.y, sq.getRight(), c.y, 1.0f);
    g.setColour (col::dim); g.setFont (monoFont (10.0f));
    g.drawText ("M", Rectangle<float> (c.x + 4, sq.getY(), 12, 12), Justification::centredLeft);
    g.drawText ("L", Rectangle<float> (sq.getX() + r * 0.25f, sq.getY() + r * 0.25f, 12, 12), Justification::centred);
    g.drawText ("R", Rectangle<float> (sq.getRight() - r * 0.25f - 12, sq.getY() + r * 0.25f, 12, 12), Justification::centred);

    float peak = 1e-3f;
    for (size_t i = 0; i + 1 < scope.size(); i += 2) peak = std::max (peak, std::max (std::abs (scope[i]), std::abs (scope[i + 1])));
    const float sc = 0.66f / std::max (0.25f, peak);
    g.setColour (acc.withAlpha (0.55f));
    {
        Graphics::ScopedSaveState clipScope (g);
        g.reduceClipRegion (sq.toNearestInt());
        for (size_t i = 0; i + 1 < scope.size(); i += 2)
        {
            const float l = scope[i] * sc, rr = scope[i + 1] * sc;
            const float x = (rr - l) * 0.7071f, y = (l + rr) * 0.7071f;
            g.fillRect (c.x + x * r - 0.75f, c.y - y * r - 0.75f, 1.5f, 1.5f);
        }
    }

    // anchos por banda
    auto area = p.withTrimmedLeft (sq.getWidth() + 40.0f);
    const char* ids[] = { "img_lo", "img_mid", "img_hi" };
    const char* names[] = { "Graves", "Medios", "Agudos" };
    const float bw = (area.getWidth() - 40.0f) / 3.0f;
    for (int b = 0; b < 3; ++b)
    {
        auto col = Rectangle<float> (area.getX() + b * (bw + 20.0f), area.getY() + 10, bw, area.getHeight() - 30);
        const float v = param (ids[b]);
        g.setColour (col::card); g.fillRoundedRectangle (col, 6.0f);
        const float frac = v / 200.0f;
        auto fill = col.withTrimmedTop (col.getHeight() * (1.0f - frac));
        g.setColour (acc.withAlpha (0.35f)); g.fillRoundedRectangle (fill, 6.0f);
        const float y100 = col.getY() + col.getHeight() * 0.5f;
        g.setColour (col::dim); g.drawHorizontalLine (roundToInt (y100), col.getX(), col.getRight());
        g.setColour (col::text); g.setFont (monoFont (14.0f));
        g.drawText (fPct (v), col.withHeight (24).translated (0, 6), Justification::centred);
        g.setColour (col::dim); g.setFont (uiFont (10.5f));
        g.drawText (upper (names[b]), Rectangle<float> (col.getX(), col.getBottom() + 4, bw, 14), Justification::centred);
    }
    g.setColour (col::text); g.setFont (monoFont (11.0f));
    g.drawText (u8 ("Correlaci\xc3\xb3n ") + fmtNum (proc.corr.load(), 2, true),
                Rectangle<float> (sq.getX(), (float) getHeight() - 22, 200, 16), Justification::centredLeft);
}

void Display::drawBands (Graphics& g, const char* xloId, const char* xhiId, const float values[3], float maxV,
                         const String& unit, bool fromTop)
{
    const auto acc = accentOf (*this);
    const auto p = plot();
    drawFreqGrid (g, 20, 20000);
    drawSpectrum (g, 20, 20000);
    const float xs[] = { p.getX(), xForFreq (param (xloId)), xForFreq (param (xhiId)), p.getRight() };
    for (int b = 0; b < 3; ++b)
    {
        const float frac = jlimit (0.0f, 1.0f, values[b] / maxV);
        auto band = Rectangle<float> (xs[b] + 2, p.getY(), xs[b + 1] - xs[b] - 4, p.getHeight());
        g.setColour (acc.withAlpha (0.28f));
        if (fromTop) g.fillRect (band.withHeight (frac * p.getHeight()));
        else         g.fillRect (band.withTrimmedTop ((1.0f - frac) * p.getHeight()));
        g.setColour (col::text); g.setFont (monoFont (12.0f));
        const String t = unit == "dB" ? fmtNum (-values[b], 1) + " dB" : String (roundToInt (values[b])) + unit;
        g.drawText (t, band.withHeight (20).translated (0, fromTop ? frac * p.getHeight() + 2 : 4), Justification::centred);
    }
    g.setColour (acc);
    for (int i = 1; i <= 2; ++i) g.drawVerticalLine (roundToInt (xs[i]), p.getY(), p.getBottom());
}

void Display::paint (Graphics& g)
{
    g.fillAll (col::bg);
    auto b = getLocalBounds().toFloat().reduced (0.5f);
    g.setColour (col::panel); g.fillRoundedRectangle (b, 10.0f);
    g.setColour (col::outline); g.drawRoundedRectangle (b, 10.0f, 1.0f);

    Graphics::ScopedSaveState ss (g);
    g.reduceClipRegion (getLocalBounds().reduced (1));

    String label;
    const auto acc = accentOf (*this);
    switch (module)
    {
        case mm::EQ:  label = u8 ("Respuesta y espectro \xc2\xb7 arrastra los puntos, rueda = Q"); drawEq (g); break;
        case mm::Dyn:
        {
            label = u8 ("Reducci\xc3\xb3n de ganancia por banda");
            const float v[3] = { proc.dyn->grDb[0].load(), proc.dyn->grDb[1].load(), proc.dyn->grDb[2].load() };
            drawBands (g, "dyn_xlo", "dyn_xhi", v, 12.0f, "dB", true);
            break;
        }
        case mm::Exc:
        {
            label = u8 ("Armon\xc3\xad" "a por banda");
            const float v[3] = { param ("exc_lo"), param ("exc_mid"), param ("exc_hi") };
            // el exciter usa cruces fijos a 200 Hz y 4 kHz
            const auto p = plot();
            drawFreqGrid (g, 20, 20000); drawSpectrum (g, 20, 20000);
            const float xs[] = { p.getX(), xForFreq (200.0f), xForFreq (4000.0f), p.getRight() };
            for (int k = 0; k < 3; ++k)
            {
                auto band = Rectangle<float> (xs[k] + 2, p.getY(), xs[k + 1] - xs[k] - 4, p.getHeight());
                g.setColour (acc.withAlpha (0.28f));
                g.fillRect (band.withTrimmedTop ((1.0f - v[k] / 100.0f) * p.getHeight()));
                g.setColour (col::text); g.setFont (monoFont (12.0f));
                g.drawText (fPct (v[k]), band.withHeight (20).translated (0, 4), Justification::centred);
            }
            break;
        }
        case mm::Img: label = u8 ("Vectorscopio y ancho por banda"); drawImager (g); break;
        case mm::Low:
        {
            label = u8 ("Graves \xc2\xb7 zona mono y peso del sub");
            const auto p = plot();
            drawFreqGrid (g, 20, 1000); drawSpectrum (g, 20, 1000);
            const float mf = param ("low_mono");
            if (mf >= 20.0f)
            {
                const float x = xForFreq (mf, 20, 1000);
                g.setColour (acc.withAlpha (0.16f)); g.fillRect (p.withRight (x));
                g.setColour (acc); g.drawVerticalLine (roundToInt (x), p.getY(), p.getBottom());
                g.setFont (monoFont (11.0f));
                g.drawText ("MONO < " + fmtHz (mf), Rectangle<float> (x - 150, p.getY() + 6, 144, 14), Justification::centredRight);
            }
            const double sr = proc.getSampleRateSafe();
            const auto sh = mm::BiquadCoeffs::lowShelf (sr, param ("low_wfreq"), 0.8, param ("low_weight"));
            Path path;
            for (float x = p.getX(); x <= p.getRight(); x += 2.0f)
            {
                const float f = freqForX (x, 20, 1000);
                const float y = yForDb ((float) (20.0 * std::log10 (sh.magnitude (f, sr))), 12.0f);
                if (x == p.getX()) path.startNewSubPath (x, y); else path.lineTo (x, y);
            }
            g.setColour (col::text.withAlpha (0.8f)); g.strokePath (path, PathStrokeType (1.6f));
            break;
        }
        case mm::Clip: label = u8 ("Recorte \xc2\xb7 \xc3\xbaltimos 8 s"); drawHistory (g, true); drawClipCurve (g); break;
        default:       label = u8 ("Reducci\xc3\xb3n de ganancia \xc2\xb7 \xc3\xbaltimos 8 s"); drawHistory (g, false); break;
    }

    g.setColour (col::dim);
    g.setFont (uiFont (11.0f));
    g.drawText (upper (label), Rectangle<int> (18, 10, getWidth() - 36, 14), Justification::centredLeft);
}

void Display::mouseDown (const MouseEvent& e)
{
    if (module != mm::EQ) return;
    const int b = bandAt (e.position);
    if (b < 0) return;
    selectedBand = b;
    dragBand = b;
    if (onBandSelected) onBandSelected (b);
    proc.undo.beginNewTransaction();
    P (proc, mm::eqId (b, "freq"))->beginChangeGesture();
    P (proc, mm::eqId (b, "gain"))->beginChangeGesture();
    repaint();
}

void Display::mouseDrag (const MouseEvent& e)
{
    if (module != mm::EQ || dragBand < 0) return;
    const auto p = plot();
    setParam (proc, mm::eqId (dragBand, "freq"), freqForX (e.position.x));
    const float db = jlimit (-12.0f, 12.0f, (p.getCentreY() - e.position.y) / (p.getHeight() * 0.5f) * 15.0f);
    setParam (proc, mm::eqId (dragBand, "gain"), db);
    repaint();
}

void Display::mouseUp (const MouseEvent&)
{
    if (dragBand >= 0)
    {
        P (proc, mm::eqId (dragBand, "freq"))->endChangeGesture();
        P (proc, mm::eqId (dragBand, "gain"))->endChangeGesture();
    }
    dragBand = -1;
}

void Display::mouseWheelMove (const MouseEvent& e, const MouseWheelDetails& w)
{
    if (module != mm::EQ) return;
    int b = bandAt (e.position);
    if (b < 0) b = selectedBand;
    auto* q = P (proc, mm::eqId (b, "q"));
    q->beginChangeGesture();
    q->setValueNotifyingHost (jlimit (0.0f, 1.0f, q->getValue() + w.deltaY * 0.15f));
    q->endChangeGesture();
    repaint();
}

void Display::mouseDoubleClick (const MouseEvent& e)
{
    if (module != mm::EQ) return;
    const int b = bandAt (e.position);
    if (b < 0) return;
    auto* gp = P (proc, mm::eqId (b, "gain"));
    gp->beginChangeGesture(); gp->setValueNotifyingHost (gp->getDefaultValue()); gp->endChangeGesture();
    repaint();
}

//==============================================================================
MeterPanel::MeterPanel (MastermindAudioProcessor& p) : proc (p), target (p.apvts, { "Club", "Streaming" }, true)
{
    target.attach ("target");
    addAndMakeVisible (target);
    setOpaque (true);
}

void MeterPanel::resized()
{
    target.setBounds (getWidth() - 18 - 140, 16, 140, 28);
    bigArea = { 18, 56, getWidth() - 36, 74 };
}

void MeterPanel::mouseDown (const MouseEvent& e)
{
    if (bigArea.contains (e.getPosition())) proc.resetLoudness();
}

void MeterPanel::update()
{
    const float v[4] = { proc.inPk[0].load(), proc.inPk[1].load(), proc.outPk[0].load(), proc.outPk[1].load() };
    bool barsChanged = false;
    for (int i = 0; i < 4; ++i)
    {
        const float db = jmax (-60.0f, mm::gainToDb (v[i]));
        const float np = db > pk[i] ? db : jmax (-60.0f, pk[i] - 1.2f);
        const float nh = db > hold[i] ? db : jmax (-60.0f, hold[i] - 0.25f);
        if (std::abs (np - pk[i]) > 0.05f || std::abs (nh - hold[i]) > 0.05f) barsChanged = true;
        pk[i] = np; hold[i] = nh;
    }
    if (barsChanged) repaint (0, 290, getWidth(), getHeight() - 290);

    // Los números cambian poco: se revisan 10 veces por segundo y solo se redibujan si cambian
    if (++textTick >= 3)
    {
        textTick = 0;
        const String key = String (proc.outI.load(), 1) + String (proc.outS.load(), 1) + String (proc.truePeak.load(), 1)
                         + String (proc.outLra.load(), 1) + String (proc.corr.load(), 2) + String (proc.getTargetLufs());
        if (key != lastTextKey) { lastTextKey = key; repaint (0, 50, getWidth(), 240); }
    }
}

void MeterPanel::paint (Graphics& g)
{
    const auto acc = accentOf (*this);
    g.fillAll (col::panel);
    g.setColour (col::outline); g.drawVerticalLine (0, 0.0f, (float) getHeight());

    const int x = 18, w = getWidth() - 36;
    const bool textVisible = g.getClipBounds().getY() < 290;   // al redibujar solo las barras se salta el texto
    if (textVisible)
    {
    g.setColour (col::dim); g.setFont (uiFont (11.0f));
    g.drawText ("LOUDNESS", x, 16, 100, 28, Justification::centredLeft);

    const float I = proc.outI.load();
    g.setColour (col::text); g.setFont (monoFont (44.0f));
    const String big = I > -99.0f ? fmtNum (I, 1) : u8 ("\xe2\x80\x94");
    g.drawText (big, x, 58, w, 48, Justification::centredLeft);
    const int bigW = monoFont (44.0f).getStringWidth (big);
    g.setColour (col::dim); g.setFont (uiFont (13.0f));
    g.drawText ("LUFS integrado", x + bigW + 10, 76, w - bigW - 10, 24, Justification::centredLeft);
    g.setFont (uiFont (10.5f));
    g.drawText ("clic para reiniciar", x, 106, w, 14, Justification::centredLeft);

    const float tgt = proc.getTargetLufs();
    g.setColour (acc); g.setFont (uiFont (12.0f));
    String line = "Objetivo " + fmtNum (tgt, 0) + " LUFS";
    if (I > -99.0f) line += u8 (" \xc2\xb7 ") + fmtNum (I - tgt, 1, true) + " LU";
    g.drawText (line, x, 128, w, 18, Justification::centredLeft);

    // Celdas
    const float S = proc.outS.load(), tp = proc.truePeak.load();
    const String cells[4][2] = {
        { "Short-term", S > -99.0f ? fmtNum (S, 1) : u8 ("\xe2\x80\x94") },
        { "True peak",  tp > -99.0f ? fmtNum (tp, 1) + " dB" : u8 ("\xe2\x80\x94") },
        { "LRA",        String (proc.outLra.load(), 1) + " LU" },
        { u8 ("Correlaci\xc3\xb3n"), fmtNum (proc.corr.load(), 2, true) } };
    const int cw = (w - 8) / 2;
    for (int i = 0; i < 4; ++i)
    {
        Rectangle<float> r ((float) (x + (i % 2) * (cw + 8)), (float) (156 + (i / 2) * 64), (float) cw, 56.0f);
        g.setColour (col::card); g.fillRoundedRectangle (r, 8.0f);
        g.setColour (col::dim); g.setFont (uiFont (11.0f));
        g.drawText (cells[i][0], r.reduced (10, 8).withHeight (14), Justification::centredLeft);
        const bool warn = i == 1 && tp > proc.apvts.getRawParameterValue ("max_ceil")->load() + 0.05f;
        g.setColour (warn ? Colour (0xffe86a5c) : col::text); g.setFont (monoFont (16.0f));
        g.drawText (cells[i][1], r.reduced (10, 8).withTrimmedTop (18), Justification::centredLeft);
    }

    }

    // Barras de nivel
    const char* names[] = { "In L", "In R", "Out L", "Out R" };
    const int top = 300, bottom = getHeight() - 30;
    const int barW = 16, gap = 22, total = 4 * barW + 3 * gap;
    int bx = (getWidth() - total) / 2;
    auto yFor = [&] (float db) { return (float) bottom - jlimit (0.0f, 1.0f, (db + 48.0f) / 48.0f) * (float) (bottom - top); };
    g.setFont (monoFont (9.5f));
    for (float db : { 0.0f, -6.0f, -12.0f, -24.0f, -36.0f })
    {
        g.setColour (col::dim.withAlpha (0.7f));
        g.drawText (fmtNum (db, 0), bx - 36, (int) yFor (db) - 6, 30, 12, Justification::centredRight);
    }
    for (int i = 0; i < 4; ++i, bx += barW + gap)
    {
        Rectangle<float> r ((float) bx, (float) top, (float) barW, (float) (bottom - top));
        g.setColour (Colour (0xff1c1e22)); g.fillRoundedRectangle (r, 3.0f);
        const float y = yFor (pk[i]);
        g.setColour (i > 1 ? acc : col::cool);
        g.fillRoundedRectangle (r.withTop (y), 3.0f);
        g.setColour (col::text.withAlpha (0.8f));
        g.fillRect (r.getX(), yFor (hold[i]), r.getWidth(), 1.5f);
        g.setColour (col::dim); g.setFont (uiFont (10.5f));
        g.drawText (names[i], bx - 12, bottom + 6, barW + 24, 14, Justification::centred);
    }
}

//==============================================================================
MainContent::MainContent (MastermindAudioProcessor& p)
    : proc (p), display (p), meters (p), osSeg (p.apvts, { u8 ("1\xc3\x97"), u8 ("2\xc3\x97"), u8 ("4\xc3\x97") }, true)
{
    setLookAndFeel (&look);
    setAccent ((int) proc.apvts.state.getProperty ("accent", 0));

    title = ImageCache::getFromMemory (BinaryData::title_mastermind_png, BinaryData::title_mastermind_pngSize);
    if (title.isValid())   // se escala una sola vez (a 2x para pantallas de alta densidad)
        title = title.rescaled (roundToInt (44.0f * title.getWidth() / title.getHeight()), 44, Graphics::highResamplingQuality);
    two = ImageCache::getFromMemory (BinaryData::title_two_png, BinaryData::title_two_pngSize);
    if (two.isValid()) two = two.rescaled (roundToInt (34.0f * two.getWidth() / two.getHeight()), 34, Graphics::highResamplingQuality);
    company = ImageCache::getFromMemory (BinaryData::title_nazari_png, BinaryData::title_nazari_pngSize);
    if (company.isValid())   // "Nazari Software" con la misma fuente que el título
        company = company.rescaled (roundToInt (26.0f * company.getWidth() / company.getHeight()), 26, Graphics::highResamplingQuality);

    // Cabecera
    presetBox.addItemList (mm::presetNames(), 1);
    presetBox.setTextWhenNothingSelected ("Preset");
    presetBox.onChange = [this]
    {
        const int idx = presetBox.getSelectedItemIndex();
        if (idx >= 0) { mm::applyPreset (proc, idx); layoutChain(); status = "Preset: " + presetBox.getText(); statusTicks = 90; }
    };
    addAndMakeVisible (presetBox);

    assistant.icon = iconSpark;
    assistant.setTooltip (u8 ("Escucha 8 s de la canci\xc3\xb3n y ajusta el Threshold del Maximizer al objetivo (Club o Streaming)"));
    assistant.onClick = [this] { if (proc.getAssistantState() == 0) proc.startAssistant(); };
    addAndMakeVisible (assistant);

    slotA.onClick = [this] { proc.selectSlot (0); layoutChain(); };
    slotB.onClick = [this] { proc.selectSlot (1); layoutChain(); };
    slotA.setTooltip (u8 ("Comparaci\xc3\xb3n A/B")); slotB.setTooltip (u8 ("Comparaci\xc3\xb3n A/B"));
    addAndMakeVisible (slotA); addAndMakeVisible (slotB);

    undoBtn.icon = iconUndo; undoBtn.setTooltip ("Deshacer");
    undoBtn.onClick = [this] { proc.undo.undo(); layoutChain(); };
    settingsBtn.icon = iconGear; settingsBtn.setTooltip ("Ajustes");
    settingsBtn.onClick = [this] { showSettings(); };
    addAndMakeVisible (undoBtn); addAndMakeVisible (settingsBtn);

    // Cadena
    for (int m = 0; m < mm::NumModules; ++m)
    {
        auto* t = tiles.add (new ChainTile (proc, m));
        t->onSelect = [this] (int mod) { selectModule (mod); };
        t->onMove = [this] (int from, int to) { proc.moveModule (from, to); layoutChain(); };
        addAndMakeVisible (t);
    }
    addBtn.setTooltip (u8 ("Activar o desactivar m\xc3\xb3" "dulos"));
    addBtn.onClick = [this]
    {
        PopupMenu menu;
        for (int m = 0; m < mm::NumModules; ++m)
            menu.addItem (m + 1, mm::moduleName (m), true, proc.apvts.getRawParameterValue (mm::moduleOnId (m))->load() > 0.5f);
        menu.showMenuAsync (PopupMenu::Options().withTargetComponent (&addBtn), [this] (int r)
        {
            if (r <= 0) return;
            auto* prm = P (proc, mm::moduleOnId (r - 1));
            prm->beginChangeGesture(); prm->setValueNotifyingHost (prm->getValue() > 0.5f ? 0.0f : 1.0f); prm->endChangeGesture();
        });
    };
    addAndMakeVisible (addBtn);

    addAndMakeVisible (display);
    display.onBandSelected = [this] (int b) { bindEqBand (b); };
    addAndMakeVisible (meters);

    // Perillas por módulo
    auto& s = proc.apvts;
    auto K = [&] (int m, const String& id, const String& lbl, Knob::Formatter f) { addChildComponent (knobs[m].add (new Knob (s, id, lbl, f))); };

    K (mm::EQ, mm::eqId (2, "freq"), "Frecuencia", [] (float v) { return fmtHz (v); });
    K (mm::EQ, mm::eqId (2, "gain"), "Ganancia", fDb);
    K (mm::EQ, mm::eqId (2, "q"), "Q", [] (float v) { return String (v, 2); });
    K (mm::EQ, "eq_lowcut", "Low cut", [] (float v) { return v <= 10.5f ? String ("Off") : fmtHz (v); });

    K (mm::Dyn, "dyn_xlo", "Cruce bajo", [] (float v) { return fmtHz (v); });
    K (mm::Dyn, "dyn_xhi", "Cruce alto", [] (float v) { return fmtHz (v); });
    K (mm::Dyn, "dyn_thr_lo", "Umbral graves", fDbNeg);
    K (mm::Dyn, "dyn_thr_mid", "Umbral medios", fDbNeg);
    K (mm::Dyn, "dyn_thr_hi", "Umbral agudos", fDbNeg);
    K (mm::Dyn, "dyn_ratio", "Ratio", [] (float v) { return String (v, 1) + ":1"; });
    K (mm::Dyn, "dyn_att", "Ataque", fMs);
    K (mm::Dyn, "dyn_rel", "Release", fMs);
    K (mm::Dyn, "dyn_mix", "Mix", fPct);

    K (mm::Exc, "exc_lo", "Graves", fPct);
    K (mm::Exc, "exc_mid", "Medios", fPct);
    K (mm::Exc, "exc_hi", "Agudos", fPct);
    K (mm::Exc, "exc_mix", "Mix", fPct);

    K (mm::Img, "img_lo", "Ancho graves", fPct);
    K (mm::Img, "img_mid", "Ancho medios", fPct);
    K (mm::Img, "img_hi", "Ancho agudos", fPct);
    K (mm::Img, "img_xlo", "Cruce bajo", [] (float v) { return fmtHz (v); });
    K (mm::Img, "img_xhi", "Cruce alto", [] (float v) { return fmtHz (v); });

    K (mm::Low, "low_mono", "Mono bajo", [] (float v) { return v < 20.0f ? String ("Off") : fmtHz (v); });
    K (mm::Low, "low_weight", "Peso del sub", fDb);
    K (mm::Low, "low_wfreq", "Frec. sub", [] (float v) { return fmtHz (v); });
    K (mm::Low, "low_punch", "Punch", fPct);

    K (mm::Clip, "clip_drive", "Drive", fDb);
    K (mm::Clip, "clip_ceil", "Techo", fDbNeg);
    K (mm::Clip, "clip_knee", "Suavidad", fPct);

    K (mm::Max, "max_thr", "Threshold", fDbNeg);
    K (mm::Max, "max_ceil", "Ceiling", fDbNeg);
    K (mm::Max, "max_char", u8 ("Car\xc3\xa1" "cter"), [] (float v) { return String (v, 1); });
    K (mm::Max, "max_trans", "Transientes", fPctPlus);
    K (mm::Max, "max_link", u8 ("Link est\xc3\xa9reo"), fPct);

    headerSeg[mm::EQ] = std::make_unique<Segmented> (s, StringArray { u8 ("Est\xc3\xa9reo"), "Mid", "Side" });
    headerSeg[mm::Exc] = std::make_unique<Segmented> (s, StringArray { "Tape", "Tube", "Warm" });
    headerSeg[mm::Exc]->attach ("exc_mode");
    headerSeg[mm::Max] = std::make_unique<Segmented> (s, StringArray { "Transparente", "Punch", "Club" });
    headerSeg[mm::Max]->attach ("max_mode");
    for (auto& h : headerSeg) if (h) addChildComponent (*h);

    // Pie
    for (auto* sl : { &inSlider, &outSlider })
    {
        sl->setSliderStyle (Slider::LinearBar);
        sl->setTextBoxStyle (Slider::NoTextBox, false, 0, 0);
        sl->setDoubleClickReturnValue (true, 0.0);
        sl->setMouseCursor (MouseCursor::LeftRightResizeCursor);
        addAndMakeVisible (sl);
    }
    inSlider.setName ("Entrada"); outSlider.setName ("Salida");
    inAtt = std::make_unique<AudioProcessorValueTreeState::SliderAttachment> (s, "in_gain", inSlider);
    outAtt = std::make_unique<AudioProcessorValueTreeState::SliderAttachment> (s, "out_gain", outSlider);
    inSlider.onValueChange = [this] { inSlider.repaint(); };
    outSlider.onValueChange = [this] { outSlider.repaint(); };

    matchBtn.setButtonText ("Igualar volumen");
    matchBtn.setTooltip (u8 ("Al activar Bypass, la se\xc3\xb1" "al original suena al mismo loudness que la procesada"));
    deltaBtn.setTooltip (u8 ("Escucha solo la diferencia entre la se\xc3\xb1" "al procesada y la original"));
    bypassAtt = std::make_unique<AudioProcessorValueTreeState::ButtonAttachment> (s, "bypass", bypassBtn);
    matchAtt = std::make_unique<AudioProcessorValueTreeState::ButtonAttachment> (s, "match", matchBtn);
    deltaAtt = std::make_unique<AudioProcessorValueTreeState::ButtonAttachment> (s, "delta", deltaBtn);
    addAndMakeVisible (bypassBtn); addAndMakeVisible (matchBtn); addAndMakeVisible (deltaBtn);
    osSeg.attach ("os");
    osSeg.setTooltip (u8 ("Oversampling de toda la cadena (m\xc3\xa1s calidad, m\xc3\xa1s CPU)"));
    addAndMakeVisible (osSeg);

    setSize (kW, kH);
    layoutChain();
    selectModule (mm::Max);
    bindEqBand (display.selectedBand);
    startTimerHz (25);
}

MainContent::~MainContent()
{
    stopTimer();
    setLookAndFeel (nullptr);
}

void MainContent::setAccent (int idx)
{
    const Colour cols[] = { Colour (0xfff2a541), Colour (0xff4fc3b5), Colour (0xff8fb4ff), Colour (0xffe86a5c) };
    idx = jlimit (0, 3, idx);
    look.accent = cols[idx];
    proc.apvts.state.setProperty ("accent", idx, nullptr);
    repaint();
}

void MainContent::bindEqBand (int b)
{
    display.selectedBand = b;
    knobs[mm::EQ][0]->attach (mm::eqId (b, "freq"));
    knobs[mm::EQ][1]->attach (mm::eqId (b, "gain"));
    knobs[mm::EQ][2]->attach (mm::eqId (b, "q"));
    headerSeg[mm::EQ]->attach (mm::eqId (b, "ms"));
    repaint();
}

String MainContent::moduleSubtitle() const
{
    if (selected == mm::EQ)
    {
        const int b = display.selectedBand;
        const String type = b == 0 ? "Low shelf" : b == mm::kNumEqBands - 1 ? "High shelf" : "Campana";
        return "Banda " + String (b + 1) + u8 (" \xc2\xb7 ") + type;
    }
    return u8 (mm::moduleDescription (selected));
}

void MainContent::selectModule (int m)
{
    selected = m;
    for (auto* t : tiles) { t->selected = t->module == m; t->repaint(); }
    for (int k = 0; k < mm::NumModules; ++k)
    {
        for (auto* kn : knobs[k]) kn->setVisible (k == m);
        if (headerSeg[k]) headerSeg[k]->setVisible (k == m);
    }
    display.setModule (m);
    layoutKnobs();
    repaint();
}

void MainContent::layoutChain()
{
    const auto o = proc.getOrder();
    const int x0 = 20 + 64 + 10, y = kHeaderH + 14, h = 52, gap = 10, addW = 44;
    const int tileW = (kW - 20 - x0 - addW - gap * mm::NumModules) / mm::NumModules;
    for (int pos = 0; pos < mm::NumModules; ++pos)
    {
        auto* t = tiles[o[(size_t) pos]];
        t->setPosition (pos, o[(size_t) pos]);
        t->setBounds (x0 + pos * (tileW + gap), y, tileW, h);
    }
    addBtn.setBounds (x0 + mm::NumModules * (tileW + gap), y, addW, h);
}

void MainContent::layoutKnobs()
{
    const int panelW = kW - kMeterW;
    const int x0 = 20, y = kHeaderH + kChainH + 18 + 32 + 16 + 312 + 16;
    const int n = knobs[selected].size();
    if (n == 0) return;
    const int gap = 12, avail = panelW - 40;
    const int w = std::min (170, (avail - gap * (n - 1)) / n);
    for (int i = 0; i < n; ++i) knobs[selected][i]->setBounds (x0 + i * (w + gap), y, w, 156);

    if (auto& h = headerSeg[selected])
    {
        const int segW = selected == mm::Max ? 300 : 220;
        h->setBounds (panelW - 20 - segW, kHeaderH + kChainH + 18, segW, 32);
    }
}

void MainContent::resized()
{
    const int right = kW - 20;
    settingsBtn.setBounds (right - 34, 11, 34, 34);
    undoBtn.setBounds (right - 34 - 8 - 34, 11, 34, 34);
    slotB.setBounds (undoBtn.getX() - 8 - 40, 11, 40, 34);
    slotA.setBounds (slotB.getX() - 40, 11, 40, 34);
    assistant.setBounds (slotA.getX() - 12 - 150, 11, 150, 34);
    presetBox.setBounds (assistant.getX() - 12 - 230, 11, 230, 34);

    const int bodyY = kHeaderH + kChainH;
    display.setBounds (20, bodyY + 18 + 32 + 16, kW - kMeterW - 40, 312);
    meters.setBounds (kW - kMeterW, bodyY, kMeterW, kH - bodyY - kFooterH);

    const int fy = kH - kFooterH + 10;
    inSlider.setBounds (20, fy, 160, 32);
    outSlider.setBounds (190, fy, 160, 32);
    osSeg.setBounds (right - 120, fy + 2, 120, 28);
    deltaBtn.setBounds (osSeg.getX() - 110 - 74, fy, 74, 32);
    matchBtn.setBounds (deltaBtn.getX() - 12 - 140, fy, 140, 32);
    bypassBtn.setBounds (matchBtn.getX() - 12 - 84, fy, 84, 32);

    layoutChain();
    layoutKnobs();
}

void MainContent::paint (Graphics& g)
{
    const auto acc = look.accent;
    g.fillAll (col::bg);

    // Cabecera
    g.setColour (col::panel); g.fillRect (0, 0, kW, kHeaderH);
    g.setColour (col::outline); g.drawHorizontalLine (kHeaderH - 1, 0.0f, (float) kW);
    const float th = 22.0f, tw = th * title.getWidth() / std::max (1, title.getHeight());
    g.drawImage (title, Rectangle<float> (20.0f, (kHeaderH - th) * 0.5f, tw, th), RectanglePlacement::stretchToFit);
    if (two.isValid())
    {
        // el "2" con la misma fuente, en el color de acento
        const float h2 = 17.0f, w2 = h2 * two.getWidth() / two.getHeight();
        g.setColour (acc);
        g.drawImage (two, Rectangle<float> (20.0f + tw + 8.0f, (kHeaderH - th) * 0.5f + th - h2, w2, h2), RectanglePlacement::stretchToFit, true);
    }
    if (company.isValid())
    {
        const float ch = 13.0f, cw = ch * company.getWidth() / company.getHeight();
        g.setOpacity (0.62f);
        g.drawImage (company, Rectangle<float> (20.0f + tw + 34.0f, (kHeaderH - th) * 0.5f + th - ch, cw, ch), RectanglePlacement::stretchToFit);
    }

    // Cadena
    g.setColour (col::outline); g.drawHorizontalLine (kHeaderH + kChainH - 1, 0.0f, (float) kW);
    g.setColour (col::dim); g.setFont (uiFont (11.0f));
    g.drawText ("CADENA", 20, kHeaderH, 64, kChainH, Justification::centredLeft);

    // Encabezado del módulo
    const int hy = kHeaderH + kChainH + 18;
    g.setColour (col::text); g.setFont (uiFont (18.0f, true));
    const String name = mm::moduleName (selected);
    g.drawText (name, 20, hy, 200, 32, Justification::centredLeft);
    const int nw = uiFont (18.0f, true).getStringWidth (name);
    g.setColour (col::dim); g.setFont (uiFont (12.0f));
    g.drawText (moduleSubtitle(), 20 + nw + 12, hy, 420, 32, Justification::centredLeft);
    if (proc.apvts.getRawParameterValue (mm::moduleOnId (selected))->load() < 0.5f)
    {
        g.setColour (Colour (0xffe86a5c)); g.setFont (uiFont (11.0f, true));
        g.drawText (u8 ("EN BYPASS"), 20 + nw + 12 + uiFont (12.0f).getStringWidth (moduleSubtitle()) + 12, hy, 100, 32, Justification::centredLeft);
    }

    // Pie
    g.setColour (col::panel); g.fillRect (0, kH - kFooterH, kW, kFooterH);
    g.setColour (col::outline); g.drawHorizontalLine (kH - kFooterH, 0.0f, (float) kW);
    g.setColour (col::dim); g.setFont (uiFont (12.0f));
    g.drawText ("Oversampling", osSeg.getX() - 100, kH - kFooterH, 92, kFooterH, Justification::centredRight);
    if (status.isNotEmpty())
    {
        g.setColour (acc); g.setFont (uiFont (12.0f));
        g.drawText (status, 370, kH - kFooterH, bypassBtn.getX() - 380, kFooterH, Justification::centredLeft);
    }
    g.setColour (col::outline); g.drawRect (getLocalBounds());
}

void MainContent::updateTileInfo()
{
    auto prm = [this] (const char* id) { return proc.apvts.getRawParameterValue (id)->load(); };
    for (auto* t : tiles)
    {
        String s;
        switch (t->module)
        {
            case mm::EQ:
            {
                int n = 0;
                for (int b = 0; b < mm::kNumEqBands; ++b) if (std::abs (prm (mm::eqId (b, "gain").toRawUTF8())) > 0.01f) ++n;
                s = n == 0 ? String ("Plano") : String (n) + (n == 1 ? " banda" : " bandas");
                break;
            }
            case mm::Dyn:
            {
                const float gr = std::max ({ proc.dyn->grDb[0].load(), proc.dyn->grDb[1].load(), proc.dyn->grDb[2].load() });
                s = "GR " + fmtNum (-gr, 1) + " dB"; break;
            }
            case mm::Exc:  { const char* m[] = { "Tape", "Tube", "Warm" }; s = m[(int) prm ("exc_mode")]; break; }
            case mm::Img:  s = "Agudos " + fPct (prm ("img_hi")); break;
            case mm::Low:  s = prm ("low_mono") < 20.0f ? String ("Mono off") : "Mono <" + fmtHz (prm ("low_mono")); break;
            case mm::Clip: s = fmtNum (-proc.clip->clipDb.load(), 1) + " dB"; break;
            default:       s = "GR " + fmtNum (-proc.maxi->grDb.load(), 1) + " dB"; break;
        }
        if (s != t->info) { t->info = s; t->repaint(); }
    }
}

void MainContent::timerCallback()
{
    if (display.pullData() || ++idleTicks >= 6) { idleTicks = 0; display.repaint(); }
    meters.update();
    updateTileInfo();

    // Asistente
    const int st = proc.getAssistantState();
    if (st == 1) assistant.setButtonText ("Escuchando " + String (roundToInt (proc.getAssistantProgress() * 100.0f)) + "%");
    else if (assistant.getButtonText() != "Asistente") assistant.setButtonText ("Asistente");
    if (proc.assistantMessageSerial.load() != lastAssistSerial)
    {
        lastAssistSerial = proc.assistantMessageSerial.load();
        status = proc.lastAssistantMessage; statusTicks = 240;
        selectModule (mm::Max);
    }
    if (statusTicks > 0 && --statusTicks == 0) { status.clear(); repaint(); }

    slotA.active = proc.getSlot() == 0; slotB.active = proc.getSlot() == 1;
    slotA.repaint(); slotB.repaint();

    // si el orden cambió desde fuera (estado restaurado por el host, deshacer, A/B)
    const auto o = proc.getOrder();
    for (int pos = 0; pos < mm::NumModules; ++pos)
        if (tiles[o[(size_t) pos]]->position != pos) { layoutChain(); break; }

    // agrupa los cambios para deshacer
    if (! ModifierKeys::currentModifiers.isAnyMouseButtonDown() && ++transactionTicks >= 15)
    {
        proc.undo.beginNewTransaction();
        transactionTicks = 0;
    }
    // cabecera del módulo y pie: solo cuando cambia lo que muestran
    const String headKey = String (selected) + "|" + String (display.selectedBand) + "|"
                         + String (proc.apvts.getRawParameterValue (mm::moduleOnId (selected))->load());
    if (headKey != lastHeadKey) { lastHeadKey = headKey; repaint (0, kHeaderH + kChainH, kW - kMeterW - 340, 66); }
    if (status != lastStatus) { lastStatus = status; repaint (360, kH - kFooterH, bypassBtn.getX() - 360, kFooterH); }
}

void MainContent::showSettings()
{
    PopupMenu size, accentMenu, menu;
    const float scales[] = { 0.8f, 1.0f, 1.25f, 1.5f };
    const float cur = (float) proc.apvts.state.getProperty ("uiScale", 1.0f);
    for (int i = 0; i < 4; ++i) size.addItem (10 + i, String (roundToInt (scales[i] * 100)) + "%", true, std::abs (cur - scales[i]) < 0.01f);
    const char* accents[] = { "\xc3\x81mbar", "Turquesa", "Azul", "Coral" };
    const int curAcc = (int) proc.apvts.state.getProperty ("accent", 0);
    for (int i = 0; i < 4; ++i) accentMenu.addItem (20 + i, u8 (accents[i]), true, curAcc == i);
    menu.addSubMenu (u8 ("Tama\xc3\xb1o de la interfaz"), size);
    menu.addSubMenu ("Color de acento", accentMenu);
    menu.addItem (30, "Restablecer el orden de la cadena");
    menu.addSeparator();
    menu.addItem (99, "Mastermind 2 v" + String (mm::kVersion) + u8 (" \xc2\xb7 Nazari Software"), false);
    menu.showMenuAsync (PopupMenu::Options().withTargetComponent (&settingsBtn), [this, scales] (int r)
    {
        if (r >= 10 && r < 14) { proc.apvts.state.setProperty ("uiScale", scales[r - 10], nullptr); if (onScale) onScale (scales[r - 10]); }
        else if (r >= 20 && r < 24) setAccent (r - 20);
        else if (r == 30) { proc.setOrder (MastermindAudioProcessor::defaultOrder()); layoutChain(); }
    });
}

//==============================================================================
MastermindAudioProcessorEditor::MastermindAudioProcessorEditor (MastermindAudioProcessor& p)
    : AudioProcessorEditor (&p), proc (p), content (p)
{
    addAndMakeVisible (content);
    content.onScale = [this] (float s) { setUiScale (s); };
    setUiScale ((float) proc.apvts.state.getProperty ("uiScale", 1.0f));
}

void MastermindAudioProcessorEditor::setUiScale (float s)
{
    scale = jlimit (0.5f, 2.0f, s);
    content.setTransform (AffineTransform::scale (scale));
    setSize (roundToInt (kW * scale), roundToInt (kH * scale));
}

void MastermindAudioProcessorEditor::resized() { content.setBounds (0, 0, kW, kH); }

AudioProcessorEditor* MastermindAudioProcessor::createEditor() { return new MastermindAudioProcessorEditor (*this); }
