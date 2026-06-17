// flucoma-suite / SpectralShape — complete C++ API exercise on the native-aarch64 Gem build.
// FluidSpectralShape (roadmap: FlucomaBelaTests, one of the 4 started RT descriptors).
// Chain (mirrors SpectralShapeClient): STFT.processFrame(audio frame -> complex spectrum) ->
// STFT::magnitude(complex -> magnitude) -> SpectralShape.processFrame(mag -> 7 stats).
// Oracle: a 440 Hz sine -> spectral CENTROID ~= 440 Hz (host-judged), all 7 outputs printed.
#include <flucoma/algorithms/public/STFT.hpp>
#include <flucoma/algorithms/public/SpectralShape.hpp>
#include <flucoma/data/TensorTypes.hpp>
#include <flucoma/data/FluidTensor.hpp>
#include <cmath>
#include <cstdio>
using namespace fluid;
using namespace fluid::algorithm;

int main()
{
  Allocator& alloc = FluidDefaultAllocator();
  const fluid::index winSize = 1024, fftSize = 1024, hopSize = 512;
  const double sr = 44100.0, freq = 440.0;

  // a windowed-length frame of a 440 Hz sine
  RealVector frame(winSize);
  for (fluid::index i = 0; i < winSize; ++i)
    frame.data()[i] = 0.5 * std::sin(2.0 * M_PI * freq * (double) i / sr);

  // STFT: real frame -> complex spectrum (fftSize/2+1 bins)
  STFT stft(winSize, fftSize, hopSize);
  fluid::index nBins = fftSize / 2 + 1;
  FluidTensor<std::complex<double>, 1> spec(nBins);
  stft.processFrame(frame, spec);

  // complex -> magnitude
  RealVector mag(nBins);
  STFT::magnitude(spec, mag);

  // SpectralShape: full API — construct, process with ALL params, read ALL 7 outputs
  SpectralShape shape(alloc);
  RealVector out(7);
  shape.processFrame(mag, out,
                     sr,        // sampleRate
                     /*minFreq*/   20.0,
                     /*maxFreq*/   sr / 2.0,
                     /*rolloffTarget*/ 95.0,
                     /*logFreq*/   false,
                     /*usePower*/  false,
                     alloc);

  // FluCoMa SpectralShape output order: centroid, spread, skewness, kurtosis, rolloff, flatness, crest
  double* o = out.data();
  std::printf("SS_RESULT freq=%.0f centroid=%.3f spread=%.3f skewness=%.3f kurtosis=%.3f "
              "rolloff=%.3f flatness=%.6f crest=%.3f\n",
              freq, o[0], o[1], o[2], o[3], o[4], o[5], o[6]);
  return 0;
}
