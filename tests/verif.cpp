#include "../Source/TitMeterCore.h"
#include <cstdio>
#include <random>
using namespace titmeter;
static double barMax(Spectrum&s,double&fAt){ double m=0;int bi=0; for(int b=0;b<s.numBars();++b) if(s.amp[b]>m){m=s.amp[b];bi=b;} fAt=s.edges[bi]; return 20*std::log10(m); }
int main(){ const double fs=48000; std::mt19937 rng(7); std::normal_distribution<double> nd(0,1);
  printf("-- tonos (amplitud -20 dBFS) en frecuencias al azar y en bordes de barra --\n"); double worstHi=-99,worstLo=99;
  std::vector<double> fl; for(int i=0;i<40;++i) fl.push_back(30*std::pow(2.0,i*0.23));
  Spectrum tmp; tmp.prepare(fs); for(int b=3;b<tmp.numBars()-3;b+=9) fl.push_back(tmp.edges[b]*1.0005);   // justo en el borde de una barra
  for(double f:fl){ if(f>22000) continue; Spectrum s; s.prepare(fs); for(int i=0;i<40000;++i) s.push((float)(0.1*std::sin(2*kPi*f*i/fs))); s.computeAmp(); double fa; double d=barMax(s,fa)+20; worstHi=std::max(worstHi,d); worstLo=std::min(worstLo,d); }
  printf("  %zu tonos: error maximo %+.2f dB, minimo %+.2f dB (ideal 0)\n",fl.size(),worstHi,worstLo);
  printf("-- niveles --\n"); for(double db:{-60.,-40.,-20.,-6.,0.}){ Spectrum s; s.prepare(fs); double A=std::pow(10,db/20); for(int i=0;i<40000;++i) s.push((float)(A*std::sin(2*kPi*3333.3*i/fs))); s.computeAmp(); double fa; printf("  %5.0f dB -> %.2f dB\n",db,barMax(s,fa)); }
  printf("-- dos tonos (-20 y -26) 500 Hz y 4 kHz --\n"); { Spectrum s; s.prepare(fs); for(int i=0;i<40000;++i) s.push((float)(0.1*std::sin(2*kPi*500.0*i/fs)+0.05*std::sin(2*kPi*4000.0*i/fs))); s.computeAmp(); auto f=[&](double hz){ for(int b=0;b<s.numBars();++b) if(s.edges[b]<=hz&&hz<s.edges[b+1]) return 20*std::log10(s.amp[b]); return -999.0; }; printf("  500 Hz: %.2f  4 kHz: %.2f\n",f(500),f(4000)); }
  printf("-- ruido blanco y rosa, media en el tiempo por zona (dB) --\n");
  for(int kind=0;kind<2;++kind){ Spectrum s; s.prepare(fs); int nb=s.numBars(); std::vector<double> acc(nb,0); int cnt=0; std::vector<double> st(8,0);
    for(int i=0;i<48000*8;++i){ double w=nd(rng)*0.125; double x=w; if(kind==1){ static double b0=0,b1=0,b2=0; b0=0.99765*b0+w*0.0990460; b1=0.96300*b1+w*0.2965164; b2=0.57000*b2+w*1.0526913; x=(b0+b1+b2+w*0.1848)*0.5; } s.push((float)x);
      if(i>20000&&i%4800==0){ s.computeAmp(); for(int k=0;k<nb;++k) acc[k]+=20*std::log10(s.amp[k]+1e-12); ++cnt; } }
    printf("  %s:",kind?"rosa ":"blanco"); for(double ff:{100.,300.,1000.,3000.,10000.}){ double sm=0;int n=0; for(int k=0;k<nb;++k) if(s.edges[k]>=ff&&s.edges[k]<ff*1.6){sm+=acc[k]/cnt;++n;} printf("  %5.0f Hz %.1f",ff,sm/n); } printf("\n"); }
  printf("-- tono -20 + ruido rosa de fondo: el tono sigue marcando -20? --\n"); { Spectrum s; s.prepare(fs); double b0=0,b1=0,b2=0; for(int i=0;i<48000*3;++i){ double w=nd(rng)*0.03; b0=0.99765*b0+w*0.0990460; b1=0.96300*b1+w*0.2965164; b2=0.57000*b2+w*1.0526913; double x=(b0+b1+b2+w*0.1848)*0.5+0.1*std::sin(2*kPi*1000.0*i/fs); s.push((float)x);} s.computeAmp(); double fa=0; double v=barMax(s,fa); printf("  max barra = %.2f dB en %.0f Hz\n",v,fa); }
}
