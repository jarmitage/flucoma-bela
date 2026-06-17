// ml-flucoma / rt-mfcc — FluidMFCC (MelBands(log)->DCT) in a real Bela render(). STFT->mag->40
// log-mel->DCT->13 cepstral coeffs per hop. RT template: static_allocator + setup warmup + -O2
// distcc, -p 128. Oracle: ISW=0, underruns=0, 13 finite coeffs with a STABLE c1 on the steady tone.
#include <Bela.h>
#include <cmath>
#include <cstdio>
#include <vector>
#include <flucoma/data/FluidMemory.hpp>
#include <memory/static_allocator.hpp>
#include <flucoma/algorithms/public/STFT.hpp>
#include <flucoma/algorithms/public/MelBands.hpp>
#include <flucoma/algorithms/public/DCT.hpp>
#include <flucoma/data/TensorTypes.hpp>
#include <flucoma/data/FluidTensor.hpp>
using namespace fluid; using namespace fluid::algorithm;
static const int kWin=1024,kFFT=1024,kHop=512,kBins=kFFT/2+1,kNBands=40,kNCoefs=13;
static const float kFreq=440.f,kAmp=0.5f,kSeconds=5.f;
static const char* kCapturePath="/root/Bela/projects/rt-mfcc/capture.f32";
static foonathan::memory::static_allocator_storage<256*1024> gStorage;
static STFT* gSTFT=nullptr; static MelBands* gMel=nullptr; static DCT* gDCT=nullptr; static fluid::Allocator* gAlloc=nullptr;
static FluidTensor<std::complex<double>,1>* gSpec=nullptr; static RealVector *gWin=nullptr,*gMag=nullptr,*gBands=nullptr,*gOut=nullptr;
static float gPhase=0.f,gInvSr=0.f; static int gFill=0;
static std::vector<float> gCap; static size_t gCapIdx=0,gCapMax=0; static float gC0=0,gC1=0; static double gWindowBuf[kWin];
bool setup(BelaContext* c, void*){
	gInvSr=1.f/c->audioSampleRate;
	static foonathan::memory::static_allocator sa{gStorage};
	static fluid::Allocator alloc{ foonathan::memory::allocator_reference<foonathan::memory::static_allocator>(sa) };
	gAlloc=&alloc;
	static STFT stft(kWin,kFFT,kHop);
	static MelBands mel(kNBands,kFFT,*gAlloc); mel.init(20.0,c->audioSampleRate/2.0,kNBands,kBins,c->audioSampleRate,kWin,*gAlloc);
	static DCT dct(kNBands,kNCoefs,*gAlloc); dct.init(kNBands,kNCoefs,*gAlloc);
	static FluidTensor<std::complex<double>,1> spec(kBins); static RealVector win(kWin),mag(kBins),bands(kNBands),out(kNCoefs);
	gSTFT=&stft; gMel=&mel; gDCT=&dct; gSpec=&spec; gWin=&win; gMag=&mag; gBands=&bands; gOut=&out;
	gCapMax=(size_t)(c->audioSampleRate*kSeconds/kHop)+1; gCap.assign(gCapMax,0.f);
	for(int i=0;i<kWin;++i) gWin->data()[i]=0.0;
	gSTFT->processFrame(*gWin,*gSpec); STFT::magnitude(*gSpec,*gMag);
	gMel->processFrame(*gMag,*gBands,false,false,true,*gAlloc); gDCT->processFrame(*gBands,*gOut);
	Bela_cpuMonitoringInit(1000); return true;
}
void render(BelaContext* c, void*){
	for(unsigned int n=0;n<c->audioFrames;++n){
		float s=kAmp*sinf(2.f*(float)M_PI*gPhase); gPhase+=kFreq*gInvSr; if(gPhase>=1.f)gPhase-=1.f;
		for(unsigned int ch=0;ch<c->audioOutChannels;++ch) audioWrite(c,n,ch,s);
		gWindowBuf[gFill++]=(double)s;
		if(gFill==kWin){
			for(int i=0;i<kWin;++i) gWin->data()[i]=gWindowBuf[i];
			gSTFT->processFrame(*gWin,*gSpec); STFT::magnitude(*gSpec,*gMag);
			gMel->processFrame(*gMag,*gBands,false,false,true,*gAlloc);  // log-mel
			gDCT->processFrame(*gBands,*gOut);                            // -> cepstral coeffs
			gC0=(float)gOut->data()[0]; gC1=(float)gOut->data()[1];
			if(gCapIdx<gCapMax) gCap[gCapIdx++]=gC1;
			for(int i=0;i<kWin-kHop;++i) gWindowBuf[i]=gWindowBuf[i+kHop]; gFill=kWin-kHop;
		}
	}
	if(gCapIdx>=gCapMax) Bela_requestStop();
}
void cleanup(BelaContext* c, void*){
	FILE* f=fopen(kCapturePath,"wb"); if(f){fwrite(gCap.data(),sizeof(float),gCapIdx,f);fclose(f);}
	BelaCpuData* cpu=Bela_cpuMonitoringGet();
	fprintf(stderr,"RT_MFCC_RESULT sr=%.0f hops=%zu c0=%.2f c1=%.2f cpu_percent=%.3f underruns=%u\n",
		c->audioSampleRate,gCapIdx,gC0,gC1,cpu?cpu->percentage:-1.f,c->underrunCount);
}
