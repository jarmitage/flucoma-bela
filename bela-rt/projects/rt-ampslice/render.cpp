// ml-flucoma / rt-ampslice — FluidAmpSlice (EnvelopeSegmentation) in render(): per-sample amplitude
// slicer. silence->tone; a slice trigger fires at the onset. Oracle: ISW=0, underruns=0; >=1 trigger.
#include <Bela.h>
#include <cmath>
#include <cstdio>
#include <vector>
#include <flucoma/data/FluidMemory.hpp>
#include <memory/static_allocator.hpp>
#include <flucoma/algorithms/public/EnvelopeSegmentation.hpp>
using namespace fluid; using namespace fluid::algorithm;
static const int kHop=512;
static const float kFreq=440.f,kAmp=0.5f,kSeconds=5.f;
static const char* kCapturePath="/root/Bela/projects/rt-ampslice/capture.f32";
static foonathan::memory::static_allocator_storage<128*1024> gStorage;
static EnvelopeSegmentation* gS=nullptr;
static float gPhase=0.f,gInvSr=0.f; static long gSamp=0,gOnset=0,gOff=0; static int gN=0,gTrig=0; static float gLast=0;
static std::vector<float> gCap; static size_t gCapIdx=0,gCapMax=0;
bool setup(BelaContext* c, void*){
	gInvSr=1.f/c->audioSampleRate; gOnset=(long)(c->audioSampleRate*1.5); gOff=(long)(c->audioSampleRate*3.5);
	static foonathan::memory::static_allocator sa{gStorage};
	static fluid::Allocator alloc{ foonathan::memory::allocator_reference<foonathan::memory::static_allocator>(sa) };
	static EnvelopeSegmentation s; s.init(-144.0,85.0);
	gS=&s;
	gCapMax=(size_t)(c->audioSampleRate*kSeconds/kHop)+1; gCap.assign(gCapMax,0.f);
	s.processSample(0.0,-30.0,-40.0,-144.0,10,2205,10,2205,85.0,0);   // warmup
	Bela_cpuMonitoringInit(1000); return true;
}
void render(BelaContext* c, void*){
	for(unsigned int n=0;n<c->audioFrames;++n){
		float tone=kAmp*sinf(2.f*(float)M_PI*gPhase); gPhase+=kFreq*gInvSr; if(gPhase>=1.f)gPhase-=1.f;
		float s=(gSamp>=gOnset && gSamp<gOff)?tone:0.f; gSamp++;
		for(unsigned int ch=0;ch<c->audioOutChannels;++ch) audioWrite(c,n,ch,s);
		double trig=gS->processSample((double)s,-50.0,-60.0,-144.0,5,441,5,441,85.0,441);
		if(trig>0.5) gTrig++; gLast=(float)trig;
		if(++gN==kHop){ gN=0; if(gCapIdx<gCapMax) gCap[gCapIdx++]=gLast; }
	}
	if(gCapIdx>=gCapMax) Bela_requestStop();
}
void cleanup(BelaContext* c, void*){
	FILE* f=fopen(kCapturePath,"wb"); if(f){fwrite(gCap.data(),sizeof(float),gCapIdx,f);fclose(f);}
	BelaCpuData* cpu=Bela_cpuMonitoringGet();
	fprintf(stderr,"RT_AMPSLICE_RESULT sr=%.0f hops=%zu triggers=%d cpu_percent=%.3f underruns=%u\n",
		c->audioSampleRate,gCapIdx,gTrig,cpu?cpu->percentage:-1.f,c->underrunCount);
}
