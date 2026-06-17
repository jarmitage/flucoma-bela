// ml-flucoma / rt-batchspectral — heavy batch SPECTRAL objects (GriffinLim, NMFCross, NMFMorph) run
// in setup() OFF the audio thread; render() passthrough. [batch]. Oracle: each produces output +
// bela-audio ISW=0/underruns=0. (Split from rt-batchml for board link-RAM.)
#include <Bela.h>
#include <cmath>
#include <cstdio>
#include <complex>
#include <flucoma/data/FluidMemory.hpp>
#include <memory/static_allocator.hpp>
#include <flucoma/data/TensorTypes.hpp>
#include <flucoma/data/FluidTensor.hpp>
#include <flucoma/algorithms/public/GriffinLim.hpp>
#include <flucoma/algorithms/public/NMFCross.hpp>
#include <flucoma/algorithms/public/NMFMorph.hpp>
using namespace fluid; using namespace fluid::algorithm;
static const float kFreq=440.f,kAmp=0.5f,kSeconds=4.f;
static int gGL=0,gNMFX=0,gMORPH=0; static float gPhase=0.f,gInvSr=0.f; static long gSamp=0,gMax=0;
bool setup(BelaContext* c, void*){
	gInvSr=1.f/c->audioSampleRate; gMax=(long)(c->audioSampleRate*kSeconds);
	static foonathan::memory::static_allocator_storage<2*1024*1024> st; static foonathan::memory::static_allocator sa{st};
	static fluid::Allocator alloc{ foonathan::memory::allocator_reference<foonathan::memory::static_allocator>(sa) };
	{ const int F=4,B=513; FluidTensor<std::complex<double>,2> spec(F,B); for(int i=0;i<F*B;++i) spec.data()[i]=std::complex<double>(0.05,0.0);
	  GriffinLim gl; gl.process(spec,2560,5,1024,1024,512,0); gGL=1; }
	{ const int F=4,B=33,r=2; RealMatrix X(F,B),H1(r,F),W0(r,B); for(int i=0;i<F*B;++i) X.data()[i]=0.1+0.001*i; for(int i=0;i<r*B;++i) W0.data()[i]=0.1;
	  NMFCross nx(20); nx.process(X,H1,W0,r,5,5,0); gNMFX=std::isfinite(H1.data()[0])?1:0; }
	{ const int B=513,r=2,F=4; RealMatrix W1(r,B),W2(r,B),H(r,F); for(int i=0;i<r*B;++i){ W1.data()[i]=0.1; W2.data()[i]=0.2; } for(int i=0;i<r*F;++i) H.data()[i]=0.5;
	  NMFMorph nm(1024,alloc); nm.init(W1,W2,H,1024,1024,512,false,FluidDefaultAllocator());
	  FluidTensor<std::complex<double>,1> v(B); for(int b=0;b<B;++b) v.data()[b]=std::complex<double>(0.1,0.0); nm.processFrame(v,0.5,0,FluidDefaultAllocator()); gMORPH=1; }
	Bela_cpuMonitoringInit(1000); return true;
}
void render(BelaContext* c, void*){
	for(unsigned int n=0;n<c->audioFrames;++n){ float s=kAmp*sinf(2.f*(float)M_PI*gPhase); gPhase+=kFreq*gInvSr; if(gPhase>=1.f)gPhase-=1.f;
		for(unsigned int ch=0;ch<c->audioOutChannels;++ch) audioWrite(c,n,ch,s); if(gSamp++>=gMax){ Bela_requestStop(); break; } }
}
void cleanup(BelaContext* c, void*){ BelaCpuData* cpu=Bela_cpuMonitoringGet();
	fprintf(stderr,"RT_BATCHSPECTRAL_RESULT GriffinLim=%d NMFCross=%d NMFMorph=%d cpu_percent=%.3f underruns=%u\n",
		gGL,gNMFX,gMORPH,cpu?cpu->percentage:-1.f,c->underrunCount); }
