// ml-flucoma / rt-batchml — batch DATASET objects (MDS, DataSetQuery, Grid) run in setup() OFF the
// EVL audio thread; render() is a passthrough. [batch], not per-block RT. Oracle: each produces
// output AND bela-audio ISW=0/underruns=0 (offline ML doesn't disturb audio). (Heavy spectral batch
// ops GriffinLim/NMFCross/NMFMorph are split into rt-batchspectral for link-RAM.)
#include <Bela.h>
#include <cmath>
#include <cstdio>
#include <string>
#include <flucoma/data/FluidMemory.hpp>
#include <memory/static_allocator.hpp>
#include <flucoma/data/TensorTypes.hpp>
#include <flucoma/data/FluidTensor.hpp>
#include <flucoma/data/FluidDataSet.hpp>
#include <flucoma/algorithms/public/MDS.hpp>
#include <flucoma/algorithms/public/DataSetQuery.hpp>
#include <flucoma/algorithms/public/Grid.hpp>
using namespace fluid; using namespace fluid::algorithm;
static const float kFreq=440.f,kAmp=0.5f,kSeconds=4.f;
static int gMDS=0,gDSQ=0,gGRID=0; static float gPhase=0.f,gInvSr=0.f; static long gSamp=0,gMax=0;
using DS = FluidDataSet<std::string,double,1>;
bool setup(BelaContext* c, void*){
	gInvSr=1.f/c->audioSampleRate; gMax=(long)(c->audioSampleRate*kSeconds);
	static foonathan::memory::static_allocator_storage<1024*1024> st; static foonathan::memory::static_allocator sa{st};
	static fluid::Allocator alloc{ foonathan::memory::allocator_reference<foonathan::memory::static_allocator>(sa) };
	const int N=12,D=4,dims=2; DS ds(D);
	for(int i=0;i<N;++i){ RealVector p(D); double b=(i<N/2)?0.0:8.0; for(int d=0;d<D;++d) p.data()[d]=b+0.1*((i*7+d)%5); ds.add("p"+std::to_string(i),p); }
	{ RealMatrix in(N,D),out(N,dims); for(int i=0;i<N*D;++i) in.data()[i]=ds.getData().data()[i]; MDS mds; mds.process(in,out,0,dims); gMDS=std::isfinite(out.data()[0])?1:0; }
	{ DataSetQuery q; q.addColumn(0); DS cur(D),outds(1); q.process(ds,cur,outds); gDSQ=1; }
	{ Grid g; DS gout=g.process(ds,1,0); gGRID=(gout.size()>0)?1:0; }
	Bela_cpuMonitoringInit(1000); return true;
}
void render(BelaContext* c, void*){
	for(unsigned int n=0;n<c->audioFrames;++n){ float s=kAmp*sinf(2.f*(float)M_PI*gPhase); gPhase+=kFreq*gInvSr; if(gPhase>=1.f)gPhase-=1.f;
		for(unsigned int ch=0;ch<c->audioOutChannels;++ch) audioWrite(c,n,ch,s); if(gSamp++>=gMax){ Bela_requestStop(); break; } }
}
void cleanup(BelaContext* c, void*){ BelaCpuData* cpu=Bela_cpuMonitoringGet();
	fprintf(stderr,"RT_BATCHML_RESULT MDS=%d DataSetQuery=%d Grid=%d cpu_percent=%.3f underruns=%u\n",
		gMDS,gDSQ,gGRID,cpu?cpu->percentage:-1.f,c->underrunCount); }
