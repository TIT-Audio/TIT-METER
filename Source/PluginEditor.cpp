#include "PluginEditor.h"
#include "BinaryData.h"

static bool isEn() { return TitMeterProcessor::settingInt ("lang", 1) == 1; }   // idioma: 0 español, 1 English (por defecto)
static juce::String tr (const char* es, const char* en) { return juce::String::fromUTF8 (isEn() ? en : es); }
static const juce::Colour kPink (0xffff2fb0), kBlue (0xff3aa0ff);

// Deslizador de opacidad (se abre desde el menu de ajustes)
struct TitAlphaBox : public juce::Component
{
    TitAlphaBox (int pct, std::function<void (int)> cb, juce::String title = tr ("Opacidad de las barritas (%)", "Bar opacity (%)"), double minV = 5.0) : onChange (std::move (cb))
    {
        lab.setText (title, juce::dontSendNotification); lab.setJustificationType (juce::Justification::centred); addAndMakeVisible (lab);
        sl.setSliderStyle (juce::Slider::LinearHorizontal); sl.setTextBoxStyle (juce::Slider::TextBoxRight, false, 48, 22); sl.setRange (minV, 100.0, 1.0); sl.setValue (pct, juce::dontSendNotification);
        sl.onValueChange = [this] { onChange ((int) sl.getValue()); }; addAndMakeVisible (sl); setSize (280, 70);
    }
    void resized() override { auto r = getLocalBounds().reduced (10, 8); lab.setBounds (r.removeFromTop (20)); sl.setBounds (r.removeFromTop (30)); }
    juce::Label lab; juce::Slider sl; std::function<void (int)> onChange;
};

// Selector de color (se abre desde el menu de ajustes)
struct TitColourBox : public juce::Component, private juce::ChangeListener
{
    TitColourBox (juce::Colour c, std::function<void (juce::Colour)> cb) : sel (juce::ColourSelector::showColourspace | juce::ColourSelector::showSliders, 4, 4), onPick (std::move (cb))
    { sel.setCurrentColour (c, juce::dontSendNotification); sel.addChangeListener (this); addAndMakeVisible (sel); setSize (260, 280); }
    ~TitColourBox() override { sel.removeChangeListener (this); }
    void resized() override { sel.setBounds (getLocalBounds()); }
    void changeListenerCallback (juce::ChangeBroadcaster*) override { onPick (sel.getCurrentColour().withAlpha ((juce::uint8) 255)); }
    juce::ColourSelector sel; std::function<void (juce::Colour)> onPick;
};

TitMeterEditor::TitMeterEditor (TitMeterProcessor& p) : AudioProcessorEditor (p), proc (p), goL (256, 0.f), goR (256, 0.f)
{
    setResizable (true, true);
    fftMode = (proc.analyzerMode.isNotEmpty() ? proc.analyzerMode == "fft" : TitMeterProcessor::settingInt ("analyzer", 0) == 1);
    drawerOn = proc.drawerState >= 0 ? proc.drawerState != 0 : TitMeterProcessor::settingInt ("drawer", 0) != 0;
    gonioOn = TitMeterProcessor::settingInt ("gonio", 1) != 0;
    barCol = juce::Colour ((juce::uint32) TitMeterProcessor::settingInt ("barColour", (int) 0xff3aa0ff)).withAlpha ((juce::uint8) 255);
    specSolid = TitMeterProcessor::settingInt ("specSolid", 1) != 0;
    barAlphaPct = juce::jlimit (5, 100, TitMeterProcessor::settingInt ("barAlpha", 73));
    gonioBgPct = juce::jlimit (0, 100, TitMeterProcessor::settingInt ("gonioBg", 30));
    specCol = juce::Colour ((juce::uint32) TitMeterProcessor::settingInt ("specColour", (int) 0xffff2fb0)).withAlpha ((juce::uint8) 255);
    gonioCol = juce::Colour ((juce::uint32) TitMeterProcessor::settingInt ("gonioColour", (int) 0xffff2fb0)).withAlpha ((juce::uint8) 255);
    applyLimits();
    setSize (juce::jlimit (minWidth(), 2400, proc.editorWidth), juce::jlimit (320, 1400, proc.editorHeight));
    fallDbPerSec = juce::jlimit (1, 600, TitMeterProcessor::settingInt ("fall", 17)); if (fallDbPerSec != 68 && fallDbPerSec != 34) fallDbPerSec = 17;
    addAndMakeVisible (settings); settings.onClick = [this] { showSettings(); };
    addAndMakeVisible (drawerBtn); drawerBtn.onClick = [this] { drawerOn = ! drawerOn; proc.drawerState = drawerOn ? 1 : 0; drawerBtn.setButtonText (drawerOn ? ">>" : "<<"); applyLimits(); if (getWidth() < minWidth()) setSize (minWidth(), getHeight()); resized(); repaint(); };
    drawerBtn.setButtonText (drawerOn ? ">>" : "<<");
    addAndMakeVisible (gonioBtn); gonioBtn.setClickingTogglesState (true); gonioBtn.setToggleState (gonioOn, juce::dontSendNotification);
    gonioBtn.onClick = [this] { gonioOn = gonioBtn.getToggleState(); TitMeterProcessor::setSettingInt ("gonio", gonioOn ? 1 : 0); resized(); repaint(); };
    addAndMakeVisible (resetBtn); resetBtn.onClick = [this] { proc.resetLoudness(); };
    addAndMakeVisible (lufsBox); fillLufsBox();
    lufsView = juce::jlimit (0, 4, proc.lufsState); lufsBox.setSelectedId (lufsView + 1, juce::dontSendNotification);
    lufsBox.onChange = [this] { lufsView = juce::jmax (0, lufsBox.getSelectedId() - 1); proc.lufsState = lufsView; repaint(); };
    loadBackground(); startTimerHz (30);
}

