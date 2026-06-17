// ml-flucoma / rt-knnclassifier — FluidKNNClassifier in render(): KDTree+LabelSet fit in setup(),
// classify a per-block feature live. Oracle: ISW=0, underruns=0; feature near the high cluster -> "B".
#include <Bela.h>
#include <cmath>
#include <cstdio>
#include <string>
#include <vector>
#include <flucoma/data/FluidMemory.hpp>
#include <memory/static_allocator.hpp>
#include <flucoma/algorithms/public/KDTree.hpp>
#include <flucoma/algorithms/public/KNNClassifier.hpp>
#include <flucoma/data/FluidDataSet.hpp>
#include <flucoma/data/TensorTypes.hpp>
using namespace fluid; using namespace fluid::algorithm;
static const int kHop=512,kD=2;
static const float kFreq=440.f,kAmp=0.5f,kSeconds=5.f;
static const char* kCapturePath="/root/Bela/projects/rt-knnclassifier/capture.f32";
static foonathan::memory::static_allocator_storage<256*1024> gStorage;
static KDTree* gTree=nullptr; static KNNClassifier* gKNN=nullptr; static fluid::Allocator* gAlloc=nullptr;
static FluidDataSet<std::string,std::string,1>* gLabels=nullptr; static RealVector* gFeat=nullptr;
static float gPhase=0.f,gInvSr=0.f; static int gN=0; static double gAcc=0; static char gCls='?';
static std::vector<float> gCap; static size_t gCapIdx=0,gCapMax=0;
bool setup(BelaContext* c, void*){
	gInvSr=1.f/c->audioSampleRate;
	static foonathan::memory::static_allocator sa{gStorage};
	static fluid::Allocator alloc{ foonathan::memory::allocator_reference<foonathan::memory::static_allocator>(sa) }; gAlloc=&alloc;
	static FluidDataSet<std::string,double,1> ds(kD);
	static FluidDataSet<std::string,std::string,1> labels(1);
	double pts[6][2]={{0,0},{1,0},{0,1},{10,10},{11,10},{10,11}}; const char* lab[6]={"A","A","A","B","B","B"};
	for(int i=0;i<6;++i){ RealVector p(kD); p.data()[0]=pts[i][0]; p.data()[1]=pts[i][1]; ds.add("p"+std::to_string(i),p);
		FluidTensor<std::string,1> lv(1); lv.data()[0]=lab[i]; labels.add("p"+std::to_string(i),lv); }
	static KDTree tree(ds); static KNNClassifier knn; static RealVector feat(kD);
	gTree=&tree; gKNN=&knn; gLabels=&labels; gFeat=&feat;
	gCapMax=(size_t)(c->audioSampleRate*kSeconds/kHop)+1; gCap.assign(gCapMax,0.f);
	gFeat->data()[0]=10; gFeat->data()[1]=10; gKNN->predict(*gTree,*gFeat,*gLabels,3,false,*gAlloc);  // warmup
	Bela_cpuMonitoringInit(1000); return true;
}
void render(BelaContext* c, void*){
	for(unsigned int n=0;n<c->audioFrames;++n){
		float s=kAmp*sinf(2.f*(float)M_PI*gPhase); gPhase+=kFreq*gInvSr; if(gPhase>=1.f)gPhase-=1.f;
		for(unsigned int ch=0;ch<c->audioOutChannels;++ch) audioWrite(c,n,ch,s);
		gAcc+=(double)s*s;
		if(++gN==kHop){ double rms=std::sqrt(gAcc/kHop); gAcc=0; gN=0;
			gFeat->data()[0]=10.0+rms; gFeat->data()[1]=10.0+rms;
			std::string cl=gKNN->predict(*gTree,*gFeat,*gLabels,3,false,*gAlloc); gCls=cl.empty()?'?':cl[0];
			if(gCapIdx<gCapMax) gCap[gCapIdx++]=(float)(gCls=='B'?1:0); }
	}
	if(gCapIdx>=gCapMax) Bela_requestStop();
}
void cleanup(BelaContext* c, void*){
	FILE* f=fopen(kCapturePath,"wb"); if(f){fwrite(gCap.data(),sizeof(float),gCapIdx,f);fclose(f);}
	BelaCpuData* cpu=Bela_cpuMonitoringGet();
	fprintf(stderr,"RT_KNNCLASS_RESULT sr=%.0f hops=%zu class=%c cpu_percent=%.3f underruns=%u\n",
		c->audioSampleRate,gCapIdx,gCls,cpu?cpu->percentage:-1.f,c->underrunCount);
}
