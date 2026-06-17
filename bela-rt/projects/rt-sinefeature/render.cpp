// ml-flucoma / rt-sinefeature — FluidSineFeature in render(): STFT->complex spec->detected sinusoidal
// peaks. Oracle: ISW=0, underruns=0; 440 tone -> top peak freq ~ 440.
#include <Bela.h>
#include <cmath>
#include <cstdio>
#include <vector>
#include <flucoma/data/FluidMemory.hpp>
#include <memory/static_allocator.hpp>
#include <flucoma/algorithms/public/STFT.hpp>
#include <flucoma/algorithms/public/SineFeature.hpp>
#include <flucoma/data/TensorTypes.hpp>
#include <flucoma/data/FluidTensor.hpp>
using namespace fluid; using namespace fluid::algorithm;
static const int kWin=1024,kFFT=1024,kHop=512,kBins=kFFT/2+1,kPk=10;
static const float kFreq=440.f,kAmp=0.5f,kSeconds=5.f;
static const char* kCapturePath="/root/Bela/projects/rt-sinefeature/capture.f32";
static foonathan::memory::static_allocator_storage<256*1024> gStorage;
static STFT* gSTFT=nullptr; static SineFeature* gSF=nullptr; static fluid::Allocator* gAlloc=nullptr;
static FluidTensor<std::complex<double>,1>* gSpec=nullptr; static RealVector *gWin=nullptr,*gFreq=nullptr,*gMag=nullptr;
static float gPhase=0.f,gInvSr=0.f; static int gFill=0; static float gTop=0; static double gWindowBuf[kWin];
static std::vector<float> gCap; static size_t gCapIdx=0,gCapMax=0;
bool setup(BelaContext* c, void*){
	gInvSr=1.f/c->audioSampleRate;
	static foonathan::memory::static_allocator sa{gStorage};
	static fluid::Allocator alloc{ foonathan::memory::allocator_reference<foonathan::memory::static_allocator>(sa) };
	gAlloc=&alloc;
	static STFT stft(kWin,kFFT,kHop); static SineFeature sf(*gAlloc); sf.init(kWin,kFFT);
	static FluidTensor<std::complex<double>,1> spec(kBins); static RealVector win(kWin),freq(kPk),mag(kPk);
	gSTFT=&stft; gSF=&sf; gSpec=&spec; gWin=&win; gFreq=&freq; gMag=&mag;
	gCapMax=(size_t)(c->audioSampleRate*kSeconds/kHop)+1; gCap.assign(gCapMax,0.f);
	for(int i=0;i<kWin;++i) gWin->data()[i]=0.0;
	gSTFT->processFrame(*gWin,*gSpec); { ComplexVectorView sv(*gSpec); gSF->processFrame(sv,*gFreq,*gMag,c->audioSampleRate,-40.0,0,*gAlloc); }
	Bela_cpuMonitoringInit(1000); return true;
}
void render(BelaContext* c, void*){
	for(unsigned int n=0;n<c->audioFrames;++n){
		float s=kAmp*sinf(2.f*(float)M_PI*gPhase); gPhase+=kFreq*gInvSr; if(gPhase>=1.f)gPhase-=1.f;
		for(unsigned int ch=0;ch<c->audioOutChannels;++ch) audioWrite(c,n,ch,s);
		gWindowBuf[gFill++]=(double)s;
		if(gFill==kWin){ for(int i=0;i<kWin;++i) gWin->data()[i]=gWindowBuf[i];
			gSTFT->processFrame(*gWin,*gSpec);
			ComplexVectorView sv(*gSpec); int np=(int)gSF->processFrame(sv,*gFreq,*gMag,c->audioSampleRate,-40.0,0,*gAlloc);
			gTop = np>0 ? (float)gFreq->data()[0] : 0.f; if(gCapIdx<gCapMax) gCap[gCapIdx++]=gTop;
			for(int i=0;i<kWin-kHop;++i) gWindowBuf[i]=gWindowBuf[i+kHop]; gFill=kWin-kHop; }
	}
	if(gCapIdx>=gCapMax) Bela_requestStop();
}
void cleanup(BelaContext* c, void*){
	FILE* f=fopen(kCapturePath,"wb"); if(f){fwrite(gCap.data(),sizeof(float),gCapIdx,f);fclose(f);}
	BelaCpuData* cpu=Bela_cpuMonitoringGet();
	fprintf(stderr,"RT_SINEFEATURE_RESULT sr=%.0f hops=%zu top_peak=%.2f cpu_percent=%.3f underruns=%u\n",
		c->audioSampleRate,gCapIdx,gTop,cpu?cpu->percentage:-1.f,c->underrunCount);
}