void TitMeterEditor::loadBackground()
{
    const int v = TitMeterProcessor::settingInt ("background", 1);
    bg = v == 1 ? juce::ImageCache::getFromMemory (BinaryData::bg_v1_jpg, BinaryData::bg_v1_jpgSize)
                : juce::ImageCache::getFromMemory (BinaryData::bg_v2_jpg, BinaryData::bg_v2_jpgSize);
    repaint();
}

void TitMeterEditor::fillLufsBox()
{
    const int sel = lufsBox.getSelectedId(); lufsBox.clear (juce::dontSendNotification);
    lufsBox.addItemList ({ "Momentary (400 ms)", tr ("Momentary maximo", "Momentary max"), "Short-term (3 s)", tr ("Short-term maximo", "Short-term max"), tr ("Integrated (promedio total)", "Integrated (overall average)") }, 1);
    if (sel > 0) lufsBox.setSelectedId (sel, juce::dontSendNotification);
}

void TitMeterEditor::showSettings()
{
    juce::PopupMenu m;
    const int v = TitMeterProcessor::settingInt ("background", 1);
    static const struct { const char* n; const char* en; juce::uint32 c; } cols[] = { { "Azul", "Blue", 0xff3aa0ff }, { "Cian", "Cyan", 0xff22d3ee }, { "Verde", "Green", 0xff3ddc84 }, { "Amarillo", "Yellow", 0xffffd23f }, { "Naranja", "Orange", 0xffff8c2a }, { "Rojo", "Red", 0xffff4d4d }, { "Rosa", "Pink", 0xffff2fb0 }, { "Blanco", "White", 0xffe8e8e8 } };
    { juce::PopupMenu s; s.addItem (1, tr ("v1 (clasico)", "v1 (classic)"), true, v == 1); s.addItem (2, "v2 (neon)", true, v == 2); m.addSubMenu (tr ("Fondo", "Background"), s); }
    {   juce::PopupMenu s; s.addItem (3, tr ("Barritas", "Bars"), true, ! fftMode); s.addItem (4, tr ("FFT (curva)", "FFT (curve)"), true, fftMode);
        juce::PopupMenu r; r.addItem (9, "Release 250 ms", true, fallDbPerSec == 68); r.addItem (10, "Release 500 ms", true, fallDbPerSec == 34); r.addItem (11, "Release 1000 ms", true, fallDbPerSec == 17);
        s.addSubMenu (tr ("Release (caida de las barras)", "Release (bar fall)"), r); m.addSubMenu (tr ("Analizador", "Analyzer"), s); }
    {   juce::PopupMenu col;   // colores y opacidad
        {   juce::PopupMenu s; s.addItem (49, tr ("Degradado azul-rosa", "Blue-pink gradient"), true, ! specSolid);
            for (int i = 0; i < 8; ++i) s.addColouredItem (40 + i, tr (cols[i].n, cols[i].en), juce::Colour (cols[i].c), true, specSolid && specCol.getARGB() == juce::Colour (cols[i].c).getARGB());
            s.addItem (48, tr ("Otro color...", "Other colour...")); col.addSubMenu (tr ("Barras del analizador (izquierda)", "Analyzer bars (left)"), s); }
        {   juce::PopupMenu s; for (int i = 0; i < 6; ++i) { static const int pc[6] = { 15, 25, 40, 65, 73, 100 }; s.addItem (60 + i, juce::String (pc[i]) + " %" + (pc[i] == 73 ? tr ("  (por defecto)", "  (default)") : ""), true, barAlphaPct == pc[i]); }
            s.addItem (66, tr ("Ajustar con deslizador...", "Adjust with slider...")); col.addSubMenu (tr ("Opacidad de las barritas RTA", "RTA bar opacity"), s); }
        {   juce::PopupMenu s; for (int i = 0; i < 8; ++i) s.addColouredItem (20 + i, tr (cols[i].n, cols[i].en), juce::Colour (cols[i].c), true, barCol.getARGB() == juce::Colour (cols[i].c).getARGB());
            s.addItem (30, tr ("Otro color...", "Other colour...")); col.addSubMenu (tr ("Barras del panel (derecha)", "Panel bars (right)"), s); }
        {   juce::PopupMenu s; for (int i = 0; i < 8; ++i) s.addColouredItem (70 + i, tr (cols[i].n, cols[i].en), juce::Colour (cols[i].c), true, gonioCol.getARGB() == juce::Colour (cols[i].c).getARGB());
            s.addItem (78, tr ("Otro color...", "Other colour...")); col.addSubMenu (tr ("Color del goniometro (XY)", "Goniometer colour (XY)"), s); }
        {   juce::PopupMenu s; for (int i = 0; i < 6; ++i) { static const int pc[6] = { 0, 15, 30, 50, 75, 100 }; s.addItem (80 + i, juce::String (pc[i]) + " %" + (pc[i] == 30 ? tr ("  (por defecto)", "  (default)") : ""), true, gonioBgPct == pc[i]); }
            s.addItem (86, tr ("Ajustar con deslizador...", "Adjust with slider...")); col.addSubMenu (tr ("Opacidad del fondo del goniometro", "Goniometer background opacity"), s); }
        m.addSubMenu (tr ("Colores y opacidad", "Colours and opacity"), col); }
    {   juce::PopupMenu s; s.addItem (5, tr ("Analizador: barritas", "Analyzer: bars"), true, TitMeterProcessor::settingInt ("analyzer", 0) == 0); s.addItem (6, tr ("Analizador: FFT", "Analyzer: FFT"), true, TitMeterProcessor::settingInt ("analyzer", 0) == 1);
        s.addItem (7, tr ("Panel derecho: desplegado", "Right panel: open"), true, TitMeterProcessor::settingInt ("drawer", 0) != 0); s.addItem (8, tr ("Panel derecho: oculto", "Right panel: hidden"), true, TitMeterProcessor::settingInt ("drawer", 0) == 0);
        m.addSubMenu (tr ("Arranque de instancias nuevas", "New instance startup"), s); }
    { juce::PopupMenu s; s.addItem (90, juce::String::fromUTF8 ("Espa\xC3\xB1ol"), true, ! isEn()); s.addItem (91, "English", true, isEn()); m.addSubMenu (tr ("Idioma", "Language"), s); }
    m.showMenuAsync ({}, [this] (int r)
    {
        if (r == 90 || r == 91) { TitMeterProcessor::setSettingInt ("lang", r - 90); fillLufsBox(); repaint(); }
        if (r == 1 || r == 2) { TitMeterProcessor::setSettingInt ("background", r); loadBackground(); }
        if (r == 3 || r == 4) { fftMode = (r == 4); proc.analyzerMode = fftMode ? "fft" : "bars"; repaint(); }
        if (r == 5 || r == 6) TitMeterProcessor::setSettingInt ("analyzer", r - 5);
        if (r >= 9 && r <= 11) { static const int v[3] = { 68, 34, 17 }; fallDbPerSec = v[r - 9]; TitMeterProcessor::setSettingInt ("fall", fallDbPerSec); }
        if (r == 7 || r == 8) TitMeterProcessor::setSettingInt ("drawer", r == 7 ? 1 : 0);
        if (r >= 20 && r < 28) { barCol = juce::Colour (cols[r - 20].c); TitMeterProcessor::setSettingInt ("barColour", (int) barCol.getARGB()); repaint(); }
        if (r >= 40 && r < 48) { specCol = juce::Colour (cols[r - 40].c); specSolid = true; TitMeterProcessor::setSettingInt ("specColour", (int) specCol.getARGB()); TitMeterProcessor::setSettingInt ("specSolid", 1); repaint(); }
        if (r >= 60 && r < 66) { static const int pc[6] = { 15, 25, 40, 65, 73, 100 }; barAlphaPct = pc[r - 60]; TitMeterProcessor::setSettingInt ("barAlpha", barAlphaPct); repaint(); }
        if (r == 66)
        {
            juce::Component::SafePointer<TitMeterEditor> sp (this);
            auto box = std::make_unique<TitAlphaBox> (barAlphaPct, [sp] (int v) { if (sp != nullptr) { sp->barAlphaPct = v; TitMeterProcessor::setSettingInt ("barAlpha", v); sp->repaint(); } });
            juce::CallOutBox::launchAsynchronously (std::move (box), settings.getScreenBounds(), nullptr);
        }
        if (r >= 70 && r < 78) { gonioCol = juce::Colour (cols[r - 70].c); TitMeterProcessor::setSettingInt ("gonioColour", (int) gonioCol.getARGB()); repaint(); }
        if (r >= 80 && r < 86) { static const int pc[6] = { 0, 15, 30, 50, 75, 100 }; gonioBgPct = pc[r - 80]; TitMeterProcessor::setSettingInt ("gonioBg", gonioBgPct); repaint(); }
        if (r == 86)
        {
            juce::Component::SafePointer<TitMeterEditor> sp (this);
            auto box = std::make_unique<TitAlphaBox> (gonioBgPct, [sp] (int v) { if (sp != nullptr) { sp->gonioBgPct = v; TitMeterProcessor::setSettingInt ("gonioBg", v); sp->repaint(); } }, tr ("Opacidad del fondo del goniometro (%)", "Goniometer background opacity (%)"), 0.0);
            juce::CallOutBox::launchAsynchronously (std::move (box), settings.getScreenBounds(), nullptr);
        }
        if (r == 78)
        {
            juce::Component::SafePointer<TitMeterEditor> sp (this);
            auto box = std::make_unique<TitColourBox> (gonioCol, [sp] (juce::Colour c) { if (sp != nullptr) { sp->gonioCol = c; TitMeterProcessor::setSettingInt ("gonioColour", (int) c.getARGB()); sp->repaint(); } });
            juce::CallOutBox::launchAsynchronously (std::move (box), settings.getScreenBounds(), nullptr);
        }
        if (r == 49) { specSolid = false; TitMeterProcessor::setSettingInt ("specSolid", 0); repaint(); }
        if (r == 48)
        {
            juce::Component::SafePointer<TitMeterEditor> sp (this);
            auto box = std::make_unique<TitColourBox> (specCol, [sp] (juce::Colour c) { if (sp != nullptr) { sp->specCol = c; sp->specSolid = true; TitMeterProcessor::setSettingInt ("specColour", (int) c.getARGB()); TitMeterProcessor::setSettingInt ("specSolid", 1); sp->repaint(); } });
            juce::CallOutBox::launchAsynchronously (std::move (box), settings.getScreenBounds(), nullptr);
        }
        if (r == 30)
        {
            juce::Component::SafePointer<TitMeterEditor> sp (this);
            auto box = std::make_unique<TitColourBox> (barCol, [sp] (juce::Colour c) { if (sp != nullptr) { sp->barCol = c; TitMeterProcessor::setSettingInt ("barColour", (int) c.getARGB()); sp->repaint(); } });
            juce::CallOutBox::launchAsynchronously (std::move (box), settings.getScreenBounds(), nullptr);
        }
    });
}

