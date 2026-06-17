// ml-flucoma / rt-ampfeature — FluidAmpFeature (Envelope) in a real Bela render(). Envelope::
// processSample runs PER SAMPLE (no allocation -> naturally RT-safe), returning a (fast-slow) dB
// transient value. RT template: static_allocator (for init) + warmup + -O2 distcc, -p 128.
// Oracle: ISW=0, underruns=0; capture the per-hop envelope (finite, responsive). Transient
// correctness (onset>>steady) is proven in the standalone ampfeature.cpp.
#include <Bela.h>
#include <cmath>
#include <cstdio>
#include <vector>
#include <flucoma/data/FluidMemory.hpp>
#include <memory/static_allocator.hpp>
#include <flucoma/algorithms/public/Envelope.hpp>
using namespace fluid; using namespace fluid::algorithm;
static const int kHop=512;
static const double kFloor=-144.0, kHiPass=85.0;
static const float kFreq=440.f,kAmp=0.5f,kSeconds=5.f;
static const char* kCapturePath="/root/Bela/projects/rt-ampfeature/capture.f32";
static foonathan::memory::static_allocator_storage<256*1024> gStorage;
static Envelope* gEnv=nullptr; static fluid::Allocator* gAlloc=nullptr;
static float gPhase=0.f,gInvSr=0.f; static int gN=0; static double gLastV=0;
static std::vector<float> gCap; static size_t gCapIdx=0,gCapMax=0;
bool setup(BelaContext* c, void*){
	gInvSr=1.f/c->audioSampleRate;
	static foonathan::memory::static_allocator sa{gStorage};
	static fluid::Allocator alloc{ foonathan::memory::allocator_reference<foonathan::memory::static_allocator>(sa) };
	gAlloc=&alloc;
	static Envelope env; env.init(kFloor,kHiPass);
	gEnv=&env;
	gCapMax=(size_t)(c->audioSampleRate*kSeconds/kHop)+1; gCap.assign(gCapMax,0.f);
	gEnv->processSample(0.0,kFloor,10,2205,10,2205,kHiPass);   // warmup
	Bela_cpuMonitoringInit(1000); return true;
}
void render(BelaContext* c, void*){
	for(unsigned int n=0;n<c->audioFrames;++n){
		float s=kAmp*sinf(2.f*(float)M_PI*gPhase); gPhase+=kFreq*gInvSr; if(gPhase>=1.f)gPhase-=1.f;
		for(unsigned int ch=0;ch<c->audioOutChannels;++ch) audioWrite(c,n,ch,s);
		gLastV=gEnv->processSample((double)s,kFloor,10,2205,10,2205,kHiPass);   // per-sample, RT-safe
		if(++gN==kHop){ gN=0; if(gCapIdx<gCapMax) gCap[gCapIdx++]=(float)gLastV; }
	}
	if(gCapIdx>=gCapMax) Bela_requestStop();
}
void cleanup(BelaContext* c, void*){
	FILE* f=fopen(kCapturePath,"wb"); if(f){fwrite(gCap.data(),sizeof(float),gCapIdx,f);fclose(f);}
	BelaCpuData* cpu=Bela_cpuMonitoringGet();
	fprintf(stderr,"RT_AMP_RESULT sr=%.0f hops=%zu last_env=%.3f cpu_percent=%.3f underruns=%u\n",
		c->audioSampleRate,gCapIdx,gLastV,cpu?cpu->percentage:-1.f,c->underrunCount);
}
