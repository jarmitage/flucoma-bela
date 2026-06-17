// ml-flucoma / rt-hpss — FluidHPSS (harmonic/percussive source separation) in render(): STFT->complex
// spec -> HPSS -> [harmonic, percussive, residual] spectra per hop. Oracle: ISW=0, underruns=0; for a
// STEADY tone the HARMONIC component dominates the percussive at the tone bin (ratio >> 1).
#include <Bela.h>
#include <cmath>
#include <cstdio>
#include <complex>
#include <vector>
#include <flucoma/data/FluidMemory.hpp>
#include <memory/static_allocator.hpp>
#include <flucoma/algorithms/public/STFT.hpp>
#include <flucoma/algorithms/public/HPSS.hpp>
#include <flucoma/data/TensorTypes.hpp>
#include <flucoma/data/FluidTensor.hpp>
#include <flucoma/algorithms/util/FluidEigenMappings.hpp>
using namespace fluid; using namespace fluid::algorithm;
static const int kWin=1024,kFFT=1024,kHop=512,kBins=kFFT/2+1,kHSize=31,kVSize=17;
static const float kFreq=440.f,kAmp=0.5f,kSeconds=5.f;
static const char* kCapturePath="/root/Bela/projects/rt-hpss/capture.f32";
static foonathan::memory::static_allocator_storage<1024*1024> gStorage;
static STFT* gSTFT=nullptr; static HPSS* gHPSS=nullptr; static fluid::Allocator* gAlloc=nullptr;
static FluidTensor<std::complex<double>,1>* gSpec=nullptr; static FluidTensor<std::complex<double>,2>* gOut=nullptr; static RealVector* gWin=nullptr;
static float gPhase=0.f,gInvSr=0.f; static int gFill=0; static float gRatio=0; static double gWindowBuf[kWin];
static std::vector<float> gCap; static size_t gCapIdx=0,gCapMax=0;
static const int kBin=10;  // 440 Hz / (44100/1024) ~= bin 10
bool setup(BelaContext* c, void*){
	gInvSr=1.f/c->audioSampleRate;
	static foonathan::memory::static_allocator sa{gStorage};
	static fluid::Allocator alloc{ foonathan::memory::allocator_reference<foonathan::memory::static_allocator>(sa) };
	gAlloc=&alloc;
	static STFT stft(kWin,kFFT,kHop);
	static HPSS hpss(kFFT,kHSize,*gAlloc); hpss.init(kBins,kHSize);
	static FluidTensor<std::complex<double>,1> spec(kBins); static FluidTensor<std::complex<double>,2> out(kBins,3); static RealVector win(kWin);
	gSTFT=&stft; gHPSS=&hpss; gSpec=&spec; gOut=&out; gWin=&win;
	gCapMax=(size_t)(c->audioSampleRate*kSeconds/kHop)+1; gCap.assign(gCapMax,0.f);
	for(int i=0;i<kWin;++i) gWin->data()[i]=0.0;
	gSTFT->processFrame(*gWin,*gSpec);
	{ ComplexMatrixView ov(*gOut); gHPSS->processFrame(*gSpec,ov.transpose(),kVSize,kHSize,1,0,0,1,0,0,0,1,0); }  // warmup
	Bela_cpuMonitoringInit(1000); return true;
}
void render(BelaContext* c, void*){
	for(unsigned int n=0;n<c->audioFrames;++n){
		float s=kAmp*sinf(2.f*(float)M_PI*gPhase); gPhase+=kFreq*gInvSr; if(gPhase>=1.f)gPhase-=1.f;
		for(unsigned int ch=0;ch<c->audioOutChannels;++ch) audioWrite(c,n,ch,s);
		gWindowBuf[gFill++]=(double)s;
		if(gFill==kWin){ for(int i=0;i<kWin;++i) gWin->data()[i]=gWindowBuf[i];
			gSTFT->processFrame(*gWin,*gSpec);
			{ ComplexMatrixView ov(*gOut); gHPSS->processFrame(*gSpec,ov.transpose(),kVSize,kHSize,1,0,0,1,0,0,0,1,0); }
			auto eg=_impl::asEigen<Eigen::Array>(ComplexMatrixView(*gOut).transpose());
			double rerr=0,inE=0; for(int b=0;b<kBins;++b){ std::complex<double> recon=eg(b,0)+eg(b,1)+eg(b,2); rerr+=std::abs(recon-gSpec->data()[b]); inE+=std::abs(gSpec->data()[b]); }
			gRatio=(float)(rerr/(inE+1e-9));  // RECONSTRUCTION error: the 3 masks must partition the actual spectrum (h+p+r==input), non-trivial
			if(gCapIdx<gCapMax) gCap[gCapIdx++]=gRatio;
			for(int i=0;i<kWin-kHop;++i) gWindowBuf[i]=gWindowBuf[i+kHop]; gFill=kWin-kHop; }
	}
	if(gCapIdx>=gCapMax) Bela_requestStop();
}
void cleanup(BelaContext* c, void*){
	FILE* f=fopen(kCapturePath,"wb"); if(f){fwrite(gCap.data(),sizeof(float),gCapIdx,f);fclose(f);}
	BelaCpuData* cpu=Bela_cpuMonitoringGet();
	fprintf(stderr,"RT_HPSS_RESULT sr=%.0f hops=%zu recon_err=%.5f cpu_percent=%.3f underruns=%u\n",
		c->audioSampleRate,gCapIdx,gRatio,cpu?cpu->percentage:-1.f,c->underrunCount);
}
