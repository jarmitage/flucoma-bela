// flucoma-headroom-at (owed-measurements M2): AudioTransport dual-run headroom probe — phase A
// one instance (~8 s, must replicate cpu-perf.md ~28% clean), phase B two instances (~8 s).
// Same design and oracle as flucoma-headroom-te; workload matches rt-audiotransport (440/880 Hz
// morph at weight 0.5 per 512-sample hop, -p 128, -O2 distcc). stat = morph output energy per
// hop (the liveness signal: the morph really computes).
#include <Bela.h>
#include <cmath>
#include <cstdio>
#include <cstdint>
#include <flucoma/data/FluidMemory.hpp>
#include <memory/static_allocator.hpp>
#include <flucoma/algorithms/public/AudioTransport.hpp>
#include <flucoma/data/TensorTypes.hpp>
#include <flucoma/data/FluidTensor.hpp>
using namespace fluid; using namespace fluid::algorithm;
static const int kWin=1024,kFFT=1024,kHop=512;
static const float kAmp=0.5f,kSecA=8.f,kSecB=8.f;
static foonathan::memory::static_allocator_storage<512*1024> gStore1, gStore2;
static AudioTransport *gAT1=nullptr,*gAT2=nullptr;
static fluid::Allocator *gAl1=nullptr,*gAl2=nullptr;
static RealVector *gIn1=nullptr,*gIn2=nullptr; static RealMatrix *gOut1=nullptr,*gOut2=nullptr;
static float gP1=0.f,gP2=0.f,gInvSr=0.f; static int gFill=0;
static float gEnergy=0.f; static double gB1[kWin],gB2[kWin];
static unsigned long gFrames=0, gFramesA=0, gFramesTotal=0;
static bool gInB=false;
static float gCpuA=-1.f,gStatA=0.f;
static unsigned gUnderA=0;

// hop-process cycle accounting (cntvct_el0): per-phase {sum,max,n} around the processFrame
// section — direct evidence phase B really doubles the work (mean_b ~= 2x mean_a).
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
	static AudioTransport at1(kFFT,*gAl1); at1.init(kWin,kFFT,kHop);
	static AudioTransport at2(kFFT,*gAl2); at2.init(kWin,kFFT,kHop);
	static RealVector in1(kWin),in2(kWin); static RealMatrix out1(2,kWin),out2(2,kWin);
	gAT1=&at1; gAT2=&at2; gIn1=&in1; gIn2=&in2; gOut1=&out1; gOut2=&out2;
	for(int i=0;i<kWin;++i){ gIn1->data()[i]=0; gIn2->data()[i]=0; }
	{ RealMatrixView ov1(*gOut1); gAT1->processFrame(*gIn1,*gIn2,0.5,ov1,*gAl1); }
	{ RealMatrixView ov2(*gOut2); gAT2->processFrame(*gIn1,*gIn2,0.5,ov2,*gAl2); }
	Bela_cpuMonitoringInit(1000); return true;
}

void render(BelaContext* c, void*){
	if(!gInB && gFrames>=gFramesA){
		gInB=true;
		BelaCpuData* cpu=Bela_cpuMonitoringGet();
		gCpuA=cpu?cpu->percentage:-1.f; gUnderA=c->underrunCount; gStatA=gEnergy;
	}
	for(unsigned int n=0;n<c->audioFrames;++n){
		float t1=kAmp*sinf(2.f*(float)M_PI*gP1); gP1+=440.f*gInvSr; if(gP1>=1.f)gP1-=1.f;
		float t2=kAmp*sinf(2.f*(float)M_PI*gP2); gP2+=880.f*gInvSr; if(gP2>=1.f)gP2-=1.f;
		for(unsigned int ch=0;ch<c->audioOutChannels;++ch) audioWrite(c,n,ch,t1);
		gB1[gFill]=(double)t1; gB2[gFill]=(double)t2; gFill++;
		if(gFill==kWin){
			for(int i=0;i<kWin;++i){ gIn1->data()[i]=gB1[i]; gIn2->data()[i]=gB2[i]; }
			uint64_t t0=cyc_now();
			{ RealMatrixView ov1(*gOut1); gAT1->processFrame(*gIn1,*gIn2,0.5,ov1,*gAl1); }
			if(gInB){ RealMatrixView ov2(*gOut2); gAT2->processFrame(*gIn1,*gIn2,0.5,ov2,*gAl2); }
			cyc_add(gInB?gCycB:gCycA, cyc_now()-t0);
			double e=0; for(int i=0;i<kWin;++i) e+=std::fabs(gOut1->data()[i]);
			gEnergy=(float)e;
			for(int i=0;i<kWin-kHop;++i){ gB1[i]=gB1[i+kHop]; gB2[i]=gB2[i+kHop]; }
			gFill=kWin-kHop;
		}
	}
	gFrames+=c->audioFrames;
	if(gFrames>=gFramesTotal) Bela_requestStop();
}

void cleanup(BelaContext* c, void*){
	BelaCpuData* cpu=Bela_cpuMonitoringGet();
	fprintf(stderr,"FLUCOMA_HEADROOM_RESULT stage=at sr=%.0f cpu_a=%.3f stat_a=%.3f under_a=%u "
		"cpu_b=%.3f stat_b=%.3f under_b=%u proc_a_us=%.1f proc_a_max_us=%.1f "
		"proc_b_us=%.1f proc_b_max_us=%.1f hops_a=%u hops_b=%u\n",
		c->audioSampleRate,gCpuA,gStatA,gUnderA,
		cpu?cpu->percentage:-1.f,gEnergy,c->underrunCount,
		cyc_us(gCycA.sum,gCycA.n),cyc_us(gCycA.mx,1),
		cyc_us(gCycB.sum,gCycB.n),cyc_us(gCycB.mx,1),gCycA.n,gCycB.n);
}
