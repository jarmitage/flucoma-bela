// ml-flucoma / rt-audiotransport — FluidAudioTransport in render(): optimal-transport morph between
// two input frames (440 & 880 tones) at weight 0.5 per hop. Oracle: ISW=0, underruns=0; finite morph.
#include <Bela.h>
#include <cmath>
#include <cstdio>
#include <vector>
#include <flucoma/data/FluidMemory.hpp>
#include <memory/static_allocator.hpp>
#include <flucoma/algorithms/public/AudioTransport.hpp>
#include <flucoma/data/TensorTypes.hpp>
#include <flucoma/data/FluidTensor.hpp>
using namespace fluid; using namespace fluid::algorithm;
static const int kWin=1024,kFFT=1024,kHop=512,kBins=kFFT/2+1;
static const float kAmp=0.5f,kSeconds=5.f;
static const char* kCapturePath="/root/Bela/projects/rt-audiotransport/capture.f32";
static foonathan::memory::static_allocator_storage<512*1024> gStorage;
static AudioTransport* gAT=nullptr; static fluid::Allocator* gAlloc=nullptr; static RealVector *gIn1=nullptr,*gIn2=nullptr; static RealMatrix* gOut=nullptr;
static float gP1=0.f,gP2=0.f,gInvSr=0.f; static int gFill=0; static float gOutEnergy=0; static double gB1[kWin],gB2[kWin];
static std::vector<float> gCap; static size_t gCapIdx=0,gCapMax=0;
bool setup(BelaContext* c, void*){
	gInvSr=1.f/c->audioSampleRate;
	static foonathan::memory::static_allocator sa{gStorage};
	static fluid::Allocator alloc{ foonathan::memory::allocator_reference<foonathan::memory::static_allocator>(sa) }; gAlloc=&alloc;
	static AudioTransport at(kFFT,*gAlloc); at.init(kWin,kFFT,kHop);
	static RealVector in1(kWin),in2(kWin); static RealMatrix out(2,kWin);
	gAT=&at; gIn1=&in1; gIn2=&in2; gOut=&out;
	gCapMax=(size_t)(c->audioSampleRate*kSeconds/kHop)+1; gCap.assign(gCapMax,0.f);
	for(int i=0;i<kWin;++i){ gIn1->data()[i]=0; gIn2->data()[i]=0; }
	{ RealMatrixView ov(*gOut); gAT->processFrame(*gIn1,*gIn2,0.5,ov,*gAlloc); }
	Bela_cpuMonitoringInit(1000); return true;
}
void render(BelaContext* c, void*){
	for(unsigned int n=0;n<c->audioFrames;++n){
		float t1=kAmp*sinf(2.f*(float)M_PI*gP1); gP1+=440.f*gInvSr; if(gP1>=1.f)gP1-=1.f;
		float t2=kAmp*sinf(2.f*(float)M_PI*gP2); gP2+=880.f*gInvSr; if(gP2>=1.f)gP2-=1.f;
		for(unsigned int ch=0;ch<c->audioOutChannels;++ch) audioWrite(c,n,ch,t1);
		gB1[gFill]=(double)t1; gB2[gFill]=(double)t2; gFill++;
		if(gFill==kWin){ for(int i=0;i<kWin;++i){ gIn1->data()[i]=gB1[i]; gIn2->data()[i]=gB2[i]; }
			RealMatrixView ov(*gOut); gAT->processFrame(*gIn1,*gIn2,0.5,ov,*gAlloc);
			double e=0; for(int i=0;i<kWin;++i) e+=std::fabs(gOut->data()[i]); gOutEnergy=(float)e;  // row0 = morphed audio frame
			if(gCapIdx<gCapMax) gCap[gCapIdx++]=gOutEnergy;
			for(int i=0;i<kWin-kHop;++i){ gB1[i]=gB1[i+kHop]; gB2[i]=gB2[i+kHop]; } gFill=kWin-kHop; }
	}
	if(gCapIdx>=gCapMax) Bela_requestStop();
}
void cleanup(BelaContext* c, void*){
	FILE* f=fopen(kCapturePath,"wb"); if(f){fwrite(gCap.data(),sizeof(float),gCapIdx,f);fclose(f);}
	BelaCpuData* cpu=Bela_cpuMonitoringGet();
	fprintf(stderr,"RT_AUDIOTRANSPORT_RESULT sr=%.0f hops=%zu morph_energy=%.3f cpu_percent=%.3f underruns=%u\n",
		c->audioSampleRate,gCapIdx,gOutEnergy,cpu?cpu->percentage:-1.f,c->underrunCount);
}