void TitMeterEditor::mouseDown (const juce::MouseEvent& e) { if (outArea.contains (e.getPosition()) && ! e.mods.isRightButtonDown()) { proc.holdL = proc.holdR = -120.f; uiHoldL = uiHoldR = -120.f; numL = numR = -120.f; return; } if (barsArea.contains (e.getPosition()) && e.mods.isRightButtonDown()) showSettings(); }

void TitMeterEditor::timerCallback()
{
    const double fs = proc.sampleRate.load();
    if (fs != specFs) { specFs = fs; spec.prepare (fs); specR.prepare (fs); }
    int s1, z1, s2, z2; const int avail = proc.fifo.getNumReady(); proc.fifo.prepareToRead (avail, s1, z1, s2, z2);
    for (int i = 0; i < z1; ++i) { spec.push (proc.fifoBuf[(size_t) (s1 + i)]); specR.push (proc.fifoBufR[(size_t) (s1 + i)]); }
    for (int i = 0; i < z2; ++i) { spec.push (proc.fifoBuf[(size_t) (s2 + i)]); specR.push (proc.fifoBufR[(size_t) (s2 + i)]); }
    proc.fifo.finishedRead (z1 + z2);
    spec.computeAmp(); specR.computeAmp(); { std::vector<double> m (spec.amp.size()); for (size_t i = 0; i < m.size(); ++i) m[i] = 0.5 * (spec.amp[i] + specR.amp[i]); spec.setFromAmps (m, (float) fallDbPerSec / 30.0f); }
    int a, za, b, zb; const int gn = proc.gfifo.getNumReady(); proc.gfifo.prepareToRead (gn, a, za, b, zb);
    for (int i = 0; i < za; ++i) { goL[(size_t) goPos] = proc.gL[(size_t) (a + i)]; goR[(size_t) goPos] = proc.gR[(size_t) (a + i)]; goPos = (goPos + 1) % (int) goL.size(); }
    for (int i = 0; i < zb; ++i) { goL[(size_t) goPos] = proc.gL[(size_t) (b + i)]; goR[(size_t) goPos] = proc.gR[(size_t) (b + i)]; goPos = (goPos + 1) % (int) goL.size(); }
    proc.gfifo.finishedRead (za + zb);
    {   // OUT en vivo: pico de todos los bloques desde el ultimo refresco; sube al instante y baja a 20 dB/s. Sin clics ni retencion permanente.
        const float fall = 20.0f / 30.0f; const float oL = proc.outL.exchange (-120.f), oR = proc.outR.exchange (-120.f);
        dispL = juce::jmax (oL, dispL - fall); dispR = juce::jmax (oR, dispR - fall);
        auto upd = [] (float cur, float& hold, int& age) { if (cur >= hold) { hold = cur; age = 0; } else if (++age > 60) hold = juce::jmax (cur, hold - 20.0f / 30.0f); };
        upd (dispL, uiHoldL, uiAgeL); upd (dispR, uiHoldR, uiAgeR);
        // numeros del OUT: se actualizan unas 3 veces por segundo con el maximo de ese intervalo (kNumFrames = fotogramas por actualizacion): no bailan
        numAccL = juce::jmax (numAccL, dispL); numAccR = juce::jmax (numAccR, dispR);
        if (++numCnt >= kNumFrames) { numL = numAccL; numR = numAccR; numAccL = numAccR = -120.f; numCnt = 0; }
    }
    repaint();
}

