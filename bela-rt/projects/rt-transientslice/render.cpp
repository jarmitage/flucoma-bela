// ml-flucoma / rt-transientslice — FluidTransientSlice (TransientSegmentation) in render(): block LPC
// transient slicer. tone+periodic clicks; triggers fire on the clicks. Oracle: ISW=0, underruns=0;
// >=1 trigger. (Inherits the heavy LPC -> high CPU, like TransientExtraction.)
#include <Bela.h>
#include <cmath>
#include <cstdio>
#include <vector>
#include <flucoma/data/FluidMemory.hpp>
#include <memory/static_allocator.hpp>
#include <flucoma/algorithms/public/TransientSegmentation.hpp>
#include <flucoma/data/TensorTypes.hpp>
#include <flucoma/data/FluidTensor.hpp>
using namespace fluid; using namespace fluid::algorithm;
static const int kBlock=256,kOrder=20,kPad=128;
static const float kFreq=440.f,kAmp=0.4f,kSeconds=5.f;
static const char* kCapturePath="/root/Bela/projects/rt-transientslice/capture.f32";
static foonathan::memory::static_allocator_storage<512*1024> gStorage;
static TransientSegmentation* gTS=nullptr; static fluid::Allocator* gAlloc=nullptr; static RealVector *gIn=nullptr,*gOut=nullptr;
static float gPhase=0.f,gInvSr=0.f; static int gFill=0; static long gSamp=0; static int gTrig=0; static double gBlockBuf[kBlock];
static std::vector<float> gCap; static size_t gCapIdx=0,gCapMax=0;
bool setup(BelaContext* c, void*){
	gInvSr=1.f/c->audioSampleRate;
	static foonathan::memory::static_allocator sa{gStorage};
	static fluid::Allocator alloc{ foonathan::memory::allocator_reference<foonathan::memory::static_allocator>(sa) }; gAlloc=&alloc;
	static TransientSegmentation ts(kOrder,kBlock,kPad,*gAlloc); ts.init(kOrder,kBlock,kPad);
	ts.setDetectionParameters(1.0,3.0,1.5,kPad,5,10);
	static RealVector in(kBlock),out(kBlock); gTS=&ts; gIn=&in; gOut=&out;
	gCapMax=(size_t)(c->audioSampleRate*kSeconds/kBlock)+1; gCap.assign(gCapMax,0.f);
	for(int i=0;i<kBlock;++i) gIn->data()[i]=0.0;
	gTS->process(*gIn,*gOut,*gAlloc);
	Bela_cpuMonitoringInit(1000); return true;
}
void render(BelaContext* c, void*){
	for(unsigned int n=0;n<c->audioFrames;++n){
		float tone=kAmp*sinf(2.f*(float)M_PI*gPhase); gPhase+=kFreq*gInvSr; if(gPhase>=1.f)gPhase-=1.f;
		float click=((gSamp%6000)==0)?0.9f:0.f; gSamp++;
		float s=tone+click;
		for(unsigned int ch=0;ch<c->audioOutChannels;++ch) audioWrite(c,n,ch,s);
		gBlockBuf[gFill++]=(double)s;
		if(gFill==kBlock){ for(int i=0;i<kBlock;++i) gIn->data()[i]=gBlockBuf[i];
			gTS->process(*gIn,*gOut,*gAlloc);
			double sum=0; for(int i=0;i<kBlock;++i) sum+=gOut->data()[i]; if(sum>0.5) gTrig++;
			if(gCapIdx<gCapMax) gCap[gCapIdx++]=(float)sum; gFill=0; }
	}
	if(gCapIdx>=gCapMax) Bela_requestStop();
}
void cleanup(BelaContext* c, void*){
	FILE* f=fopen(kCapturePath,"wb"); if(f){fwrite(gCap.data(),sizeof(float),gCapIdx,f);fclose(f);}
	BelaCpuData* cpu=Bela_cpuMonitoringGet();
	fprintf(stderr,"RT_TRANSIENTSLICE_RESULT sr=%.0f blocks=%zu trigger_blocks=%d cpu_percent=%.3f underruns=%u\n",
		c->audioSampleRate,gCapIdx,gTrig,cpu?cpu->percentage:-1.f,c->underrunCount);
}
