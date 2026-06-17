// ml-flucoma / rt-spectralshape — FluidSpectralShape demonstrated in a REAL Bela render() on the
// EVL audio thread, with per-algo CPU perf. The RT challenge: flucoma processFrame takes an
// Allocator& for per-frame scratch; FluidDefaultAllocator is heap (malloc -> mode-switch, NOT
// RT-safe). RT-safe path: a foonathan static_allocator over a buffer preallocated in setup() —
// a stack allocator, LIFO-freed exactly as flucoma's ScopedEigenMap scratch unwinds per frame,
// so no syscall in render(). Oracle: EVL ISW=0 on bela-audio + correct centroid + CPU%.
#include <Bela.h>
#include <cmath>
#include <cstdio>
#include <vector>
#include <flucoma/data/FluidMemory.hpp>
#include <memory/static_allocator.hpp>   // foonathan; flucoma's <memory/...> include convention
#include <flucoma/algorithms/public/STFT.hpp>
#include <flucoma/algorithms/public/SpectralShape.hpp>
#include <flucoma/data/TensorTypes.hpp>
#include <flucoma/data/FluidTensor.hpp>

using namespace fluid;
using namespace fluid::algorithm;

static const int   kWin = 1024, kFFT = 1024, kHop = 512;
static const int   kBins = kFFT/2 + 1;
static const float kFreq = 440.f, kAmp = 0.5f, kSeconds = 5.f;
static const char* kCapturePath = "/root/Bela/projects/rt-spectralshape/capture.f32";

// preallocated RT-safe scratch allocator (256 KB; SpectralShape per-frame scratch is a few KB)
static foonathan::memory::static_allocator_storage<256*1024> gStorage;

static STFT*          gSTFT = nullptr;
static SpectralShape* gShape = nullptr;
static fluid::Allocator* gAlloc = nullptr;     // FallbackAllocator wrapping the static allocator
static FluidTensor<std::complex<double>,1>* gSpec = nullptr;
static RealVector *gWin=nullptr, *gMag=nullptr, *gOut=nullptr;

static float  gPhase = 0.f, gInvSr = 0.f;
static int    gFill = 0;
static std::vector<float> gCentroidCap;   // one centroid per hop; preallocated
static size_t gCapIdx = 0, gCapMax = 0;
static double gWindowBuf[kWin];

bool setup(BelaContext* context, void*)
{
	gInvSr = 1.f / context->audioSampleRate;
	static foonathan::memory::static_allocator sa{gStorage};
	static fluid::Allocator alloc{ foonathan::memory::allocator_reference<foonathan::memory::static_allocator>(sa) };
	gAlloc = &alloc;
	static STFT stft(kWin, kFFT, kHop);
	static SpectralShape shape(*gAlloc);
	static FluidTensor<std::complex<double>,1> spec(kBins);
	static RealVector win(kWin), mag(kBins), out(7);
	gSTFT=&stft; gShape=&shape; gSpec=&spec; gWin=&win; gMag=&mag; gOut=&out;
	gCapMax = (size_t)(context->audioSampleRate * kSeconds / kHop) + 1;
	gCentroidCap.assign(gCapMax, 0.f);
	// WARMUP off the RT path: run the chain once so static_allocator first-touch faults +
	// first-call init happen here, not on the first render() hop (else a startup underrun).
	for(int i=0;i<kWin;++i) gWin->data()[i] = 0.0;
	gSTFT->processFrame(*gWin, *gSpec);
	STFT::magnitude(*gSpec, *gMag);
	gShape->processFrame(*gMag, *gOut, context->audioSampleRate, 20.0,
	                     context->audioSampleRate/2, 95.0, false, false, *gAlloc);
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
			gShape->processFrame(*gMag, *gOut, context->audioSampleRate, 20.0,
			                     context->audioSampleRate/2, 95.0, false, false, *gAlloc);
			if(gCapIdx < gCapMax) gCentroidCap[gCapIdx++] = (float)gOut->data()[0];  // centroid
			// slide by hop (memory-only)
			for(int i=0;i<kWin-kHop;++i) gWindowBuf[i] = gWindowBuf[i+kHop];
			gFill = kWin - kHop;
		}
	}
	if(gCapIdx >= gCapMax) Bela_requestStop();
}

void cleanup(BelaContext* context, void*)
{
	FILE* f = fopen(kCapturePath, "wb");
	if(f){ fwrite(gCentroidCap.data(), sizeof(float), gCapIdx, f); fclose(f); }
	BelaCpuData* cpu = Bela_cpuMonitoringGet();
	float last = gCapIdx? gCentroidCap[gCapIdx-1] : -1.f;
	fprintf(stderr, "RT_SPECTRALSHAPE_RESULT sr=%.0f hops=%zu last_centroid=%.2f cpu_percent=%.3f underruns=%u\n",
		context->audioSampleRate, gCapIdx, last, cpu?cpu->percentage:-1.f, context->underrunCount);
}