// Tope de redimensionado: con el panel desplegado es el tamano minimo en el que todo se ve completo
void TitMeterEditor::applyLimits() { setResizeLimits (minWidth(), 320, 2400, 1400); }

void TitMeterEditor::resized()
{
    auto r = getLocalBounds().reduced (10);
    auto top = r.removeFromTop (24);
    settings.setBounds (top.removeFromRight (34)); top.removeFromRight (6); drawerBtn.setBounds (top.removeFromRight (34));
    drawerArea = outArea = statsArea = gonioArea = {}; gonioShown = false;
    if (drawerOn)
    {
        drawerArea = r.removeFromRight (juce::jlimit (300, 360, r.getWidth() / 3));
        auto body = drawerArea.withTrimmedTop (30);
        outArea = body.removeFromRight (78); statsArea = body.reduced (8, 0);
        // cuadro del estereo debajo de PAN L-R: solo si queda hueco
        auto rest = statsArea.withTrimmedTop (7 * 30);
        const int side = juce::jmin (rest.getHeight() - 6, rest.getWidth());
        if (gonioOn && side >= 70) { gonioShown = true; gonioArea = rest.withSizeKeepingCentre (side, side).withY (rest.getY() + 4); }
    }
    barsArea = r.reduced (4, 0);
    resetBtn.setVisible (drawerOn); lufsBox.setVisible (drawerOn); gonioBtn.setVisible (drawerOn);
    if (drawerOn)
    {
        resetBtn.setBounds (drawerArea.getX() + 6, drawerArea.getY() + 4, 56, 22);
        gonioBtn.setBounds (drawerArea.getRight() - 6 - 34, drawerArea.getY() + 4, 34, 22);
        lufsBox.setBounds (drawerArea.getX() + 68, drawerArea.getY() + 4, drawerArea.getWidth() - 68 - 6 - 34 - 6, 22);
    }
}

