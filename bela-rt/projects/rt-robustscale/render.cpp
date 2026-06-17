// ml-flucoma / rt-robustscale — FluidNormalize in a real Bela render() (data/ML RT framing): FIT the
// normalizer in setup() on a known range, then TRANSFORM a per-block feature (block RMS) to [0,1]
// in render(). Light TU. Oracle: ISW=0, underruns=0; the 0.5-amp sine's steady RMS (~0.354) maps
// to a stable in-[0,1] value. (Mapping correctness proven in standalone normalization.cpp.)
#include <Bela.h>
#include <cmath>
#include <cstdio>
#include <vector>
#include <flucoma/data/FluidMemory.hpp>
#include <memory/static_allocator.hpp>
#include <flucoma/algorithms/public/RobustScaling.hpp>
#include <flucoma/data/TensorTypes.hpp>
#include <flucoma/data/FluidTensor.hpp>
using namespace fluid; using namespace fluid::algorithm;
static const int kHop=512;
static const float kFreq=440.f,kAmp=0.5f,kSeconds=5.f;
static const char* kCapturePath="/root/Bela/projects/rt-robustscale/capture.f32";
static foonathan::memory::static_allocator_storage<128*1024> gStorage;
static RobustScaling* gRob=nullptr;
static RealVector *gIn=nullptr,*gOut=nullptr;
static float gPhase=0.f,gInvSr=0.f; static int gN=0; static double gAcc=0; static float gLastOut=0;
static std::vector<float> gCap; static size_t gCapIdx=0,gCapMax=0;
bool setup(BelaContext* c, void*){
	gInvSr=1.f/c->audioSampleRate;
	static foonathan::memory::static_allocator sa{gStorage};
	static fluid::Allocator alloc{ foonathan::memory::allocator_reference<foonathan::memory::static_allocator>(sa) };
	// fit a 1-D normalizer on a known range [0,1] -> a feature in [0,1] maps to [0,1]
	static RealMatrix fit(5,1); for(int i=0;i<5;++i) fit.data()[i]=(double)i*0.25;
	static RobustScaling rob; rob.init(25.0,75.0,fit);
	static RealVector in(1),out(1);
	gRob=&rob; gIn=&in; gOut=&out;
	gCapMax=(size_t)(c->audioSampleRate*kSeconds/kHop)+1; gCap.assign(gCapMax,0.f);
	Bela_cpuMonitoringInit(1000); return true;
}
void render(BelaContext* c, void*){
	for(unsigned int n=0;n<c->audioFrames;++n){
		float s=kAmp*sinf(2.f*(float)M_PI*gPhase); gPhase+=kFreq*gInvSr; if(gPhase>=1.f)gPhase-=1.f;
		for(unsigned int ch=0;ch<c->audioOutChannels;++ch) audioWrite(c,n,ch,s);
		gAcc+=(double)s*s;
		if(++gN==kHop){
			double rms=std::sqrt(gAcc/kHop); gAcc=0; gN=0;
			gIn->data()[0]=rms; gRob->processFrame(*gIn,*gOut,false);   // transform per block
			gLastOut=(float)gOut->data()[0];
			if(gCapIdx<gCapMax) gCap[gCapIdx++]=gLastOut;
		}
	}
	if(gCapIdx>=gCapMax) Bela_requestStop();
}
void cleanup(BelaContext* c, void*){
	FILE* f=fopen(kCapturePath,"wb"); if(f){fwrite(gCap.data(),sizeof(float),gCapIdx,f);fclose(f);}
	BelaCpuData* cpu=Bela_cpuMonitoringGet();
	fprintf(stderr,"RT_ROBUST_RESULT sr=%.0f hops=%zu last_rob=%.4f cpu_percent=%.3f underruns=%u\n",
		c->audioSampleRate,gCapIdx,gLastOut,cpu?cpu->percentage:-1.f,c->underrunCount);
}
