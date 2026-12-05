#include <cstdint>
#include "../Source/TitMeterCore.h"
#include <cstdio>
#include <fstream>
#include <cstring>
using namespace titmeter;
int main(int,char**argv){ std::ifstream f(argv[1],std::ios::binary); std::vector<unsigned char> d((std::istreambuf_iterator<char>(f)),{});
  size_t p=12,dp=0,dn=0; while(p+8<=d.size()){ uint32_t sz; memcpy(&sz,&d[p+4],4); if(!memcmp(&d[p],"data",4)){dp=p+8;dn=sz;break;} p+=8+sz; }
  std::vector<float> L,R; for(size_t i=0;i+6<=dn;i+=6){ auto s=[&](size_t o){ int32_t v=(d[dp+o])|(d[dp+o+1]<<8)|(d[dp+o+2]<<16); if(v&0x800000) v|=~0xFFFFFF; return v/8388608.f; }; L.push_back(s(i)); R.push_back(s(i+3)); }
  Spectrum a,b; a.prepare(48000); b.prepare(48000); const double fs=48000; int nb=a.numBars(); std::vector<double> acc(nb,0); int cnt=0;
  for(size_t i=0;i<L.size();++i){ a.push(L[i]); b.push(R[i]); if(i>16384 && i%4800==0){ a.computeAmp(); b.computeAmp(); for(int k=0;k<nb;++k) acc[k]+=20*std::log10(0.5*(a.amp[k]+b.amp[k])+1e-12); ++cnt; } }
  double fr[]={20,50,100,200,500,1000,2000,5000,10000,18000};
  for(double ff:fr){ double s=0;int n=0; for(int k=0;k<nb;++k) if(a.edges[k]>=ff&&a.edges[k]<ff*1.5){ s+=acc[k]/cnt; ++n; } printf("%6.0f Hz: %.1f dB\n",ff,n?s/n:0); } }