void TitMeterEditor::paint (juce::Graphics& g)
{
    g.fillAll (juce::Colours::black);
    if (bg.isValid()) g.drawImage (bg, getLocalBounds().toFloat(), juce::RectanglePlacement::fillDestination);
    drawBars (g, barsArea);
    if (drawerOn) { g.setColour (juce::Colour (0x59000000)); g.fillRect (drawerArea); drawDrawer (g, drawerArea); drawOut (g, outArea); if (gonioShown) drawGonio (g, gonioArea); }
}

void TitMeterEditor::drawBars (juce::Graphics& g, juce::Rectangle<int> a)
{
    auto plot = a.reduced (34, 18); plot.removeFromBottom (6);
    g.setColour (juce::Colour (0x4d000000)); g.fillRect (plot);   // velo suave: se ve el fondo y las barras siguen destacando
    g.setFont (11.f);
    for (int db = -50; db <= 0; db += 5)
    {
        const float y = plot.getY() + plot.getHeight() * (float) (-db) / 50.f;
        g.setColour (juce::Colour (0x33ffffff)); g.drawHorizontalLine ((int) y, (float) plot.getX(), (float) plot.getRight());
        g.setColour (juce::Colours::white.withAlpha (0.8f)); g.drawText (juce::String (db), a.getX() + 2, (int) y - 7, 30, 14, juce::Justification::right);
    }
    const int nb = spec.numBars(); if (nb < 2) return;
    const double fmin = 20.0, fmaxv = 20000.0;   // mismo rango que el medidor profesional
    auto xOf = [&] (double f) { return plot.getX() + plot.getWidth() * juce::jlimit (0.f, 1.f, (float) (std::log (f / fmin) / std::log (fmaxv / fmin))); };
    for (double f : { 20., 30., 40., 50., 60., 70., 80., 90., 100., 200., 300., 400., 500., 600., 700., 800., 900., 1000., 2000., 3000., 4000., 5000., 6000., 7000., 8000., 9000., 10000., 20000. })
    {
        g.setColour (juce::Colour (0x22ffffff)); g.drawVerticalLine ((int) xOf (f), (float) plot.getY(), (float) plot.getBottom());
        if (f == 20. || f == 30. || f == 50. || f == 70. || f == 100. || f == 200. || f == 300. || f == 500. || f == 700. || f == 1000. || f == 2000. || f == 3000. || f == 5000. || f == 7000. || f == 10000. || f == 20000.)
        { g.setColour (juce::Colours::white.withAlpha (0.8f)); g.drawText (f >= 1000 ? juce::String ((int) (f / 1000)) + "k" : juce::String ((int) f), (int) xOf (f) - 20, plot.getBottom() + 1, 40, 14, juce::Justification::centred); }
    }
    auto yOf = [&] (float db) { return plot.getY() + plot.getHeight() * (1.f - juce::jlimit (0.f, 1.f, (db + 50.f) / 50.f)); };
    if (fftMode)
    {
        juce::Path p; bool first = true;
        for (int i = 0; i < nb; ++i) { const double fc = std::sqrt (spec.edges[(size_t) i] * spec.edges[(size_t) i + 1]); const float x = xOf (fc), y = yOf (spec.smooth[(size_t) i]); if (first) { p.startNewSubPath (x, y); first = false; } else p.lineTo (x, y); }
        juce::Path fill (p); fill.lineTo (xOf (std::sqrt (spec.edges[(size_t) nb - 1] * spec.edges[(size_t) nb])), (float) plot.getBottom()); fill.lineTo (xOf (std::sqrt (spec.edges[0] * spec.edges[1])), (float) plot.getBottom()); fill.closeSubPath ();
        const auto lc = specSolid ? specCol : kPink; g.setColour (lc.withAlpha (0.25f)); g.fillPath (fill); g.setColour (lc); g.strokePath (p, juce::PathStrokeType (1.6f));
    }
    else
    {
        // solo dibujo: ante un tono puro aislado, las barras vecinas se muestran con la caida de la referencia
        // (+1: -13 dB, -1: -18, +2: -31, -2: -36, +-3: -41). La medicion (spec.smooth) no se toca; la musica no cambia.
        std::vector<float> dv ((size_t) nb); for (int i = 0; i < nb; ++i) dv[(size_t) i] = spec.smooth[(size_t) i];
        {   int bi = 0; for (int i = 1; i < nb; ++i) if (spec.smooth[(size_t) i] > spec.smooth[(size_t) bi]) bi = i;
            const float P = spec.smooth[(size_t) bi]; bool iso = P > -45.f;
            for (int i = 0; i < nb && iso; ++i) if (std::abs (i - bi) > 3 && spec.smooth[(size_t) i] > P - 25.f) iso = false;
            if (iso) { static const float kc[7] = { 41.f, 36.f, 18.f, 0.f, 13.f, 31.f, 41.f };
                for (int d = -3; d <= 3; ++d) { const int j = bi + d; if (d != 0 && j >= 0 && j < nb) dv[(size_t) j] = juce::jmin (dv[(size_t) j], P - kc[d + 3]); } }
        }
        for (int i = 0; i < nb; ++i)
        {
            if (spec.edges[(size_t) i + 1] <= fmin || spec.edges[(size_t) i] >= fmaxv) continue;
            // barras ajustadas a pixeles enteros, con 1 px de separacion y sin halo: bandas vecinas con el mismo nivel se leen como una sola linea
            const int x0 = (int) std::lround (xOf (spec.edges[(size_t) i])), x1 = (int) std::lround (xOf (spec.edges[(size_t) i + 1])); const int y = (int) std::lround (yOf (dv[(size_t) i]));
            const float lv = juce::jlimit (0.f, 1.f, (dv[(size_t) i] + 50.f) / 50.f);
            const auto col = specSolid ? specCol.darker (0.45f).interpolatedWith (specCol.brighter (0.3f), lv) : kBlue.interpolatedWith (kPink, lv).brighter (0.35f);
            const int bw = juce::jmax (1, x1 - x0 - 1), bh = plot.getBottom() - y; if (bh <= 0) continue;
            const float al = (float) barAlphaPct / 100.f;
            g.setColour (col.withAlpha (0.28f * al)); g.fillRect (x0, y, bw, bh);                                   // base de brillo (dentro de la barra, no sobresale)
            g.setColour (col.withAlpha (al)); g.fillRect (x0, y, bw, bh);                                           // barra (opacidad ajustable)
            g.setColour (juce::Colours::white.withAlpha (0.8f * juce::jmin (1.f, al + 0.15f))); g.fillRect (x0, y, bw, 1);   // borde superior fino del mismo tono
        }
    }
}

