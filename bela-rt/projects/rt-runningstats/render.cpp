// ml-flucoma / rt-runningstats — FluidRunningStats in render(): per-hop RMS -> sliding mean/std.
// Oracle: ISW=0, underruns=0; steady tone -> running mean ~ steady RMS, std ~ 0.
#include <Bela.h>
#include <cmath>
#include <cstdio>
#include <vector>
#include <flucoma/data/FluidMemory.hpp>
#include <memory/static_allocator.hpp>
#include <flucoma/algorithms/public/RunningStats.hpp>
#include <flucoma/data/TensorTypes.hpp>
using namespace fluid; using namespace fluid::algorithm;
static const int kHop=512;
static const float kFreq=440.f,kAmp=0.5f,kSeconds=5.f;
static const char* kCapturePath="/root/Bela/projects/rt-runningstats/capture.f32";
static foonathan::memory::static_allocator_storage<128*1024> gStorage;
static RunningStats* gRS=nullptr; static RealVector *gIn=nullptr,*gMean=nullptr,*gStd=nullptr;
static float gPhase=0.f,gInvSr=0.f; static int gN=0; static double gAcc=0; static float gMeanV=0,gStdV=0;
static std::vector<float> gCap; static size_t gCapIdx=0,gCapMax=0;
bool setup(BelaContext* c, void*){
	gInvSr=1.f/c->audioSampleRate;
	static foonathan::memory::static_allocator sa{gStorage};
	static fluid::Allocator alloc{ foonathan::memory::allocator_reference<foonathan::memory::static_allocator>(sa) };
	static RunningStats rs; rs.init(20,1);   // 20-frame history, 1-D
	static RealVector in(1),mean(1),sd(1);
	gRS=&rs; gIn=&in; gMean=&mean; gStd=&sd;
	gCapMax=(size_t)(c->audioSampleRate*kSeconds/kHop)+1; gCap.assign(gCapMax,0.f);
	gIn->data()[0]=0; { RealVectorView iv(*gIn),mv(*gMean),sv(*gStd); gRS->process(iv,mv,sv); }   // warmup
	Bela_cpuMonitoringInit(1000); return true;
}
void render(BelaContext* c, void*){
	for(unsigned int n=0;n<c->audioFrames;++n){
		float s=kAmp*sinf(2.f*(float)M_PI*gPhase); gPhase+=kFreq*gInvSr; if(gPhase>=1.f)gPhase-=1.f;
		for(unsigned int ch=0;ch<c->audioOutChannels;++ch) audioWrite(c,n,ch,s);
		gAcc+=(double)s*s;
		if(++gN==kHop){ double rms=std::sqrt(gAcc/kHop); gAcc=0; gN=0;
			gIn->data()[0]=rms; { RealVectorView iv(*gIn),mv(*gMean),sv(*gStd); gRS->process(iv,mv,sv); }
			gMeanV=(float)gMean->data()[0]; gStdV=(float)gStd->data()[0];
			if(gCapIdx<gCapMax) gCap[gCapIdx++]=gMeanV; }
	}
	if(gCapIdx>=gCapMax) Bela_requestStop();
}
void cleanup(BelaContext* c, void*){
	FILE* f=fopen(kCapturePath,"wb"); if(f){fwrite(gCap.data(),sizeof(float),gCapIdx,f);fclose(f);}
	BelaCpuData* cpu=Bela_cpuMonitoringGet();
	fprintf(stderr,"RT_RUNNINGSTATS_RESULT sr=%.0f hops=%zu mean=%.4f std=%.5f cpu_percent=%.3f underruns=%u\n",
		c->audioSampleRate,gCapIdx,gMeanV,gStdV,cpu?cpu->percentage:-1.f,c->underrunCount);
}
