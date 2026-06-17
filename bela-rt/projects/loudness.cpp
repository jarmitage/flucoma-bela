// flucoma-suite / Loudness — complete C++ API exercise (FluidLoudness, Loudness algorithm).
// Takes an audio frame -> [loudness (LUFS-ish), truePeak dB]. Oracle (exact, weighting off):
// a 0.5-amplitude sine -> peak = 20log10(0.5) = -6.02 dB; loudness = -0.691+10log10(0.5^2/2)
// = -9.72 LUFS. Both host-judged.
#include <flucoma/algorithms/public/Loudness.hpp>
#include <flucoma/data/TensorTypes.hpp>
#include <cmath>
#include <cstdio>
using namespace fluid; using namespace fluid::algorithm;
int main(){
  Allocator& alloc = FluidDefaultAllocator();
  const fluid::index size=1024; const double sr=44100.0, freq=440.0, amp=0.5;
  Loudness loud(size, alloc);
  loud.init(size, sr, alloc);
  RealVector frame(size), out(2);
  for(fluid::index i=0;i<size;++i) frame.data()[i]=amp*std::sin(2.0*M_PI*freq*(double)i/sr);
  loud.processFrame(frame, out, /*weighting*/false, /*truePeak*/true, alloc);
  std::printf("LOUDNESS_RESULT amp=%.2f loudness=%.3f peak=%.3f expect_loudness~-9.72 expect_peak~-6.02\n",
              amp, out.data()[0], out.data()[1]);
  return 0;
}