void TitMeterEditor::hbar (juce::Graphics& g, juce::Rectangle<int> r, float v, float lo, float hi, juce::Colour c, const juce::String& label, const juce::String& txt, float marker)
{
    g.setColour (juce::Colours::white.withAlpha (0.85f)); g.setFont (12.f);
    g.drawText (label, r.removeFromTop (14), juce::Justification::left);
    auto bar = r.removeFromTop (14); g.setColour (juce::Colour (0x44ffffff)); g.drawRect (bar);
    const float f = juce::jlimit (0.f, 1.f, (v - lo) / (hi - lo));
    g.setColour (c); g.fillRect (bar.getX() + 1, bar.getY() + 1, (int) ((bar.getWidth() - 2) * f), bar.getHeight() - 2);
    if (marker > -999.f) { g.setColour (juce::Colours::white.withAlpha (0.7f)); g.drawVerticalLine (bar.getX() + (int) (bar.getWidth() * (marker - lo) / (hi - lo)), (float) bar.getY(), (float) bar.getBottom()); }
    g.setColour (juce::Colours::white); g.drawText (txt, bar, juce::Justification::centred);
}

void TitMeterEditor::drawDrawer (juce::Graphics& g, juce::Rectangle<int>)
{
    auto a = statsArea;
    const float lufsV[5] = { proc.momentary.load(), proc.momMax.load(), proc.shortTerm.load(), proc.shortMax.load(), proc.integrated.load() };
    static const char* lufsN[5] = { "LUFS M", "LUFS M max", "LUFS S", "LUFS S max", "LUFS I" };
    const float lufs = lufsV[juce::jlimit (0, 4, lufsView)];
    auto row = [&] { auto r = a.removeFromTop (28); a.removeFromTop (2); return r; };
    hbar (g, row(), lufs, -40.f, 0.f, barCol, lufsN[juce::jlimit (0, 4, lufsView)], lufs > -100.f ? juce::String (lufs, 1) : "-inf");
    { auto r = row (); g.setColour (juce::Colours::white); g.setFont (12.f); g.drawText ("LRA " + juce::String (proc.lra.load(), 1) + " LU    DR " + juce::String (proc.dr.load(), 1) + " dB", r, juce::Justification::centredLeft); }
    const float rms = proc.rmsDb.load();
    hbar (g, row(), rms, -40.f, 0.f, barCol, "RMS", rms > -100.f ? juce::String (rms, 1) + " dB" : "-inf");
    const float pk = proc.peakDb.load();
    hbar (g, row(), pk, -40.f, 2.f, barCol, "PEAK", pk > -100.f ? juce::String (pk, 1) + " dB" : "-inf", 0.f);
    const float tp = proc.truePeakDb.load();
    hbar (g, row(), tp, -40.f, 2.f, barCol, "TRUE PEAK", tp > -100.f ? juce::String (tp, 1) + " dBTP" : "-inf", 0.f);
    const float co = proc.corr.load();
    hbar (g, row(), co, -1.f, 1.f, barCol, "CORRELATION", juce::String (co, 2), 0.f);
    const float pn = proc.pan.load();
    hbar (g, row(), pn, -1.f, 1.f, barCol, "PAN  L - R", juce::String (pn, 2), 0.f);
}

