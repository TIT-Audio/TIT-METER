#pragma once
#include <juce_audio_processors/juce_audio_processors.h>
#include "TitMeterCore.h"

class TitMeterProcessor : public juce::AudioProcessor
{
public:
    TitMeterProcessor();
    void prepareToPlay (double sr, int bs) override;
    void releaseResources() override {}
    bool isBusesLayoutSupported (const BusesLayout& l) const override
    { return l.getMainOutputChannelSet() == l.getMainInputChannelSet() && (l.getMainOutputChannelSet() == juce::AudioChannelSet::stereo() || l.getMainOutputChannelSet() == juce::AudioChannelSet::mono()); }
    void processBlock (juce::AudioBuffer<float>&, juce::MidiBuffer&) override;
    juce::AudioProcessorEditor* createEditor() override;
    bool hasEditor() const override { return true; }
    const juce::String getName() const override { return "TIT METER"; }
    bool acceptsMidi() const override { return false; }
    bool producesMidi() const override { return false; }
    double getTailLengthSeconds() const override { return 0.0; }
    int getNumPrograms() override { return 1; }
    int getCurrentProgram() override { return 0; }
    void setCurrentProgram (int) override {}
    const juce::String getProgramName (int) override { return {}; }
    void changeProgramName (int, const juce::String&) override {}
    void getStateInformation (juce::MemoryBlock&) override;
    void setStateInformation (const void*, int) override;

    static juce::File settingsFile();
    static int  settingInt (const juce::String& key, int def);
    static void setSettingInt (const juce::String& key, int v);
    void resetLoudness() { resetFlag = true; }

    // lecturas (hilo de audio -> interfaz)
    std::atomic<float> momentary { -120.f }, shortTerm { -120.f }, integrated { -120.f }, lra { 0.f };
    std::atomic<float> momMax { -120.f }, shortMax { -120.f };   // maximos de LUFS momentaneo y a corto plazo (se reinician con Reset)
    int lufsState = 0;                                           // tipo de LUFS elegido en el desplegable (por instancia)
    std::atomic<float> dr { 0.f }, rmsDb { -120.f }, peakDb { -120.f }, truePeakDb { -120.f }, corr { 0.f }, pan { 0.f };
    std::atomic<float> outL { -120.f }, outR { -120.f }, holdL { -120.f }, holdR { -120.f };   // salida L/R: pico del bloque y pico retenido (dB)
    std::atomic<double> sampleRate { 48000.0 };
    juce::AbstractFifo fifo { 65536 }; std::vector<float> fifoBuf = std::vector<float> (65536), fifoBufR = std::vector<float> (65536);
    juce::AbstractFifo gfifo { 8192 }; std::vector<float> gL = std::vector<float> (8192), gR = std::vector<float> (8192);   // goniometro
    int editorWidth = 980, editorHeight = 560;   // tamano de ventana recordado
    int drawerState = -1;                        // panel derecho: -1 = sin elegir (usa el ajuste de arranque), 0 = oculto, 1 = desplegado (por instancia; sobrevive al cerrar la ventana)
    juce::String analyzerMode;                   // "bars" o "fft" (por instancia)

private:
    titmeter::Loudness loud; titmeter::Stereo st; titmeter::PeakMeter pk[2];
    float peakHold = -120.f, tpHold = -120.f; int holdCount = 0;
    float drPeak = 0.f, drPrev = 0.f; int drCount = 0;
    std::atomic<bool> resetFlag { false };
};
