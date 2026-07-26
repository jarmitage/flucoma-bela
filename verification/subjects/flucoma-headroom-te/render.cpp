// flucoma-headroom-te (owed-measurements M2): TransientExtraction dual-run headroom probe.
// A declicked swap dual-runs old+new instances across the crossfade, so the measurable claim is
// dual-run feasibility. Phase A (~8 s): ONE instance processes every 256-sample hop — must
// replicate the cpu-perf.md single-instance figure (~94%) clean. Phase B (~8 s): TWO instances
// process the same hop. cpu_percent (Bela_cpuMonitoringGet) + cumulative underruns recorded at
// the phase boundary and at end; evl ps is sampled by the harness during phase B. Judged by
// flucoma-headroom-check.py (validity: phase A clean; verdict: HEADROOM iff phase-B underrun
// delta==0 AND ISW==0 AND cpu_b<100 — REFUTED is a first-class banked null).
// Workload matches rt-transientextraction (440 Hz tone + periodic clicks, -p 128, -O2 distcc).
#include <Bela.h>
#include <cmath>
#include <cstdio>
#include <cstdint>
#include <flucoma/data/FluidMemory.hpp>
#include <memory/static_allocator.hpp>
#include <flucoma/algorithms/public/TransientExtraction.hpp>
#include <flucoma/data/TensorTypes.hpp>
#include <flucoma/data/FluidTensor.hpp>
using namespace fluid; using namespace fluid::algorithm;
static const int kBlock=256,kOrder=20,kPad=128;
static const float kFreq=440.f,kAmp=0.5f,kSecA=8.f,kSecB=8.f;
static foonathan::memory::static_allocator_storage<512*1024> gStore1, gStore2;
static TransientExtraction *gTE1=nullptr,*gTE2=nullptr;
static fluid::Allocator *gAl1=nullptr,*gAl2=nullptr;
static RealVector *gIn=nullptr,*gTr1=nullptr,*gRes1=nullptr,*gTr2=nullptr,*gRes2=nullptr;
static float gPhase=0.f,gInvSr=0.f; static int gFill=0; static long gSamp=0;
static double gBlockBuf[kBlock];
static unsigned long gFrames=0, gFramesA=0, gFramesTotal=0;
static bool gInB=false;
static float gCpuA=-1.f,gStatA=0.f,gReconErr=0.f;
static unsigned gUnderA=0;

// hop-process cycle accounting (cntvct_el0, the tinycl idiom): per-phase {sum,max,n} around the
// process() section — direct evidence phase B really doubles the work (mean_b ~= 2x mean_a).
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
	static TransientExtraction te1(kOrder,kBlock,kPad,*gAl1); te1.init(kOrder,kBlock,kPad);
	static TransientExtraction te2(kOrder,kBlock,kPad,*gAl2); te2.init(kOrder,kBlock,kPad);
	static RealVector in(kBlock),tr1(kBlock),res1(kBlock),tr2(kBlock),res2(kBlock);
	gTE1=&te1; gTE2=&te2; gIn=&in; gTr1=&tr1; gRes1=&res1; gTr2=&tr2; gRes2=&res2;
	for(int i=0;i<kBlock;++i) gIn->data()[i]=0.0;
	gTE1->process(*gIn,*gTr1,*gRes1,*gAl1);
	gTE2->process(*gIn,*gTr2,*gRes2,*gAl2);
	Bela_cpuMonitoringInit(1000); return true;
}

void render(BelaContext* c, void*){
	if(!gInB && gFrames>=gFramesA){
		gInB=true;
		BelaCpuData* cpu=Bela_cpuMonitoringGet();
		gCpuA=cpu?cpu->percentage:-1.f; gUnderA=c->underrunCount; gStatA=gReconErr;
	}
	for(unsigned int n=0;n<c->audioFrames;++n){
		float tone=kAmp*sinf(2.f*(float)M_PI*gPhase); gPhase+=kFreq*gInvSr; if(gPhase>=1.f)gPhase-=1.f;
		float click=((gSamp%4410)==0)?0.8f:0.f; gSamp++;
		float s=tone+click;
		for(unsigned int ch=0;ch<c->audioOutChannels;++ch) audioWrite(c,n,ch,s);
		gBlockBuf[gFill++]=(double)s;
		if(gFill==kBlock){
			for(int i=0;i<kBlock;++i) gIn->data()[i]=gBlockBuf[i];
			uint64_t t0=cyc_now();
			gTE1->process(*gIn,*gTr1,*gRes1,*gAl1);
			if(gInB) gTE2->process(*gIn,*gTr2,*gRes2,*gAl2);
			cyc_add(gInB?gCycB:gCycA, cyc_now()-t0);
			double err=0,en=0;
			for(int i=0;i<kBlock;++i){ double r=gTr1->data()[i]+gRes1->data()[i];
				err+=std::fabs(r-gIn->data()[i]); en+=std::fabs(gIn->data()[i]); }
			gReconErr=(float)(err/(en+1e-9));
			gFill=0;
		}
	}
	gFrames+=c->audioFrames;
	if(gFrames>=gFramesTotal) Bela_requestStop();
}

void cleanup(BelaContext* c, void*){
	BelaCpuData* cpu=Bela_cpuMonitoringGet();
	fprintf(stderr,"FLUCOMA_HEADROOM_RESULT stage=te sr=%.0f cpu_a=%.3f stat_a=%.5f under_a=%u "
		"cpu_b=%.3f stat_b=%.5f under_b=%u proc_a_us=%.1f proc_a_max_us=%.1f "
		"proc_b_us=%.1f proc_b_max_us=%.1f hops_a=%u hops_b=%u\n",
		c->audioSampleRate,gCpuA,gStatA,gUnderA,
		cpu?cpu->percentage:-1.f,gReconErr,c->underrunCount,
		cyc_us(gCycA.sum,gCycA.n),cyc_us(gCycA.mx,1),
		cyc_us(gCycB.sum,gCycB.n),cyc_us(gCycB.mx,1),gCycA.n,gCycB.n);
}
