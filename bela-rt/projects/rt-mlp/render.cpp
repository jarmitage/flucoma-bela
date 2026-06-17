// ml-flucoma / rt-mlp — FluidMLP inference in render(): an MLP init in setup(), forward (processFrame)
// a per-block feature live. Oracle: ISW=0, underruns=0; finite, deterministic output (fixed seed).
// (Training/SGD is offline/batch; the RT-relevant path is forward inference.)
#include <Bela.h>
#include <cmath>
#include <cstdio>
#include <vector>
#include <flucoma/data/FluidMemory.hpp>
#include <memory/static_allocator.hpp>
#include <flucoma/algorithms/public/MLP.hpp>
#include <flucoma/algorithms/public/SGD.hpp>
#include <flucoma/data/TensorTypes.hpp>
#include <flucoma/data/FluidTensor.hpp>
using namespace fluid; using namespace fluid::algorithm;
static const int kHop=512,kIn=2,kOut=1;
static const float kFreq=440.f,kAmp=0.5f,kSeconds=5.f;
static const char* kCapturePath="/root/Bela/projects/rt-mlp/capture.f32";
static foonathan::memory::static_allocator_storage<256*1024> gStorage;
static MLP* gMLP=nullptr; static fluid::Allocator* gAlloc=nullptr; static RealVector *gIn=nullptr,*gOut=nullptr;
static float gPhase=0.f,gInvSr=0.f; static int gN=0; static double gAcc=0; static float gY=0,gExp=0;
static std::vector<float> gCap; static size_t gCapIdx=0,gCapMax=0;
bool setup(BelaContext* c, void*){
	gInvSr=1.f/c->audioSampleRate;
	static foonathan::memory::static_allocator sa{gStorage};
	static fluid::Allocator alloc{ foonathan::memory::allocator_reference<foonathan::memory::static_allocator>(sa) }; gAlloc=&alloc;
	static MLP mlp; FluidTensor<fluid::index,1> hidden(1); hidden.data()[0]=8;
	mlp.init(kIn,kOut,hidden,3,0,0);   // 2->8->1, hiddenAct=kTanh(3), outAct=kLinear(0), seed 0
	// TRAIN (offline, in setup) to learn y = x0 + x1 on a small grid, so forward is a REAL learned
	// mapping (not a dead/untrained net). SGD is a batch op off the RT path.
	{ const int NT=16; RealMatrix tin(NT,kIn),tout(NT,kOut);
	  for(int i=0;i<NT;++i){ double a=(i%4)*0.25, b=((i/4)%4)*0.25; tin.data()[i*kIn]=a; tin.data()[i*kIn+1]=b; tout.data()[i]=a+b; }
	  SGD sgd; sgd.train(mlp,tin,tout,2000,4,0.05,0.9,0.0,0); }
	static RealVector in(kIn),out(kOut); gMLP=&mlp; gIn=&in; gOut=&out;
	gCapMax=(size_t)(c->audioSampleRate*kSeconds/kHop)+1; gCap.assign(gCapMax,0.f);
	gIn->data()[0]=0.2; gIn->data()[1]=0.3; gMLP->processFrame(*gIn,*gOut,0,gMLP->size(),*gAlloc);  // warmup
	Bela_cpuMonitoringInit(1000); return true;
}
void render(BelaContext* c, void*){
	for(unsigned int n=0;n<c->audioFrames;++n){
		float s=kAmp*sinf(2.f*(float)M_PI*gPhase); gPhase+=kFreq*gInvSr; if(gPhase>=1.f)gPhase-=1.f;
		for(unsigned int ch=0;ch<c->audioOutChannels;++ch) audioWrite(c,n,ch,s);
		gAcc+=(double)s*s;
		if(++gN==kHop){ double rms=std::sqrt(gAcc/kHop); gAcc=0; gN=0;
			gIn->data()[0]=rms; gIn->data()[1]=2.0*rms; gMLP->processFrame(*gIn,*gOut,0,gMLP->size(),*gAlloc);
			gY=(float)gOut->data()[0]; gExp=(float)(3.0*rms); if(gCapIdx<gCapMax) gCap[gCapIdx++]=gY; }
	}
	if(gCapIdx>=gCapMax) Bela_requestStop();
}
void cleanup(BelaContext* c, void*){
	FILE* f=fopen(kCapturePath,"wb"); if(f){fwrite(gCap.data(),sizeof(float),gCapIdx,f);fclose(f);}
	BelaCpuData* cpu=Bela_cpuMonitoringGet();
	fprintf(stderr,"RT_MLP_RESULT sr=%.0f hops=%zu y=%.4f expected=%.4f cpu_percent=%.3f underruns=%u\n",
		c->audioSampleRate,gCapIdx,gY,gExp,cpu?cpu->percentage:-1.f,c->underrunCount);
}
