// ml-flucoma / rt-pca — FluidPCA in render(): fit bases in setup() on a known dataset, project a
// per-block 2-D feature to 1 PC live. Oracle: ISW=0, underruns=0; finite projection.
#include <Bela.h>
#include <cmath>
#include <cstdio>
#include <vector>
#include <flucoma/data/FluidMemory.hpp>
#include <memory/static_allocator.hpp>
#include <flucoma/algorithms/util/AlgorithmUtils.hpp>
#include <flucoma/algorithms/util/FluidEigenMappings.hpp>
#include <flucoma/algorithms/public/PCA.hpp>
#include <flucoma/data/TensorTypes.hpp>
#include <flucoma/data/FluidTensor.hpp>
using namespace fluid; using namespace fluid::algorithm;
static const int kHop=512,kD=2;
static const float kFreq=440.f,kAmp=0.5f,kSeconds=5.f;
static const char* kCapturePath="/root/Bela/projects/rt-pca/capture.f32";
static foonathan::memory::static_allocator_storage<256*1024> gStorage;
static PCA* gPCA=nullptr; static RealVector *gIn=nullptr,*gOut=nullptr;
static float gPhase=0.f,gInvSr=0.f; static int gN=0; static double gAcc=0; static float gProj=0;
static std::vector<float> gCap; static size_t gCapIdx=0,gCapMax=0;
bool setup(BelaContext* c, void*){
	gInvSr=1.f/c->audioSampleRate;
	static foonathan::memory::static_allocator sa{gStorage};
	static fluid::Allocator alloc{ foonathan::memory::allocator_reference<foonathan::memory::static_allocator>(sa) };
	static RealMatrix data(5,kD); double v[5][2]={{1,2},{2,4},{3,5},{4,9},{5,10}};
	for(int r=0;r<5;++r){ data.data()[r*kD]=v[r][0]; data.data()[r*kD+1]=v[r][1]; }
	static PCA pca; pca.init(data);
	static RealVector in(kD),out(1); gPCA=&pca; gIn=&in; gOut=&out;
	gCapMax=(size_t)(c->audioSampleRate*kSeconds/kHop)+1; gCap.assign(gCapMax,0.f);
	gIn->data()[0]=0; gIn->data()[1]=0; gPCA->processFrame(*gIn,*gOut,1,false);  // warmup
	Bela_cpuMonitoringInit(1000); return true;
}
void render(BelaContext* c, void*){
	for(unsigned int n=0;n<c->audioFrames;++n){
		float s=kAmp*sinf(2.f*(float)M_PI*gPhase); gPhase+=kFreq*gInvSr; if(gPhase>=1.f)gPhase-=1.f;
		for(unsigned int ch=0;ch<c->audioOutChannels;++ch) audioWrite(c,n,ch,s);
		gAcc+=(double)s*s;
		if(++gN==kHop){ double rms=std::sqrt(gAcc/kHop); gAcc=0; gN=0;
			gIn->data()[0]=rms; gIn->data()[1]=2.0*rms; gPCA->processFrame(*gIn,*gOut,1,false);
			gProj=(float)gOut->data()[0]; if(gCapIdx<gCapMax) gCap[gCapIdx++]=gProj; }
	}
	if(gCapIdx>=gCapMax) Bela_requestStop();
}
void cleanup(BelaContext* c, void*){
	FILE* f=fopen(kCapturePath,"wb"); if(f){fwrite(gCap.data(),sizeof(float),gCapIdx,f);fclose(f);}
	BelaCpuData* cpu=Bela_cpuMonitoringGet();
	fprintf(stderr,"RT_PCA_RESULT sr=%.0f hops=%zu proj=%.4f cpu_percent=%.3f underruns=%u\n",
		c->audioSampleRate,gCapIdx,gProj,cpu?cpu->percentage:-1.f,c->underrunCount);
}
