// ml-flucoma / rt-umap — FluidUMAP (batch dimensionality reduction) on the Gem, off-RT: train an
// embedding in setup(), transformPoint a query; render() passthrough. Oracle: UMAP trains + a point
// transforms (finite), and bela-audio ISW=0 / underruns=0 (offline ML doesn't disturb the audio thread).
#include <Bela.h>
#include <cmath>
#include <cstdio>
#include <string>
#include <flucoma/data/FluidMemory.hpp>
#include <memory/static_allocator.hpp>
#include <flucoma/data/TensorTypes.hpp>
#include <flucoma/data/FluidTensor.hpp>
#include <flucoma/data/FluidDataSet.hpp>
#include <flucoma/algorithms/public/UMAP.hpp>
using namespace fluid; using namespace fluid::algorithm;
static const float kFreq=440.f,kAmp=0.5f,kSeconds=4.f;
static int gUMAP=0; static float gPhase=0.f,gInvSr=0.f; static long gSamp=0,gMax=0;
using DS = FluidDataSet<std::string,double,1>;
bool setup(BelaContext* c, void*){
	gInvSr=1.f/c->audioSampleRate; gMax=(long)(c->audioSampleRate*kSeconds);
	static foonathan::memory::static_allocator_storage<2*1024*1024> st; static foonathan::memory::static_allocator sa{st};
	static fluid::Allocator alloc{ foonathan::memory::allocator_reference<foonathan::memory::static_allocator>(sa) };
	const int N=20,D=4,dims=2; DS ds(D);
	for(int i=0;i<N;++i){ RealVector p(D); double b=(i<N/2)?0.0:8.0; for(int d=0;d<D;++d) p.data()[d]=b+0.1*((i*7+d)%5); ds.add("p"+std::to_string(i),p); }
	UMAP um; DS emb=um.train(ds,5,dims,0.1,200,1.0,0);
	RealVector q(D),o(dims); for(int d=0;d<D;++d) q.data()[d]=0.1; um.transformPoint(q,o,FluidDefaultAllocator());
	gUMAP = std::isfinite(o.data()[0])?1:0;
	Bela_cpuMonitoringInit(1000); return true;
}
void render(BelaContext* c, void*){
	for(unsigned int n=0;n<c->audioFrames;++n){
		float s=kAmp*sinf(2.f*(float)M_PI*gPhase); gPhase+=kFreq*gInvSr; if(gPhase>=1.f)gPhase-=1.f;
		for(unsigned int ch=0;ch<c->audioOutChannels;++ch) audioWrite(c,n,ch,s);
		if(gSamp++>=gMax){ Bela_requestStop(); break; }
	}
}
void cleanup(BelaContext* c, void*){
	BelaCpuData* cpu=Bela_cpuMonitoringGet();
	fprintf(stderr,"RT_UMAP_RESULT UMAP=%d cpu_percent=%.3f underruns=%u\n", gUMAP, cpu?cpu->percentage:-1.f, c->underrunCount);
}