void TitMeterEditor::drawGonio (juce::Graphics& g, juce::Rectangle<int> area)
{
    auto gr = area.withSizeKeepingCentre (juce::jmin (area.getWidth(), area.getHeight()), juce::jmin (area.getWidth(), area.getHeight()));
    g.setColour (juce::Colour (0xff050509).withAlpha ((float) gonioBgPct / 100.f)); g.fillRect (gr);   // fondo oscuro, con la opacidad elegida en el menu (por defecto 30 %): deja ver el fondo del plugin
    g.setColour (juce::Colour (0x44ffffff)); g.drawRect (gr); g.drawLine ((float) gr.getX(), (float) gr.getBottom(), (float) gr.getRight(), (float) gr.getY(), 0.5f); g.drawLine ((float) gr.getX(), (float) gr.getY(), (float) gr.getRight(), (float) gr.getBottom(), 0.5f);
    g.setColour (gonioCol.withAlpha (0.8f));
    const float cx = gr.getCentreX(), cy = gr.getCentreY(), sc = gr.getWidth() * 0.5f / 1.4142f;   // L=R=fondo de escala llega justo al borde
    g.saveState(); g.reduceClipRegion (gr);
    for (size_t i = 0; i < goL.size(); ++i) { const float l = goL[i], r = goR[i]; const float m = (l + r) * 0.7071f, s = (l - r) * 0.7071f; g.fillRect (cx + s * sc, cy - m * sc, 1.5f, 1.5f); }
    g.restoreState();
}

