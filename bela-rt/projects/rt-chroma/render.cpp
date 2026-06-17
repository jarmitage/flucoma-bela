// ml-flucoma / rt-chroma — FluidChroma (ChromaFilterBank) in a real Bela render(). STFT->mag->12
// chroma; capture the dominant pitch-class bin per hop. RT template: static_allocator + setup warmup
// + -O2 distcc. Oracle: ISW=0, underruns=0, the 440 Hz (A4) tone yields a STABLE dominant bin.
#include <Bela.h>
#include <cmath>
#include <cstdio>
#include <vector>
#include <flucoma/data/FluidMemory.hpp>
#include <memory/static_allocator.hpp>
#include <flucoma/algorithms/public/STFT.hpp>
#include <flucoma/algorithms/public/ChromaFilterBank.hpp>
#include <flucoma/data/TensorTypes.hpp>
#include <flucoma/data/FluidTensor.hpp>
using namespace fluid; using namespace fluid::algorithm;
static const int kWin=1024,kFFT=1024,kHop=512,kBins=kFFT/2+1,kNChroma=12;
static const float kFreq=440.f,kAmp=0.5f,kSeconds=5.f;
static const char* kCapturePath="/root/Bela/projects/rt-chroma/capture.f32";
static foonathan::memory::static_allocator_storage<256*1024> gStorage;
static STFT* gSTFT=nullptr; static ChromaFilterBank* gChroma=nullptr; static fluid::Allocator* gAlloc=nullptr;
static FluidTensor<std::complex<double>,1>* gSpec=nullptr; static RealVector *gWin=nullptr,*gMag=nullptr,*gOut=nullptr;
static float gPhase=0.f,gInvSr=0.f; static int gFill=0;
static std::vector<float> gCap; static size_t gCapIdx=0,gCapMax=0; static int gLastBin=-1; static double gWindowBuf[kWin];
static int argmax(const RealVector& v,int n){ int p=0; double m=-1e30; for(int i=0;i<n;++i){double x=v.data()[i]; if(x>m){m=x;p=i;}} return p; }
bool setup(BelaContext* c, void*){
	gInvSr=1.f/c->audioSampleRate;
	static foonathan::memory::static_allocator sa{gStorage};
	static fluid::Allocator alloc{ foonathan::memory::allocator_reference<foonathan::memory::static_allocator>(sa) };
	gAlloc=&alloc;
	static STFT stft(kWin,kFFT,kHop);
	static ChromaFilterBank chroma(kBins,kFFT,*gAlloc); chroma.init(kNChroma,kBins,440.0,c->audioSampleRate,*gAlloc);
	static FluidTensor<std::complex<double>,1> spec(kBins); static RealVector win(kWin),mag(kBins),out(kNChroma);
	gSTFT=&stft; gChroma=&chroma; gSpec=&spec; gWin=&win; gMag=&mag; gOut=&out;
	gCapMax=(size_t)(c->audioSampleRate*kSeconds/kHop)+1; gCap.assign(gCapMax,0.f);
	for(int i=0;i<kWin;++i) gWin->data()[i]=0.0;
	gSTFT->processFrame(*gWin,*gSpec); STFT::magnitude(*gSpec,*gMag); gChroma->processFrame(*gMag,*gOut,0,-1,0);
	Bela_cpuMonitoringInit(1000); return true;
}
void render(BelaContext* c, void*){
	for(unsigned int n=0;n<c->audioFrames;++n){
		float s=kAmp*sinf(2.f*(float)M_PI*gPhase); gPhase+=kFreq*gInvSr; if(gPhase>=1.f)gPhase-=1.f;
		for(unsigned int ch=0;ch<c->audioOutChannels;++ch) audioWrite(c,n,ch,s);
		gWindowBuf[gFill++]=(double)s;
		if(gFill==kWin){
			for(int i=0;i<kWin;++i) gWin->data()[i]=gWindowBuf[i];
			gSTFT->processFrame(*gWin,*gSpec); STFT::magnitude(*gSpec,*gMag);
			gChroma->processFrame(*gMag,*gOut,0,-1,0);
			gLastBin=argmax(*gOut,kNChroma); if(gCapIdx<gCapMax) gCap[gCapIdx++]=(float)gLastBin;
			for(int i=0;i<kWin-kHop;++i) gWindowBuf[i]=gWindowBuf[i+kHop]; gFill=kWin-kHop;
		}
	}
	if(gCapIdx>=gCapMax) Bela_requestStop();
}
void cleanup(BelaContext* c, void*){
	FILE* f=fopen(kCapturePath,"wb"); if(f){fwrite(gCap.data(),sizeof(float),gCapIdx,f);fclose(f);}
	BelaCpuData* cpu=Bela_cpuMonitoringGet();
	fprintf(stderr,"RT_CHROMA_RESULT sr=%.0f hops=%zu dominant_bin=%d cpu_percent=%.3f underruns=%u\n",
		c->audioSampleRate,gCapIdx,gLastBin,cpu?cpu->percentage:-1.f,c->underrunCount);
}
