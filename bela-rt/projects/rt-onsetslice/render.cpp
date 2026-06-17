// ml-flucoma / rt-onsetslice — FluidOnsetSlice (OnsetSegmentation) in render(): per-hop ODF-based
// onset slicer. silence->tone; a trigger fires at the onset. Oracle: ISW=0, underruns=0; >=1 trigger.
#include <Bela.h>
#include <cmath>
#include <cstdio>
#include <vector>
#include <flucoma/data/FluidMemory.hpp>
#include <memory/static_allocator.hpp>
#include <flucoma/algorithms/public/OnsetSegmentation.hpp>
#include <flucoma/data/TensorTypes.hpp>
#include <flucoma/data/FluidTensor.hpp>
using namespace fluid; using namespace fluid::algorithm;
static const int kWin=1024,kFFT=1024,kHop=512,kFilt=5;
static const float kFreq=440.f,kAmp=0.5f,kSeconds=5.f;
static const char* kCapturePath="/root/Bela/projects/rt-onsetslice/capture.f32";
static foonathan::memory::static_allocator_storage<256*1024> gStorage;
static OnsetSegmentation* gOS=nullptr; static fluid::Allocator* gAlloc=nullptr; static RealVector* gFrame=nullptr;
static float gPhase=0.f,gInvSr=0.f; static long gSamp=0,gOnset=0; static int gFill=0,gTrig=0; static float gLast=0; static double gWindowBuf[kWin];
static std::vector<float> gCap; static size_t gCapIdx=0,gCapMax=0;
bool setup(BelaContext* c, void*){
	gInvSr=1.f/c->audioSampleRate; gOnset=(long)c->audioSampleRate;
	static foonathan::memory::static_allocator sa{gStorage};
	static fluid::Allocator alloc{ foonathan::memory::allocator_reference<foonathan::memory::static_allocator>(sa) };
	gAlloc=&alloc;
	static OnsetSegmentation os(kWin,kFilt,*gAlloc); os.init(kWin,kFFT,kFilt);
	static RealVector frame(kWin); gOS=&os; gFrame=&frame;
	gCapMax=(size_t)(c->audioSampleRate*kSeconds/kHop)+1; gCap.assign(gCapMax,0.f);
	for(int i=0;i<kWin;++i) gFrame->data()[i]=0.0;
	gOS->processFrame(*gFrame,0,kFilt,0.5,0,0,*gAlloc);   // warmup
	Bela_cpuMonitoringInit(1000); return true;
}
void render(BelaContext* c, void*){
	for(unsigned int n=0;n<c->audioFrames;++n){
		float tone=kAmp*sinf(2.f*(float)M_PI*gPhase); gPhase+=kFreq*gInvSr; if(gPhase>=1.f)gPhase-=1.f;
		float s=(gSamp++ < gOnset)?0.f:tone;
		for(unsigned int ch=0;ch<c->audioOutChannels;++ch) audioWrite(c,n,ch,s);
		gWindowBuf[gFill++]=(double)s;
		if(gFill==kWin){ for(int i=0;i<kWin;++i) gFrame->data()[i]=gWindowBuf[i];
			double trig=gOS->processFrame(*gFrame,0,kFilt,0.5,0,0,*gAlloc);
			if(trig>0.5) gTrig++; gLast=(float)trig;
			if(gCapIdx<gCapMax) gCap[gCapIdx++]=gLast;
			for(int i=0;i<kWin-kHop;++i) gWindowBuf[i]=gWindowBuf[i+kHop]; gFill=kWin-kHop; }
	}
	if(gCapIdx>=gCapMax) Bela_requestStop();
}
void cleanup(BelaContext* c, void*){
	FILE* f=fopen(kCapturePath,"wb"); if(f){fwrite(gCap.data(),sizeof(float),gCapIdx,f);fclose(f);}
	BelaCpuData* cpu=Bela_cpuMonitoringGet();
	fprintf(stderr,"RT_ONSETSLICE_RESULT sr=%.0f hops=%zu triggers=%d cpu_percent=%.3f underruns=%u\n",
		c->audioSampleRate,gCapIdx,gTrig,cpu?cpu->percentage:-1.f,c->underrunCount);
}
