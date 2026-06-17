// ml-flucoma / rt-nmf — FluidNMF (NMFMatch-style) in render(): per-hop NMF activations of a FIXED
// 2-component dictionary (component 0 = a bump at the 440 bin, component 1 = flat). Oracle: ISW=0,
// underruns=0; the tone-matching component (0) activates more than the flat one for the 440 tone.
#include <Bela.h>
#include <cmath>
#include <cstdio>
#include <vector>
#include <flucoma/data/FluidMemory.hpp>
#include <memory/static_allocator.hpp>
#include <flucoma/algorithms/public/STFT.hpp>
#include <flucoma/algorithms/public/NMF.hpp>
#include <flucoma/data/TensorTypes.hpp>
#include <flucoma/data/FluidTensor.hpp>
using namespace fluid; using namespace fluid::algorithm;
static const int kWin=1024,kFFT=1024,kHop=512,kBins=kFFT/2+1,kRank=2;
static const float kFreq=440.f,kAmp=0.5f,kSeconds=5.f;
static const char* kCapturePath="/root/Bela/projects/rt-nmf/capture.f32";
static foonathan::memory::static_allocator_storage<512*1024> gStorage;
static STFT* gSTFT=nullptr; static NMF* gNMF=nullptr; static fluid::Allocator* gAlloc=nullptr;
static FluidTensor<std::complex<double>,1>* gSpec=nullptr; static RealVector *gWin=nullptr,*gMag=nullptr,*gAct=nullptr,*gV=nullptr; static RealMatrix* gW=nullptr;
static float gPhase=0.f,gInvSr=0.f; static int gFill=0; static float gA0=0,gA1=0; static double gWindowBuf[kWin];
static std::vector<float> gCap; static size_t gCapIdx=0,gCapMax=0;
bool setup(BelaContext* c, void*){
	gInvSr=1.f/c->audioSampleRate;
	static foonathan::memory::static_allocator sa{gStorage};
	static fluid::Allocator alloc{ foonathan::memory::allocator_reference<foonathan::memory::static_allocator>(sa) }; gAlloc=&alloc;
	static STFT stft(kWin,kFFT,kHop); static NMF nmf;
	static RealMatrix W(kRank,kBins);   // dictionary: row0 bump at bin10, row1 flat
	for(int b=0;b<kBins;++b){ W.data()[0*kBins+b]=(b>=8&&b<=12)?1.0:0.001; W.data()[1*kBins+b]=0.1; }
	static FluidTensor<std::complex<double>,1> spec(kBins); static RealVector win(kWin),mag(kBins),act(kRank),v(kBins);
	gSTFT=&stft; gNMF=&nmf; gW=&W; gSpec=&spec; gWin=&win; gMag=&mag; gAct=&act; gV=&v;
	gCapMax=(size_t)(c->audioSampleRate*kSeconds/kHop)+1; gCap.assign(gCapMax,0.f);
	for(int i=0;i<kWin;++i) gWin->data()[i]=0.0;
	gSTFT->processFrame(*gWin,*gSpec); STFT::magnitude(*gSpec,*gMag); gNMF->processFrame(*gMag,*gW,*gAct,10,*gV,0,*gAlloc);
	Bela_cpuMonitoringInit(1000); return true;
}
void render(BelaContext* c, void*){
	for(unsigned int n=0;n<c->audioFrames;++n){
		float s=kAmp*sinf(2.f*(float)M_PI*gPhase); gPhase+=kFreq*gInvSr; if(gPhase>=1.f)gPhase-=1.f;
		for(unsigned int ch=0;ch<c->audioOutChannels;++ch) audioWrite(c,n,ch,s);
		gWindowBuf[gFill++]=(double)s;
		if(gFill==kWin){ for(int i=0;i<kWin;++i) gWin->data()[i]=gWindowBuf[i];
			gSTFT->processFrame(*gWin,*gSpec); STFT::magnitude(*gSpec,*gMag);
			gNMF->processFrame(*gMag,*gW,*gAct,10,*gV,0,*gAlloc);
			gA0=(float)gAct->data()[0]; gA1=(float)gAct->data()[1];
			if(gCapIdx<gCapMax) gCap[gCapIdx++]=gA0;
			for(int i=0;i<kWin-kHop;++i) gWindowBuf[i]=gWindowBuf[i+kHop]; gFill=kWin-kHop; }
	}
	if(gCapIdx>=gCapMax) Bela_requestStop();
}
void cleanup(BelaContext* c, void*){
	FILE* f=fopen(kCapturePath,"wb"); if(f){fwrite(gCap.data(),sizeof(float),gCapIdx,f);fclose(f);}
	BelaCpuData* cpu=Bela_cpuMonitoringGet();
	fprintf(stderr,"RT_NMF_RESULT sr=%.0f hops=%zu act_tone=%.3f act_flat=%.3f cpu_percent=%.3f underruns=%u\n",
		c->audioSampleRate,gCapIdx,gA0,gA1,cpu?cpu->percentage:-1.f,c->underrunCount);
}
