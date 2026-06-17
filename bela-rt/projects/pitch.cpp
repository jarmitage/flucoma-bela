// flucoma-suite / Pitch — complete C++ API exercise (FluidPitch, YINFFT algorithm).
// Chain: STFT(frame->complex) -> magnitude -> YINFFT.processFrame(mag -> [pitch, confidence]).
// Oracle: 440 Hz sine -> pitch ~= 440 Hz (host-judged), confidence printed.
#include <flucoma/algorithms/public/STFT.hpp>
#include <flucoma/algorithms/public/YINFFT.hpp>
#include <flucoma/data/TensorTypes.hpp>
#include <flucoma/data/FluidTensor.hpp>
#include <cmath>
#include <cstdio>
using namespace fluid; using namespace fluid::algorithm;
int main(){
  Allocator& alloc = FluidDefaultAllocator();
  const fluid::index win=1024, fft=1024, hop=512; const double sr=44100.0, freq=440.0;
  RealVector frame(win);
  for(fluid::index i=0;i<win;++i) frame.data()[i]=0.5*std::sin(2.0*M_PI*freq*(double)i/sr);
  STFT stft(win,fft,hop); fluid::index nBins=fft/2+1;
  FluidTensor<std::complex<double>,1> spec(nBins); stft.processFrame(frame, spec);
  RealVector mag(nBins); STFT::magnitude(spec, mag);
  YINFFT yin(nBins, alloc);
  RealVector out(2);
  yin.processFrame(mag, out, /*minFreq*/60.0, /*maxFreq*/sr/2.0, sr, alloc);
  std::printf("PITCH_RESULT freq=%.0f pitch=%.3f confidence=%.4f\n", freq, out.data()[0], out.data()[1]);
  return 0;
}
