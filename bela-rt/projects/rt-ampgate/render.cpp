// ml-flucoma / rt-ampgate — FluidAmpGate (EnvelopeGate) in render(): per-sample amplitude gate.
// silence->tone signal; gate should rise when the tone starts. Oracle: ISW=0, underruns=0; gate
// high-fraction > 0 (it opened on the tone).
#include <Bela.h>
#include <cmath>
#include <cstdio>
#include <vector>
#include <flucoma/data/FluidMemory.hpp>
#include <memory/static_allocator.hpp>
#include <flucoma/algorithms/public/EnvelopeGate.hpp>
using namespace fluid; using namespace fluid::algorithm;
static const int kHop=512;
static const float kFreq=440.f,kAmp=0.5f,kSeconds=5.f;
static const char* kCapturePath="/root/Bela/projects/rt-ampgate/capture.f32";
static foonathan::memory::static_allocator_storage<128*1024> gStorage;
static EnvelopeGate* gG=nullptr;
static float gPhase=0.f,gInvSr=0.f; static long gSamp=0; static long gOnset=0; static int gN=0; static double gGateSum=0; static float gLastGate=0;
static std::vector<float> gCap; static size_t gCapIdx=0,gCapMax=0;
bool setup(BelaContext* c, void*){
	gInvSr=1.f/c->audioSampleRate; gOnset=(long)c->audioSampleRate;   // tone starts at 1.0 s
	static foonathan::memory::static_allocator sa{gStorage};
	static fluid::Allocator alloc{ foonathan::memory::allocator_reference<foonathan::memory::static_allocator>(sa) };
	static EnvelopeGate g(1024,alloc); g.init(-30.0,-40.0,85.0,1,1,1,1);
	gG=&g;
	gCapMax=(size_t)(c->audioSampleRate*kSeconds/kHop)+1; gCap.assign(gCapMax,0.f);
	g.processSample(0.0,-30.0,-40.0,10,10,85.0,44,44);   // warmup
	Bela_cpuMonitoringInit(1000); return true;
}
void render(BelaContext* c, void*){
	for(unsigned int n=0;n<c->audioFrames;++n){
		float tone=kAmp*sinf(2.f*(float)M_PI*gPhase); gPhase+=kFreq*gInvSr; if(gPhase>=1.f)gPhase-=1.f;
		float s = (gSamp++ < gOnset) ? 0.f : tone;
		for(unsigned int ch=0;ch<c->audioOutChannels;++ch) audioWrite(c,n,ch,s);
		double gate=gG->processSample((double)s,-30.0,-40.0,10,10,85.0,44,44);
		gGateSum+=gate; gLastGate=(float)gate;
		if(++gN==kHop){ gN=0; if(gCapIdx<gCapMax) gCap[gCapIdx++]=gLastGate; }
	}
	if(gCapIdx>=gCapMax) Bela_requestStop();
}
void cleanup(BelaContext* c, void*){
	FILE* f=fopen(kCapturePath,"wb"); if(f){fwrite(gCap.data(),sizeof(float),gCapIdx,f);fclose(f);}
	BelaCpuData* cpu=Bela_cpuMonitoringGet();
	fprintf(stderr,"RT_AMPGATE_RESULT sr=%.0f hops=%zu gate_high_frac=%.3f cpu_percent=%.3f underruns=%u\n",
		c->audioSampleRate,gCapIdx, gGateSum/(double)(c->audioSampleRate*kSeconds), cpu?cpu->percentage:-1.f,c->underrunCount);
}
