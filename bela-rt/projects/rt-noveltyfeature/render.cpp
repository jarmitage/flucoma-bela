// ml-flucoma / rt-noveltyfeature — FluidNoveltyFeature in render(): per-hop mag -> novelty curve
// (self-similarity kernel over a feature stream). Oracle: ISW=0, underruns=0; finite novelty
// (steady tone -> low novelty once the kernel fills).
#include <Bela.h>
#include <cmath>
#include <cstdio>
#include <vector>
#include <flucoma/data/FluidMemory.hpp>
#include <memory/static_allocator.hpp>
#include <flucoma/algorithms/public/STFT.hpp>
#include <flucoma/algorithms/public/NoveltyFeature.hpp>
#include <flucoma/data/TensorTypes.hpp>
#include <flucoma/data/FluidTensor.hpp>
using namespace fluid; using namespace fluid::algorithm;
static const int kWin=1024,kFFT=1024,kHop=512,kBins=kFFT/2+1,kKernel=3;
static const float kFreq=440.f,kAmp=0.5f,kSeconds=5.f;
static const char* kCapturePath="/root/Bela/projects/rt-noveltyfeature/capture.f32";
static foonathan::memory::static_allocator_storage<512*1024> gStorage;
static STFT* gSTFT=nullptr; static NoveltyFeature* gNov=nullptr; static fluid::Allocator* gAlloc=nullptr;
static FluidTensor<std::complex<double>,1>* gSpec=nullptr; static RealVector *gWin=nullptr,*gMag=nullptr;
static float gPhase=0.f,gInvSr=0.f; static int gFill=0; static float gNv=0; static double gWindowBuf[kWin];
static std::vector<float> gCap; static size_t gCapIdx=0,gCapMax=0;
bool setup(BelaContext* c, void*){
	gInvSr=1.f/c->audioSampleRate;
	static foonathan::memory::static_allocator sa{gStorage};
	static fluid::Allocator alloc{ foonathan::memory::allocator_reference<foonathan::memory::static_allocator>(sa) };
	gAlloc=&alloc;
	static STFT stft(kWin,kFFT,kHop);
	static NoveltyFeature nov(kKernel,kBins,1,*gAlloc); nov.init(kKernel,1,kBins,*gAlloc);
	static FluidTensor<std::complex<double>,1> spec(kBins); static RealVector win(kWin),mag(kBins);
	gSTFT=&stft; gNov=&nov; gSpec=&spec; gWin=&win; gMag=&mag;
	gCapMax=(size_t)(c->audioSampleRate*kSeconds/kHop)+1; gCap.assign(gCapMax,0.f);
	for(int i=0;i<kWin;++i) gWin->data()[i]=0.0;
	gSTFT->processFrame(*gWin,*gSpec); STFT::magnitude(*gSpec,*gMag); gNov->processFrame(*gMag,*gAlloc);
	Bela_cpuMonitoringInit(1000); return true;
}
void render(BelaContext* c, void*){
	for(unsigned int n=0;n<c->audioFrames;++n){
		float s=kAmp*sinf(2.f*(float)M_PI*gPhase); gPhase+=kFreq*gInvSr; if(gPhase>=1.f)gPhase-=1.f;
		for(unsigned int ch=0;ch<c->audioOutChannels;++ch) audioWrite(c,n,ch,s);
		gWindowBuf[gFill++]=(double)s;
		if(gFill==kWin){ for(int i=0;i<kWin;++i) gWin->data()[i]=gWindowBuf[i];
			gSTFT->processFrame(*gWin,*gSpec); STFT::magnitude(*gSpec,*gMag);
			gNv=(float)gNov->processFrame(*gMag,*gAlloc); if(gCapIdx<gCapMax) gCap[gCapIdx++]=gNv;
			for(int i=0;i<kWin-kHop;++i) gWindowBuf[i]=gWindowBuf[i+kHop]; gFill=kWin-kHop; }
	}
	if(gCapIdx>=gCapMax) Bela_requestStop();
}
void cleanup(BelaContext* c, void*){
	FILE* f=fopen(kCapturePath,"wb"); if(f){fwrite(gCap.data(),sizeof(float),gCapIdx,f);fclose(f);}
	BelaCpuData* cpu=Bela_cpuMonitoringGet();
	fprintf(stderr,"RT_NOVELTY_RESULT sr=%.0f hops=%zu last_novelty=%.4f cpu_percent=%.3f underruns=%u\n",
		c->audioSampleRate,gCapIdx,gNv,cpu?cpu->percentage:-1.f,c->underrunCount);
}
