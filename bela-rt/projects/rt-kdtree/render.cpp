// ml-flucoma / rt-kdtree — FluidKMeans in a real Bela render() (data/ML RT framing): TRAIN clusters
// in setup() on a known 2-group dataset, then VQ (classify) a per-block 2-D feature in render().
// Heavy TU -> distcc. Oracle: ISW=0, underruns=0; a per-block feature near the high cluster
// classifies to that cluster id (stable). (Cluster correctness proven in standalone kmeans.cpp.)
#include <Bela.h>
#include <cmath>
#include <cstdio>
#include <vector>
#include <string>
#include <flucoma/data/FluidMemory.hpp>
#include <memory/static_allocator.hpp>
#include <flucoma/algorithms/public/KDTree.hpp>
#include <flucoma/data/FluidDataSet.hpp>
#include <flucoma/data/TensorTypes.hpp>
using namespace fluid; using namespace fluid::algorithm;
static const int kHop=512, kD=2;
static const float kFreq=440.f,kAmp=0.5f,kSeconds=5.f;
static const char* kCapturePath="/root/Bela/projects/rt-kdtree/capture.f32";
static foonathan::memory::static_allocator_storage<256*1024> gStorage;
static KDTree* gKD=nullptr; static fluid::Allocator* gAlloc=nullptr; static RealVector* gFeat=nullptr;
static float gPhase=0.f,gInvSr=0.f; static int gN=0; static double gAcc=0; static int gLastCl=-1;
static std::vector<float> gCap; static size_t gCapIdx=0,gCapMax=0;
bool setup(BelaContext* c, void*){
	gInvSr=1.f/c->audioSampleRate;
	static foonathan::memory::static_allocator sa{gStorage};
	static fluid::Allocator alloc{ foonathan::memory::allocator_reference<foonathan::memory::static_allocator>(sa) };
	gAlloc=&alloc;
	static FluidDataSet<std::string,double,1> ds(kD);
	double pts[6][2]={{0,0},{1,0},{0,1},{10,10},{11,10},{10,11}};
	for(int i=0;i<6;++i){ RealVector p(kD); p.data()[0]=pts[i][0]; p.data()[1]=pts[i][1]; ds.add("p"+std::to_string(i),p); }
	static KDTree kd(ds);
	static RealVector feat(kD);
	gKD=&kd; gFeat=&feat;
	gCapMax=(size_t)(c->audioSampleRate*kSeconds/kHop)+1; gCap.assign(gCapMax,0.f);
	gFeat->data()[0]=0; gFeat->data()[1]=0; gKD->kNearest(*gFeat,1,0,*gAlloc);   // warmup
	Bela_cpuMonitoringInit(1000); return true;
}
void render(BelaContext* c, void*){
	for(unsigned int n=0;n<c->audioFrames;++n){
		float s=kAmp*sinf(2.f*(float)M_PI*gPhase); gPhase+=kFreq*gInvSr; if(gPhase>=1.f)gPhase-=1.f;
		for(unsigned int ch=0;ch<c->audioOutChannels;++ch) audioWrite(c,n,ch,s);
		gAcc+=(double)s*s;
		if(++gN==kHop){
			double rms=std::sqrt(gAcc/kHop); gAcc=0; gN=0;
			// per-block 2-D feature scaled into the HIGH cluster's neighbourhood (~10,10)
			gFeat->data()[0]=10.0+rms; gFeat->data()[1]=10.0+rms;
			{ auto r=gKD->kNearest(*gFeat,1,0,*gAlloc); const std::string* id=r.second[0]; gLastCl=id?(int)((*id)[1]-'0'):-1; }  // nearest-neighbour id per block
			if(gCapIdx<gCapMax) gCap[gCapIdx++]=(float)gLastCl;
		}
	}
	if(gCapIdx>=gCapMax) Bela_requestStop();
}
void cleanup(BelaContext* c, void*){
	FILE* f=fopen(kCapturePath,"wb"); if(f){fwrite(gCap.data(),sizeof(float),gCapIdx,f);fclose(f);}
	BelaCpuData* cpu=Bela_cpuMonitoringGet();
	fprintf(stderr,"RT_KDTREE_RESULT sr=%.0f hops=%zu nn_id=%d cpu_percent=%.3f underruns=%u\n",
		c->audioSampleRate,gCapIdx,gLastCl,cpu?cpu->percentage:-1.f,c->underrunCount);
}
