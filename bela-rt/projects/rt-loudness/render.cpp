// ml-flucoma / rt-loudness — FluidLoudness in a REAL Bela render() on the EVL audio thread, per-algo
// CPU. Loudness takes the audio frame directly (no STFT) -> [loudness LUFS-ish, truePeak dB]. RT
// pattern: static_allocator preallocated in setup() + setup warmup; window-accumulate -> per-hop
// processFrame -> capture loudness. Oracle: ISW=0, underruns=0, loudness ~= -9.7 / peak ~= -6 dB
// on the 0.5-amp 440 sine. Built -O2 via matched-llvm@15 distcc.
#include <Bela.h>
#include <cmath>
#include <cstdio>
#include <vector>
#include <flucoma/data/FluidMemory.hpp>
#include <memory/static_allocator.hpp>
#include <flucoma/algorithms/public/Loudness.hpp>
#include <flucoma/data/TensorTypes.hpp>
#include <flucoma/data/FluidTensor.hpp>

using namespace fluid;
using namespace fluid::algorithm;

static const int   kWin = 1024, kHop = 512;
static const float kFreq = 440.f, kAmp = 0.5f, kSeconds = 5.f;
static const char* kCapturePath = "/root/Bela/projects/rt-loudness/capture.f32";

static foonathan::memory::static_allocator_storage<256*1024> gStorage;
static Loudness* gLoud = nullptr;
static fluid::Allocator* gAlloc = nullptr;
static RealVector *gWin=nullptr, *gOut=nullptr;

static float  gPhase = 0.f, gInvSr = 0.f;
static int    gFill = 0;
static std::vector<float> gLoudCap;
static size_t gCapIdx = 0, gCapMax = 0;
static float  gLastPeak = 0.f;
static double gWindowBuf[kWin];

bool setup(BelaContext* context, void*)
{
	gInvSr = 1.f / context->audioSampleRate;
	static foonathan::memory::static_allocator sa{gStorage};
	static fluid::Allocator alloc{ foonathan::memory::allocator_reference<foonathan::memory::static_allocator>(sa) };
	gAlloc = &alloc;
	static Loudness loud(kWin, *gAlloc);
	loud.init(kWin, context->audioSampleRate, *gAlloc);
	static RealVector win(kWin), out(2);
	gLoud=&loud; gWin=&win; gOut=&out;
	gCapMax = (size_t)(context->audioSampleRate * kSeconds / kHop) + 1;
	gLoudCap.assign(gCapMax, 0.f);
	// warmup off the RT path
	for(int i=0;i<kWin;++i) gWin->data()[i] = 0.0;
	gLoud->processFrame(*gWin, *gOut, false, false, *gAlloc);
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
			gLoud->processFrame(*gWin, *gOut, /*weighting*/false, /*truePeak*/false, *gAlloc);
			if(gCapIdx < gCapMax) gLoudCap[gCapIdx++] = (float)gOut->data()[0];   // loudness
			gLastPeak = (float)gOut->data()[1];
			for(int i=0;i<kWin-kHop;++i) gWindowBuf[i] = gWindowBuf[i+kHop];
			gFill = kWin - kHop;
		}
	}
	if(gCapIdx >= gCapMax) Bela_requestStop();
}

void cleanup(BelaContext* context, void*)
{
	FILE* f = fopen(kCapturePath, "wb");
	if(f){ fwrite(gLoudCap.data(), sizeof(float), gCapIdx, f); fclose(f); }
	BelaCpuData* cpu = Bela_cpuMonitoringGet();
	float last = gCapIdx? gLoudCap[gCapIdx-1] : -1.f;
	fprintf(stderr, "RT_LOUDNESS_RESULT sr=%.0f hops=%zu last_loudness=%.2f last_peak=%.2f cpu_percent=%.3f underruns=%u\n",
		context->audioSampleRate, gCapIdx, last, gLastPeak, cpu?cpu->percentage:-1.f, context->underrunCount);
}
