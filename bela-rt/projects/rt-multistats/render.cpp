// ml-flucoma / rt-multistats — FluidMultiStats (Stats) in render(): stats over a sliding buffer of
// the last N per-hop RMS values. Oracle: ISW=0, underruns=0; steady tone -> mean ~ steady RMS.
#include <Bela.h>
#include <cmath>
#include <cstdio>
#include <vector>
#include <flucoma/data/FluidMemory.hpp>
#include <memory/static_allocator.hpp>
#include <flucoma/data/TensorTypes.hpp>
#include <flucoma/data/FluidTensor.hpp>
#include <flucoma/algorithms/public/MultiStats.hpp>
using namespace fluid; using namespace fluid::algorithm;
static const int kHop=512,kBuf=20,kStats=7;
static const float kFreq=440.f,kAmp=0.5f,kSeconds=5.f;
static const char* kCapturePath="/root/Bela/projects/rt-multistats/capture.f32";
static foonathan::memory::static_allocator_storage<128*1024> gStorage;
static MultiStats* gMS=nullptr; static RealMatrix *gIn=nullptr,*gOut=nullptr;
static float gPhase=0.f,gInvSr=0.f; static int gN=0,gFilled=0; static double gAcc=0; static float gMeanV=0;
static double gRing[kBuf]; static int gHead=0;
static std::vector<float> gCap; static size_t gCapIdx=0,gCapMax=0;
bool setup(BelaContext* c, void*){
	gInvSr=1.f/c->audioSampleRate;
	static foonathan::memory::static_allocator sa{gStorage};
	static fluid::Allocator alloc{ foonathan::memory::allocator_reference<foonathan::memory::static_allocator>(sa) };
	static MultiStats ms; ms.init(0,0.0,50.0,100.0);
	static RealMatrix in(1,kBuf),out(1,kStats);
	gMS=&ms; gIn=&in; gOut=&out;
	gCapMax=(size_t)(c->audioSampleRate*kSeconds/kHop)+1; gCap.assign(gCapMax,0.f);
	for(int i=0;i<kBuf;++i){ gRing[i]=0; gIn->data()[i]=0; } gMS->process(*gIn,*gOut,-1);   // warmup
	Bela_cpuMonitoringInit(1000); return true;
}
void render(BelaContext* c, void*){
	for(unsigned int n=0;n<c->audioFrames;++n){
		float s=kAmp*sinf(2.f*(float)M_PI*gPhase); gPhase+=kFreq*gInvSr; if(gPhase>=1.f)gPhase-=1.f;
		for(unsigned int ch=0;ch<c->audioOutChannels;++ch) audioWrite(c,n,ch,s);
		gAcc+=(double)s*s;
		if(++gN==kHop){ double rms=std::sqrt(gAcc/kHop); gAcc=0; gN=0;
			gRing[gHead]=rms; gHead=(gHead+1)%kBuf; if(gFilled<kBuf) gFilled++;
			for(int i=0;i<kBuf;++i) gIn->data()[i]=gRing[i];
			gMS->process(*gIn,*gOut,-1); gMeanV=(float)gOut->data()[0];
			if(gCapIdx<gCapMax) gCap[gCapIdx++]=gMeanV; }
	}
	if(gCapIdx>=gCapMax) Bela_requestStop();
}
void cleanup(BelaContext* c, void*){
	FILE* f=fopen(kCapturePath,"wb"); if(f){fwrite(gCap.data(),sizeof(float),gCapIdx,f);fclose(f);}
	BelaCpuData* cpu=Bela_cpuMonitoringGet();
	fprintf(stderr,"RT_MULTISTATS_RESULT sr=%.0f hops=%zu mean=%.4f cpu_percent=%.3f underruns=%u\n",
		c->audioSampleRate,gCapIdx,gMeanV,cpu?cpu->percentage:-1.f,c->underrunCount);
}
