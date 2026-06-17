// ml-flucoma / rt-pitch — FluidPitch (YINFFT) in a REAL Bela render() on the EVL audio thread,
// with per-algo CPU perf. Same proven RT pattern as rt-spectralshape: a foonathan static_allocator
// preallocated in setup() (RT-safe, no malloc in render), STFT window accumulate -> per-hop
// YINFFT.processFrame -> [pitch, confidence] captured. Oracle: bela-audio ISW=0, underruns=0,
// detected pitch ~= 440 Hz on the 440 sine. Built -O2 via the matched-llvm@15 distcc path.
#include <Bela.h>
#include <cmath>
#include <cstdio>
#include <vector>
#include <flucoma/data/FluidMemory.hpp>
#include <memory/static_allocator.hpp>   // foonathan; flucoma's <memory/...> include convention
#include <flucoma/algorithms/public/STFT.hpp>
#include <flucoma/algorithms/public/YINFFT.hpp>
#include <flucoma/data/TensorTypes.hpp>
#include <flucoma/data/FluidTensor.hpp>

using namespace fluid;
using namespace fluid::algorithm;

static const int   kWin = 1024, kFFT = 1024, kHop = 512;
static const int   kBins = kFFT/2 + 1;
static const float kFreq = 440.f, kAmp = 0.5f, kSeconds = 5.f;
static const char* kCapturePath = "/root/Bela/projects/rt-pitch/capture.f32";

static foonathan::memory::static_allocator_storage<256*1024> gStorage;

static STFT*   gSTFT = nullptr;
static YINFFT* gYin = nullptr;
static fluid::Allocator* gAlloc = nullptr;
static FluidTensor<std::complex<double>,1>* gSpec = nullptr;
static RealVector *gWin=nullptr, *gMag=nullptr, *gOut=nullptr;

static float  gPhase = 0.f, gInvSr = 0.f;
static int    gFill = 0;
static std::vector<float> gPitchCap;        // one [pitch] per hop; preallocated
static size_t gCapIdx = 0, gCapMax = 0;
static float  gLastConf = 0.f;
static double gWindowBuf[kWin];

bool setup(BelaContext* context, void*)
{
	gInvSr = 1.f / context->audioSampleRate;
	static foonathan::memory::static_allocator sa{gStorage};
	static fluid::Allocator alloc{ foonathan::memory::allocator_reference<foonathan::memory::static_allocator>(sa) };
	gAlloc = &alloc;
	static STFT stft(kWin, kFFT, kHop);
	static YINFFT yin(kBins, *gAlloc);
	static FluidTensor<std::complex<double>,1> spec(kBins);
	static RealVector win(kWin), mag(kBins), out(2);
	gSTFT=&stft; gYin=&yin; gSpec=&spec; gWin=&win; gMag=&mag; gOut=&out;
	gCapMax = (size_t)(context->audioSampleRate * kSeconds / kHop) + 1;
	gPitchCap.assign(gCapMax, 0.f);
	// WARMUP off the RT path: run the full chain once so first-touch page faults on the
	// static_allocator buffer + any first-call init happen here, not on the first render() hop
	// (that first-hop fault was a startup underrun). Keeps render() steady-state from block 0.
	for(int i=0;i<kWin;++i) gWin->data()[i] = 0.0;
	gSTFT->processFrame(*gWin, *gSpec);
	STFT::magnitude(*gSpec, *gMag);
	gYin->processFrame(*gMag, *gOut, 60.0, context->audioSampleRate/2.0, context->audioSampleRate, *gAlloc);
	Bela_cpuMonitoringInit(1000);
	return true;
}

void render(BelaContext* context, void*)
{
	for(unsigned int n = 0; n < context->audioFrames; ++n) {
		float s = kAmp * sinf(2.f * (float)M_PI * gPhase);
		gPhase += kFreq * gInvSr; if(gPhase >= 1.f) gPhase -= 1.f;
		for(unsigned int ch = 0; ch < context->audioOutChannels; ++ch) audioWrite(context, n, ch, s);
		gWindowBuf[gFill++] = (double)s;
		if(gFill == kWin) {
			for(int i=0;i<kWin;++i) gWin->data()[i] = gWindowBuf[i];
			gSTFT->processFrame(*gWin, *gSpec);
			STFT::magnitude(*gSpec, *gMag);
			gYin->processFrame(*gMag, *gOut, 60.0, context->audioSampleRate/2.0,
			                   context->audioSampleRate, *gAlloc);
			if(gCapIdx < gCapMax) gPitchCap[gCapIdx++] = (float)gOut->data()[0];   // pitch
			gLastConf = (float)gOut->data()[1];
			for(int i=0;i<kWin-kHop;++i) gWindowBuf[i] = gWindowBuf[i+kHop];
			gFill = kWin - kHop;
		}
	}
	if(gCapIdx >= gCapMax) Bela_requestStop();
}

void cleanup(BelaContext* context, void*)
{
	FILE* f = fopen(kCapturePath, "wb");
	if(f){ fwrite(gPitchCap.data(), sizeof(float), gCapIdx, f); fclose(f); }
	BelaCpuData* cpu = Bela_cpuMonitoringGet();
	float last = gCapIdx? gPitchCap[gCapIdx-1] : -1.f;
	fprintf(stderr, "RT_PITCH_RESULT sr=%.0f hops=%zu last_pitch=%.2f last_conf=%.3f cpu_percent=%.3f underruns=%u\n",
		context->audioSampleRate, gCapIdx, last, gLastConf, cpu?cpu->percentage:-1.f, context->underrunCount);
}