// Medidor de salida L/R: dos barras verticales (-60 a +3 dB) y encima el pico retenido (clic = reiniciar; Reset del panel tambien)
void TitMeterEditor::drawOut (juce::Graphics& g, juce::Rectangle<int> a)
{
    a = a.reduced (6, 6);
    g.setColour (juce::Colours::white.withAlpha (0.85f)); g.setFont (12.f); g.drawText ("OUT", a.removeFromTop (14), juce::Justification::centred);
    auto numRow = a.removeFromTop (18); auto labRow = a.removeFromBottom (14);
    const float hl = uiHoldL, hr = uiHoldR;   // marca de pico: se queda 2 s y baja sola
    const float nl = numL, nr = numR;         // numeros estabilizados (ver kNumFrames)
    auto num = [&] (juce::Rectangle<int> r, float h)
    {
        g.setColour (h > 0.f ? juce::Colour (0xffff5050) : juce::Colours::white); g.setFont (juce::Font (juce::FontOptions (13.f, juce::Font::bold)));
        g.drawText (h > -100.f ? juce::String (h, 1) : "-inf", r, juce::Justification::centred);
    };
    const int w = a.getWidth() / 2;
    auto cl = a.withWidth (w).reduced (4, 0), cr = a.withTrimmedLeft (w).reduced (4, 0);
    num (numRow.withWidth (w), nl); num (numRow.withTrimmedLeft (w), nr);
    g.setColour (juce::Colours::white.withAlpha (0.85f)); g.setFont (12.f);
    g.drawText ("L", labRow.withWidth (w), juce::Justification::centred); g.drawText ("R", labRow.withTrimmedLeft (w), juce::Justification::centred);
    auto bar = [&] (juce::Rectangle<int> r, float v, float hold)
    {
        g.setColour (juce::Colour (0x44ffffff)); g.drawRect (r);
        const float lo = -60.f, hi = 3.f;
        auto yOf = [&] (float db) { return r.getBottom() - r.getHeight() * juce::jlimit (0.f, 1.f, (db - lo) / (hi - lo)); };
        const float y = yOf (v);
        g.setColour (barCol); g.fillRect ((float) r.getX() + 1.f, y, (float) r.getWidth() - 2.f, (float) r.getBottom() - 1.f - y);
        g.setColour (juce::Colours::white.withAlpha (0.35f)); g.drawHorizontalLine ((int) yOf (0.f), (float) r.getX(), (float) r.getRight());
        if (hold > -100.f) { g.setColour (juce::Colours::white.withAlpha (0.9f)); g.fillRect ((float) r.getX() + 1.f, yOf (hold) - 1.f, (float) r.getWidth() - 2.f, 2.f); }
    };
    bar (cl, dispL, hl); bar (cr, dispR, hr);
}
