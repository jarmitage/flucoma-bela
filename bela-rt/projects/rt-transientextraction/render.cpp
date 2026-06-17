// ml-flucoma / rt-transientextraction — FluidTransients (TransientExtraction) in render(): block-based
// LPC separation into transients + residual. Oracle: ISW=0, underruns=0; transients+residual ~= input
// (energy-conserving reconstruction) on a tone+click block.
#include <Bela.h>
#include <cmath>
#include <cstdio>
#include <vector>
#include <flucoma/data/FluidMemory.hpp>
#include <memory/static_allocator.hpp>
#include <flucoma/algorithms/public/TransientExtraction.hpp>
#include <flucoma/data/TensorTypes.hpp>
#include <flucoma/data/FluidTensor.hpp>
using namespace fluid; using namespace fluid::algorithm;
static const int kBlock=256,kOrder=20,kPad=128;
static const float kFreq=440.f,kAmp=0.5f,kSeconds=5.f;
static const char* kCapturePath="/root/Bela/projects/rt-transientextraction/capture.f32";
static foonathan::memory::static_allocator_storage<512*1024> gStorage;
static TransientExtraction* gTE=nullptr; static fluid::Allocator* gAlloc=nullptr; static RealVector *gIn=nullptr,*gTr=nullptr,*gRes=nullptr;
static float gPhase=0.f,gInvSr=0.f; static int gFill=0; static long gSamp=0; static float gReconErr=0; static double gBlockBuf[kBlock];
static std::vector<float> gCap; static size_t gCapIdx=0,gCapMax=0;
bool setup(BelaContext* c, void*){
	gInvSr=1.f/c->audioSampleRate;
	static foonathan::memory::static_allocator sa{gStorage};
	static fluid::Allocator alloc{ foonathan::memory::allocator_reference<foonathan::memory::static_allocator>(sa) }; gAlloc=&alloc;
	static TransientExtraction te(kOrder,kBlock,kPad,*gAlloc); te.init(kOrder,kBlock,kPad);
	static RealVector in(kBlock),tr(kBlock),res(kBlock); gTE=&te; gIn=&in; gTr=&tr; gRes=&res;
	gCapMax=(size_t)(c->audioSampleRate*kSeconds/kBlock)+1; gCap.assign(gCapMax,0.f);
	for(int i=0;i<kBlock;++i) gIn->data()[i]=0.0;
	gTE->process(*gIn,*gTr,*gRes,*gAlloc);
	Bela_cpuMonitoringInit(1000); return true;
}
void render(BelaContext* c, void*){
	for(unsigned int n=0;n<c->audioFrames;++n){
		float tone=kAmp*sinf(2.f*(float)M_PI*gPhase); gPhase+=kFreq*gInvSr; if(gPhase>=1.f)gPhase-=1.f;
		float click=((gSamp%4410)==0)?0.8f:0.f; gSamp++;        // periodic clicks = transients
		float s=tone+click;
		for(unsigned int ch=0;ch<c->audioOutChannels;++ch) audioWrite(c,n,ch,s);
		gBlockBuf[gFill++]=(double)s;
		if(gFill==kBlock){ for(int i=0;i<kBlock;++i) gIn->data()[i]=gBlockBuf[i];
			gTE->process(*gIn,*gTr,*gRes,*gAlloc);
			double err=0,en=0; for(int i=0;i<kBlock;++i){ double r=gTr->data()[i]+gRes->data()[i]; err+=std::fabs(r-gIn->data()[i]); en+=std::fabs(gIn->data()[i]); }
			gReconErr=(float)(err/(en+1e-9));
			if(gCapIdx<gCapMax) gCap[gCapIdx++]=gReconErr; gFill=0; }
	}
	if(gCapIdx>=gCapMax) Bela_requestStop();
}
void cleanup(BelaContext* c, void*){
	FILE* f=fopen(kCapturePath,"wb"); if(f){fwrite(gCap.data(),sizeof(float),gCapIdx,f);fclose(f);}
	BelaCpuData* cpu=Bela_cpuMonitoringGet();
	fprintf(stderr,"RT_TRANSIENTEXTRACTION_RESULT sr=%.0f blocks=%zu recon_err=%.5f cpu_percent=%.3f underruns=%u\n",
		c->audioSampleRate,gCapIdx,gReconErr,cpu?cpu->percentage:-1.f,c->underrunCount);
}
