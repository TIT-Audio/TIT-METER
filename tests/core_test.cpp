#include "../Source/TitMeterCore.h"
#include <cstdio>
using namespace titmeter;
static int fails=0; static void chk(const char* n,double v,double e,double tol){ bool ok=std::abs(v-e)<=tol; if(!ok) ++fails; printf("%-46s %9.3f  esperado %8.3f +-%.2f  %s\n",n,v,e,tol,ok?"OK":"FALLA"); }
int main(){
  for(double fs: {44100.0,48000.0,96000.0}){
    // senoidal 1 kHz estereo, 0 dBFS pico en ambos canales -> ~0 LUFS (BS.1770: -3.01 por canal + 3.01 por dos canales)
    Loudness L; L.prepare(fs,2); int n=(int)(fs*10); std::vector<float> a(n);
    for(int i=0;i<n;++i) a[i]=(float)std::sin(2*kPi*1000.0*i/fs)*(float)std::pow(10.0,-23.0/20.0+3.0103/20.0);
    for(int i=0;i<n;i+=512) { const float* q[2]={a.data()+i,a.data()+i}; L.process(q,std::min(512,n-i)); }
    char t[80];
    sprintf(t,"fs %.0f: sin 1kHz (-23 dBFS RMS por canal) momentaneo",fs); chk(t,L.momentary,-19.99,0.06);
    sprintf(t,"fs %.0f: integrado",fs); chk(t,L.integrated,-19.99,0.06);
    sprintf(t,"fs %.0f: corto 3 s",fs); chk(t,L.shortTerm,-19.99,0.06);
  }
  { // ruido blanco: pico real vs muestra
    PeakMeter pm; pm.prepare(); float m=0,ms=0; for(int i=0;i<4000;++i){ float x=(float)std::sin(2*kPi*i/4.0+kPi/4)*0.7071f; ms=std::max(ms,std::abs(x)); float v=pm.push(x); if(i>200) m=std::max(m,v); }
    chk("pico real senoide fs/4 fase 45 (dB)",20*std::log10(m),-3.01,0.03); chk("pico de muestra (dB)",20*std::log10(ms),-6.02,0.05); }
  { // espectro: senoide 1 kHz a -6 dBFS -> barra ~ -6
    Spectrum sp; sp.prepare(48000); for(int i=0;i<40000;++i) sp.push((float)(0.5*std::sin(2*kPi*1000.0*i/48000.0))); sp.compute();
    float mx=-200; for(float v:sp.bars) mx=std::max(mx,v); chk("espectro: senoide -6 dBFS (dB)",mx,-6.0,1.0); printf("barras: %d\n",sp.numBars()); }
  { Stereo s; s.prepare(48000); for(int i=0;i<240000;++i){ float x=(float)std::sin(2*kPi*440.0*i/48000.0)*0.5f; s.push(x,x);} chk("correlacion mono",s.correlation(),1.0,0.01);
    Stereo s2; s2.prepare(48000); for(int i=0;i<48000;++i){ float x=(float)std::sin(2*kPi*440.0*i/48000.0)*0.5f; s2.push(x,-x);} chk("correlacion fase invertida",s2.correlation(),-1.0,0.01);
    chk("RMS senoide -6 dBFS pico",s.rmsDb(),-9.03,0.1); }
  printf(fails?"FALLOS: %d\n":"todo OK\n",fails); return fails?1:0; }
