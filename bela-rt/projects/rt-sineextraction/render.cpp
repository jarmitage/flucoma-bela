// ml-flucoma / rt-sineextraction — FluidSines (SineExtraction) in render(): STFT->complex spec ->
// [sines, residual] per hop. Oracle: ISW=0, underruns=0; sines+residual partition the input energy.
#include <Bela.h>
#include <cmath>
#include <cstdio>
#include <complex>
#include <vector>
#include <flucoma/data/FluidMemory.hpp>
#include <memory/static_allocator.hpp>
#include <flucoma/algorithms/public/STFT.hpp>
#include <flucoma/algorithms/public/SineExtraction.hpp>
#include <flucoma/data/TensorTypes.hpp>
#include <flucoma/data/FluidTensor.hpp>
using namespace fluid; using namespace fluid::algorithm;
static const int kWin=1024,kFFT=1024,kHop=512,kBins=kFFT/2+1;
static const float kFreq=440.f,kAmp=0.5f,kSeconds=5.f;
static const char* kCapturePath="/root/Bela/projects/rt-sineextraction/capture.f32";
static foonathan::memory::static_allocator_storage<1024*1024> gStorage;
static STFT* gSTFT=nullptr; static SineExtraction* gSE=nullptr; static fluid::Allocator* gAlloc=nullptr;
static FluidTensor<std::complex<double>,1>* gSpec=nullptr; static FluidTensor<std::complex<double>,2>* gOut=nullptr; static RealVector* gWin=nullptr;
static float gPhase=0.f,gInvSr=0.f; static int gFill=0; static float gPart=0; static double gWindowBuf[kWin];
static std::vector<float> gCap; static size_t gCapIdx=0,gCapMax=0;
bool setup(BelaContext* c, void*){
	gInvSr=1.f/c->audioSampleRate;
	static foonathan::memory::static_allocator sa{gStorage};
	static fluid::Allocator alloc{ foonathan::memory::allocator_reference<foonathan::memory::static_allocator>(sa) }; gAlloc=&alloc;
	static STFT stft(kWin,kFFT,kHop); static SineExtraction se(kFFT,*gAlloc); se.init(kWin,kFFT,kFFT,*gAlloc);
	static FluidTensor<std::complex<double>,1> spec(kBins); static FluidTensor<std::complex<double>,2> out(kBins,2); static RealVector win(kWin);
	gSTFT=&stft; gSE=&se; gSpec=&spec; gOut=&out; gWin=&win;
	gCapMax=(size_t)(c->audioSampleRate*kSeconds/kHop)+1; gCap.assign(gCapMax,0.f);
	for(int i=0;i<kWin;++i) gWin->data()[i]=0.0;
	gSTFT->processFrame(*gWin,*gSpec); { ComplexMatrixView ov(*gOut); gSE->processFrame(*gSpec,ov,c->audioSampleRate,-40.0,1,-40.0,-20.0,0,0,0,0,76,*gAlloc); }
	Bela_cpuMonitoringInit(1000); return true;
}
void render(BelaContext* c, void*){
	for(unsigned int n=0;n<c->audioFrames;++n){
		float s=kAmp*sinf(2.f*(float)M_PI*gPhase); gPhase+=kFreq*gInvSr; if(gPhase>=1.f)gPhase-=1.f;
		for(unsigned int ch=0;ch<c->audioOutChannels;++ch) audioWrite(c,n,ch,s);
		gWindowBuf[gFill++]=(double)s;
		if(gFill==kWin){ for(int i=0;i<kWin;++i) gWin->data()[i]=gWindowBuf[i];
			gSTFT->processFrame(*gWin,*gSpec);
			{ ComplexMatrixView ov(*gOut); gSE->processFrame(*gSpec,ov,c->audioSampleRate,-40.0,1,-40.0,-20.0,0,0,0,0,76,*gAlloc); }
			double si=0,re=0,inp=0; for(int b=0;b<kBins;++b){ si+=std::abs(gOut->data()[b*2+0]); re+=std::abs(gOut->data()[b*2+1]); inp+=std::abs(gSpec->data()[b]); }
			gPart=(float)((si+re)/(inp+1e-9));
			if(gCapIdx<gCapMax) gCap[gCapIdx++]=gPart;
			for(int i=0;i<kWin-kHop;++i) gWindowBuf[i]=gWindowBuf[i+kHop]; gFill=kWin-kHop; }
	}
	if(gCapIdx>=gCapMax) Bela_requestStop();
}
void cleanup(BelaContext* c, void*){
	FILE* f=fopen(kCapturePath,"wb"); if(f){fwrite(gCap.data(),sizeof(float),gCapIdx,f);fclose(f);}
	BelaCpuData* cpu=Bela_cpuMonitoringGet();
	fprintf(stderr,"RT_SINEEXTRACTION_RESULT sr=%.0f hops=%zu sines_resid_partition=%.3f cpu_percent=%.3f underruns=%u\n",
		c->audioSampleRate,gCapIdx,gPart,cpu?cpu->percentage:-1.f,c->underrunCount);
}
