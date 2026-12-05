#include <cstdint>
#include "../Source/TitMeterCore.h"
#include <cstdio>
#include <fstream>
#include <cstring>
using namespace titmeter;
static bool rd(const char*fn,std::vector<float>&L,std::vector<float>&R){
  std::ifstream f(fn,std::ios::binary); if(!f) return false; std::vector<unsigned char> d((std::istreambuf_iterator<char>(f)),{});
  size_t p=12; size_t dp=0,dn=0; while(p+8<=d.size()){ uint32_t sz; memcpy(&sz,&d[p+4],4); if(!memcmp(&d[p],"data",4)){dp=p+8;dn=sz;break;} p+=8+sz; }
  for(size_t i=0;i+6<=dn;i+=6){ auto s=[&](size_t o){ int32_t v=(d[dp+o])|(d[dp+o+1]<<8)|(d[dp+o+2]<<16); if(v&0x800000) v|=~0xFFFFFF; return v/8388608.f; }; L.push_back(s(i)); R.push_back(s(i+3)); }
  return true; }
int main(int argc,char**argv){
  const double fs=48000;
  for(int a=1;a<argc;++a){
    std::vector<float> L,R; if(!rd(argv[a],L,R)){puts("no file");continue;}
    printf("== %s\n",argv[a]);
    Loudness ld; ld.prepare(fs,2); PeakMeter pl,pr; pl.prepare(); pr.prepare(); Stereo st; st.prepare(fs);
    double sp=0,tp=0; size_t n=L.size();
    Spectrum sL,sR,sM; sL.prepare(fs); sR.prepare(fs); sM.prepare(fs);
    size_t blk=480; size_t next=0; int seg=0; double acc=0;
    for(size_t i=0;i<n;i+=blk){ size_t m=std::min(blk,n-i); const float* ch[2]={&L[i],&R[i]}; ld.process(ch,(int)m);
      for(size_t j=0;j<m;++j){ sp=std::max(sp,(double)std::max(std::fabs(L[i+j]),std::fabs(R[i+j]))); tp=std::max(tp,(double)std::max(pl.push(L[i+j]),pr.push(R[i+j]))); st.push(L[i+j],R[i+j]); sL.push(L[i+j]); sR.push(R[i+j]); sM.push(0.5f*(L[i+j]+R[i+j])); }
      // muestra cada 2s, 4 s para tonos
      if((i+m)%96000<blk && (i+m)>=96000){ sL.computeAmp(); sR.computeAmp(); sM.compute(100); for(int b=0;b<sL.numBars();++b){ sL.bars[b]=sL.amp[b]>1e-9?20*std::log10(sL.amp[b]):-120.f; sR.bars[b]=sR.amp[b]>1e-9?20*std::log10(sR.amp[b]):-120.f; }
        float mx=-200,mxM=-200,mxA=-200; int bi=0; for(int b=0;b<sL.numBars();++b){ float av=20*std::log10(0.5*(std::pow(10,sL.bars[b]/20)+std::pow(10,sR.bars[b]/20))+1e-12); if(av>mxA){mxA=av;bi=b;} mxM=std::max(mxM,sM.bars[b]); }
        printf(" t=%4.1fs M=%.2f S=%.2f  espectro: max(media L,R)=%.2f en %.0f Hz, max(mono)=%.2f  RMS=%.2f\n",(i+m)/fs,ld.momentary,ld.shortTerm,mxA,sL.edges[bi],mxM,st.rmsDb()); }
    }
    printf(" pico muestra=%.2f dB  pico real=%.2f dB  RMS=%.2f  I=%.2f LRA=%.1f corr=%.2f pan=%.2f\n",20*log10(sp),20*log10(tp),st.rmsDb(),ld.integrated,ld.lra,st.correlation(),st.pan());
  }
}
