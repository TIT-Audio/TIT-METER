#pragma once
#include "PluginProcessor.h"

class TitMeterEditor : public juce::AudioProcessorEditor, private juce::Timer
{
public:
    explicit TitMeterEditor (TitMeterProcessor&);
    ~TitMeterEditor() override { setLookAndFeel (nullptr); proc.editorWidth = getWidth(); proc.editorHeight = getHeight(); }
    void paint (juce::Graphics&) override;
    void resized() override;
    void mouseDown (const juce::MouseEvent&) override;
private:
    void timerCallback() override;
    void loadBackground();
    void showSettings();
    void fillLufsBox();
    void drawBars (juce::Graphics&, juce::Rectangle<int>);
    void drawDrawer (juce::Graphics&, juce::Rectangle<int>);
    void hbar (juce::Graphics&, juce::Rectangle<int>, float v, float lo, float hi, juce::Colour c, const juce::String& label, const juce::String& txt, float marker = -1000.f);
    TitMeterProcessor& proc;
    juce::LookAndFeel_V4 laf;
    juce::Image bg;
    titmeter::Spectrum spec, specR;
    double specFs = 0;
    bool fftMode = false, drawerOn = false, gonioOn = true, gonioShown = false, specSolid = true;
    juce::Colour barCol { 0xff3aa0ff }, specCol { 0xff3aa0ff }, gonioCol { 0xffff2fb0 };
    int gonioBgPct = 30;   // opacidad del fondo del goniometro (%)
    int barAlphaPct = 73;   // opacidad de las barritas RTA (%)
    int fallDbPerSec = 17;   // velocidad de caida de las barras (dB/s)
    int lufsView = 0;   // 0 momentaneo, 1 momentaneo max, 2 corto, 3 corto max, 4 integrado
    juce::TextButton settings { "..." }, drawerBtn { ">>" }, resetBtn { "Reset" }, gonioBtn { "XY" };
    juce::ComboBox lufsBox;
    juce::Rectangle<int> barsArea, drawerArea, outArea, statsArea, gonioArea;
    void applyLimits();
    int minWidth() const { return drawerOn ? 940 : 520; }
    void drawGonio (juce::Graphics&, juce::Rectangle<int>);
    float dispL = -120.f, dispR = -120.f;
    static constexpr int kNumFrames = 10;   // constante: cuanto mas alta, mas quietos los numeros del OUT (10 = ~3 actualizaciones/s)
    float numL = -120.f, numR = -120.f, numAccL = -120.f, numAccR = -120.f; int numCnt = 0;
    float uiHoldL = -120.f, uiHoldR = -120.f; int uiAgeL = 0, uiAgeR = 0;
    void drawOut (juce::Graphics&, juce::Rectangle<int>);
    std::vector<float> goL, goR; int goPos = 0;
};
