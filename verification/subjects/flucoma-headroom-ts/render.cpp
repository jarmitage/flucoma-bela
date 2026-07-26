// flucoma-headroom-ts (owed-measurements M2): TransientSlice (TransientSegmentation) dual-run
// headroom probe — phase A one instance (~8 s, must replicate cpu-perf.md ~77% clean), phase B
// two instances (~8 s). Same design and oracle as flucoma-headroom-te; workload matches
// rt-transientslice (440 Hz tone + periodic clicks, -p 128, -O2 distcc). stat = trigger blocks
// seen in the phase (the liveness signal: the slicer really fires on the clicks).
#include <Bela.h>
#include <cmath>
#include <cstdio>
#include <cstdint>
#include <flucoma/data/FluidMemory.hpp>
#include <memory/static_allocator.hpp>
#include <flucoma/algorithms/public/TransientSegmentation.hpp>
#include <flucoma/data/TensorTypes.hpp>
#include <flucoma/data/FluidTensor.hpp>
using namespace fluid; using namespace fluid::algorithm;
static const int kBlock=256,kOrder=20,kPad=128;
static const float kFreq=440.f,kAmp=0.4f,kSecA=8.f,kSecB=8.f;
static foonathan::memory::static_allocator_storage<512*1024> gStore1, gStore2;
static TransientSegmentation *gTS1=nullptr,*gTS2=nullptr;
static fluid::Allocator *gAl1=nullptr,*gAl2=nullptr;
static RealVector *gIn=nullptr,*gOut1=nullptr,*gOut2=nullptr;
static float gPhase=0.f,gInvSr=0.f; static int gFill=0; static long gSamp=0;
static int gTrig=0; static double gBlockBuf[kBlock];
static unsigned long gFrames=0, gFramesA=0, gFramesTotal=0;
static bool gInB=false;
static float gCpuA=-1.f; static int gStatA=0;
static unsigned gUnderA=0;

// hop-process cycle accounting (cntvct_el0): per-phase {sum,max,n} around the process() section
// — direct evidence phase B really doubles the work (mean_b ~= 2x mean_a).
static inline uint64_t cyc_now(){ uint64_t v; asm volatile("mrs %0, cntvct_el0":"=r"(v)); return v; }
static inline uint64_t cyc_freq(){ uint64_t v; asm volatile("mrs %0, cntfrq_el0":"=r"(v)); return v; }
struct CycAcc { uint64_t sum,mx; uint32_t n; };
static CycAcc gCycA={0,0,0}, gCycB={0,0,0};
static inline void cyc_add(CycAcc& a, uint64_t dt){ a.sum+=dt; a.n+=1; if(dt>a.mx) a.mx=dt; }
static inline double cyc_us(uint64_t c, uint32_t n){ return n? (double)c/(double)n/(double)cyc_freq()*1e6 : 0.0; }

bool setup(BelaContext* c, void*){
	gInvSr=1.f/c->audioSampleRate;
	gFramesA=(unsigned long)(kSecA*c->audioSampleRate);
	gFramesTotal=(unsigned long)((kSecA+kSecB)*c->audioSampleRate);
	static foonathan::memory::static_allocator sa1{gStore1}, sa2{gStore2};
	static fluid::Allocator al1{ foonathan::memory::allocator_reference<foonathan::memory::static_allocator>(sa1) };
	static fluid::Allocator al2{ foonathan::memory::allocator_reference<foonathan::memory::static_allocator>(sa2) };
	gAl1=&al1; gAl2=&al2;
	static TransientSegmentation ts1(kOrder,kBlock,kPad,*gAl1); ts1.init(kOrder,kBlock,kPad);
	ts1.setDetectionParameters(1.0,3.0,1.5,kPad,5,10);
	static TransientSegmentation ts2(kOrder,kBlock,kPad,*gAl2); ts2.init(kOrder,kBlock,kPad);
	ts2.setDetectionParameters(1.0,3.0,1.5,kPad,5,10);
	static RealVector in(kBlock),out1(kBlock),out2(kBlock);
	gTS1=&ts1; gTS2=&ts2; gIn=&in; gOut1=&out1; gOut2=&out2;
	for(int i=0;i<kBlock;++i) gIn->data()[i]=0.0;
	gTS1->process(*gIn,*gOut1,*gAl1);
	gTS2->process(*gIn,*gOut2,*gAl2);
	Bela_cpuMonitoringInit(1000); return true;
}

void render(BelaContext* c, void*){
	if(!gInB && gFrames>=gFramesA){
		gInB=true;
		BelaCpuData* cpu=Bela_cpuMonitoringGet();
		gCpuA=cpu?cpu->percentage:-1.f; gUnderA=c->underrunCount; gStatA=gTrig;
	}
	for(unsigned int n=0;n<c->audioFrames;++n){
		float tone=kAmp*sinf(2.f*(float)M_PI*gPhase); gPhase+=kFreq*gInvSr; if(gPhase>=1.f)gPhase-=1.f;
		float click=((gSamp%6000)==0)?0.9f:0.f; gSamp++;
		float s=tone+click;
		for(unsigned int ch=0;ch<c->audioOutChannels;++ch) audioWrite(c,n,ch,s);
		gBlockBuf[gFill++]=(double)s;
		if(gFill==kBlock){
			for(int i=0;i<kBlock;++i) gIn->data()[i]=gBlockBuf[i];
			uint64_t t0=cyc_now();
			gTS1->process(*gIn,*gOut1,*gAl1);
			if(gInB) gTS2->process(*gIn,*gOut2,*gAl2);
			cyc_add(gInB?gCycB:gCycA, cyc_now()-t0);
			double sum=0; for(int i=0;i<kBlock;++i) sum+=gOut1->data()[i]; if(sum>0.5) gTrig++;
			gFill=0;
		}
	}
	gFrames+=c->audioFrames;
	if(gFrames>=gFramesTotal) Bela_requestStop();
}

void cleanup(BelaContext* c, void*){
	BelaCpuData* cpu=Bela_cpuMonitoringGet();
	fprintf(stderr,"FLUCOMA_HEADROOM_RESULT stage=ts sr=%.0f cpu_a=%.3f stat_a=%d under_a=%u "
		"cpu_b=%.3f stat_b=%d under_b=%u proc_a_us=%.1f proc_a_max_us=%.1f "
		"proc_b_us=%.1f proc_b_max_us=%.1f hops_a=%u hops_b=%u\n",
		c->audioSampleRate,gCpuA,gStatA,gUnderA,
		cpu?cpu->percentage:-1.f,gTrig,c->underrunCount,
		cyc_us(gCycA.sum,gCycA.n),cyc_us(gCycA.mx,1),
		cyc_us(gCycB.sum,gCycB.n),cyc_us(gCycB.mx,1),gCycA.n,gCycB.n);
}
