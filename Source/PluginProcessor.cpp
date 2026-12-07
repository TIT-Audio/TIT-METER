#include "PluginProcessor.h"
#include "PluginEditor.h"

juce::File TitMeterProcessor::settingsFile()
{ return juce::File::getSpecialLocation (juce::File::userApplicationDataDirectory).getChildFile ("TIT Audio").getChildFile ("TITMETER.settings"); }
int TitMeterProcessor::settingInt (const juce::String& key, int def)
{
    auto f = settingsFile(); if (! f.existsAsFile()) return def;
    for (auto& l : juce::StringArray::fromLines (f.loadFileAsString()))
        if (l.upToFirstOccurrenceOf ("=", false, false).trim().equalsIgnoreCase (key)) return l.fromFirstOccurrenceOf ("=", false, false).trim().getIntValue();
    return def;
}
void TitMeterProcessor::setSettingInt (const juce::String& key, int v)
{
    auto f = settingsFile(); f.getParentDirectory().createDirectory();
    juce::StringArray out; bool done = false;
    if (f.existsAsFile()) for (auto& l : juce::StringArray::fromLines (f.loadFileAsString()))
    { if (l.upToFirstOccurrenceOf ("=", false, false).trim().equalsIgnoreCase (key)) { out.add (key + " = " + juce::String (v)); done = true; } else if (l.isNotEmpty()) out.add (l); }
    if (! done) out.add (key + " = " + juce::String (v));
    f.replaceWithText (out.joinIntoString ("\n") + "\n");
}

TitMeterProcessor::TitMeterProcessor()
    : AudioProcessor (BusesProperties().withInput ("Input", juce::AudioChannelSet::stereo(), true).withOutput ("Output", juce::AudioChannelSet::stereo(), true)) {}

void TitMeterProcessor::prepareToPlay (double sr, int)
{
    sampleRate = sr; loud.prepare (sr, 2); st.prepare (sr); for (auto& p : pk) p.prepare ();
}

void TitMeterProcessor::processBlock (juce::AudioBuffer<float>& b, juce::MidiBuffer&)
{
    juce::ScopedNoDenormals nd;
    const int n = b.getNumSamples(), nc = b.getNumChannels();
    if (resetFlag.exchange (false)) { loud.reset(); peakHold = tpHold = -120.f; holdL = holdR = -120.f; momMax = shortMax = -120.f; }
    const float* l = b.getReadPointer (0); const float* r = nc > 1 ? b.getReadPointer (1) : l;
    const float* ch[2] = { l, r };
    loud.process (ch, n);
    float bp = 0.f, btp = 0.f, bl = 0.f, br = 0.f;
    for (int i = 0; i < n; ++i)
    {
        bl = juce::jmax (bl, std::abs (l[i])); br = juce::jmax (br, std::abs (r[i]));
        st.push (l[i], r[i]); bp = juce::jmax (bp, std::abs (l[i]), std::abs (r[i]));
        btp = juce::jmax (btp, pk[0].push (l[i]), pk[1].push (r[i]));
    }
    const float bpd = juce::Decibels::gainToDecibels (bp, -120.f), btd = juce::Decibels::gainToDecibels (btp, -120.f);
    // pico retenido hasta pulsar Reset (el medidor profesional lo mantiene mas de 5 s)
    peakHold = juce::jmax (peakHold, bpd); tpHold = juce::jmax (tpHold, btd);
    // DR: pico de los ultimos ~100 ms menos LUFS momentaneo (igual que el medidor profesional; 0 si es negativo)
    drCount += n; drPeak = juce::jmax (drPeak, bp); if (drCount > (int) (sampleRate.load() * 0.1)) { drPrev = drPeak; drPeak = bp; drCount = n; }
    { const float pk100 = juce::Decibels::gainToDecibels (juce::jmax (drPeak, drPrev), -120.f); dr = juce::jmax (0.f, pk100 - (float) loud.momentary); }
    { const float dl = juce::Decibels::gainToDecibels (bl, -120.f), dr2 = juce::Decibels::gainToDecibels (br, -120.f);
      // el maximo de TODOS los bloques desde la ultima lectura de la interfaz (antes solo se veia el ultimo bloque y se perdian picos)
      float v = outL.load(); while (dl > v && ! outL.compare_exchange_weak (v, dl)) {}
      v = outR.load(); while (dr2 > v && ! outR.compare_exchange_weak (v, dr2)) {}
      holdL = juce::jmax (holdL.load(), dl); holdR = juce::jmax (holdR.load(), dr2); }
    peakDb = peakHold; truePeakDb = tpHold;
    momentary = (float) loud.momentary; shortTerm = (float) loud.shortTerm; momMax = juce::jmax (momMax.load(), momentary.load()); shortMax = juce::jmax (shortMax.load(), shortTerm.load()); integrated = (float) loud.integrated; lra = (float) loud.lra;
    rmsDb = (float) st.rmsDb(); corr = (float) st.correlation(); pan = (float) st.pan();
    // cola para el espectro (mono) y el goniometro
    int s1, z1, s2, z2; fifo.prepareToWrite (n, s1, z1, s2, z2);
    for (int i = 0; i < z1; ++i) { fifoBuf[(size_t) (s1 + i)] = l[i]; fifoBufR[(size_t) (s1 + i)] = r[i]; }
    for (int i = 0; i < z2; ++i) { fifoBuf[(size_t) (s2 + i)] = l[z1 + i]; fifoBufR[(size_t) (s2 + i)] = r[z1 + i]; }
    fifo.finishedWrite (z1 + z2);
    const int gstep = juce::jmax (1, n / 64);
    for (int i = 0; i < n; i += gstep) { int a, za, bb, zb; gfifo.prepareToWrite (1, a, za, bb, zb); if (za > 0) { gL[(size_t) a] = l[i]; gR[(size_t) a] = r[i]; gfifo.finishedWrite (1); } }
}

juce::AudioProcessorEditor* TitMeterProcessor::createEditor() { return new TitMeterEditor (*this); }
void TitMeterProcessor::getStateInformation (juce::MemoryBlock& d)
{ juce::XmlElement x ("TITMETER"); x.setAttribute ("w", editorWidth); x.setAttribute ("h", editorHeight); x.setAttribute ("mode", analyzerMode); x.setAttribute ("drawer", drawerState); x.setAttribute ("lufs", lufsState); copyXmlToBinary (x, d); }
void TitMeterProcessor::setStateInformation (const void* d, int s)
{ if (auto x = getXmlFromBinary (d, s)) { editorWidth = x->getIntAttribute ("w", 980); editorHeight = x->getIntAttribute ("h", 560); analyzerMode = x->getStringAttribute ("mode"); drawerState = x->getIntAttribute ("drawer", -1); lufsState = juce::jlimit (0, 4, x->getIntAttribute ("lufs", 0)); } }
juce::AudioProcessor* JUCE_CALLTYPE createPluginFilter() { return new TitMeterProcessor(); }
