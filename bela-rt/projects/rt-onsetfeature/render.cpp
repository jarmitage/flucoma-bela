// ml-flucoma / rt-onsetfeature — FluidOnsetFeature (OnsetDetectionFunctions) in a real Bela render().
// Per-frame ODF (internal FFT, spectral difference). RT template: static_allocator + warmup + -O2
// distcc, -p 128. Oracle: ISW=0, underruns=0, finite per-hop ODF. Onset-vs-steady correctness is
// proven in the standalone onsetfeature.cpp.
#include <Bela.h>
#include <cmath>
#include <cstdio>
#include <vector>
#include <flucoma/data/FluidMemory.hpp>
#include <memory/static_allocator.hpp>
#include <flucoma/algorithms/public/OnsetDetectionFunctions.hpp>
#include <flucoma/data/TensorTypes.hpp>
#include <flucoma/data/FluidTensor.hpp>
using namespace fluid; using namespace fluid::algorithm;
static const int kWin=1024,kFFT=1024,kHop=512,kFilt=5;
static const float kFreq=440.f,kAmp=0.5f,kSeconds=5.f;
static const char* kCapturePath="/root/Bela/projects/rt-onsetfeature/capture.f32";
static foonathan::memory::static_allocator_storage<256*1024> gStorage;
static OnsetDetectionFunctions* gODF=nullptr; static fluid::Allocator* gAlloc=nullptr;
static RealVector* gFrame=nullptr;
static float gPhase=0.f,gInvSr=0.f; static int gFill=0; static double gLastODF=0;
static std::vector<float> gCap; static size_t gCapIdx=0,gCapMax=0; static double gWindowBuf[kWin];
bool setup(BelaContext* c, void*){
	gInvSr=1.f/c->audioSampleRate;
	static foonathan::memory::static_allocator sa{gStorage};
	static fluid::Allocator alloc{ foonathan::memory::allocator_reference<foonathan::memory::static_allocator>(sa) };
	gAlloc=&alloc;
	static OnsetDetectionFunctions odf(kWin,kFilt,*gAlloc); odf.init(kWin,kFFT,kFilt);
	static RealVector frame(kWin);
	gODF=&odf; gFrame=&frame;
	gCapMax=(size_t)(c->audioSampleRate*kSeconds/kHop)+1; gCap.assign(gCapMax,0.f);
	for(int i=0;i<kWin;++i) gFrame->data()[i]=0.0;
	gODF->processFrame(*gFrame,0,kFilt,0,*gAlloc);   // warmup
	Bela_cpuMonitoringInit(1000); return true;
}
void render(BelaContext* c, void*){
	for(unsigned int n=0;n<c->audioFrames;++n){
		float s=kAmp*sinf(2.f*(float)M_PI*gPhase); gPhase+=kFreq*gInvSr; if(gPhase>=1.f)gPhase-=1.f;
		for(unsigned int ch=0;ch<c->audioOutChannels;++ch) audioWrite(c,n,ch,s);
		gWindowBuf[gFill++]=(double)s;
		if(gFill==kWin){
			for(int i=0;i<kWin;++i) gFrame->data()[i]=gWindowBuf[i];
			gLastODF=gODF->processFrame(*gFrame,0,kFilt,0,*gAlloc);
			if(gCapIdx<gCapMax) gCap[gCapIdx++]=(float)gLastODF;
			for(int i=0;i<kWin-kHop;++i) gWindowBuf[i]=gWindowBuf[i+kHop]; gFill=kWin-kHop;
		}
	}
	if(gCapIdx>=gCapMax) Bela_requestStop();
}
void cleanup(BelaContext* c, void*){
	FILE* f=fopen(kCapturePath,"wb"); if(f){fwrite(gCap.data(),sizeof(float),gCapIdx,f);fclose(f);}
	BelaCpuData* cpu=Bela_cpuMonitoringGet();
	fprintf(stderr,"RT_ONSET_RESULT sr=%.0f hops=%zu last_odf=%.4f cpu_percent=%.3f underruns=%u\n",
		c->audioSampleRate,gCapIdx,gLastODF,cpu?cpu->percentage:-1.f,c->underrunCount);
}
