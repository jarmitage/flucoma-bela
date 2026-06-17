// flucoma-suite / MelBands — complete C++ API (FluidMelBands). STFT->mag->N mel band energies.
// Oracle: a 440 Hz tone -> the mel band whose range covers 440 dominates; a 4000 Hz tone -> a
// higher band dominates. host-judged: peak band index increases with frequency, each dominant.
#include <flucoma/algorithms/public/STFT.hpp>
#include <flucoma/algorithms/public/MelBands.hpp>
#include <flucoma/data/TensorTypes.hpp>
#include <flucoma/data/FluidTensor.hpp>
#include <cmath>
#include <cstdio>
using namespace fluid; using namespace fluid::algorithm;
static void mel_of(double freq, const char* tag){
  Allocator& alloc=FluidDefaultAllocator();
  const fluid::index win=1024,fft=1024,hop=512; const double sr=44100.0; const fluid::index nBins=fft/2+1, nBands=40;
  RealVector frame(win); for(fluid::index i=0;i<win;++i) frame.data()[i]=0.5*std::sin(2.0*M_PI*freq*(double)i/sr);
  STFT stft(win,fft,hop); FluidTensor<std::complex<double>,1> spec(nBins); stft.processFrame(frame,spec);
  RealVector mag(nBins); STFT::magnitude(spec,mag);
  MelBands mb(nBands,fft,alloc); mb.init(20.0, sr/2.0, nBands, nBins, sr, win, alloc);
  RealVector out(nBands); mb.processFrame(mag,out,/*magNorm*/false,/*usePower*/false,/*logOutput*/false,alloc);
  int peak=0; double pmax=-1; for(int k=0;k<nBands;++k){ double v=out.data()[k]; if(v>pmax){pmax=v;peak=k;} }
  std::printf("MEL_RESULT tag=%s freq=%.0f peak_band=%d peak_val=%.4f\n", tag, freq, peak, pmax);
}
int main(){ mel_of(440.0,"low"); mel_of(4000.0,"high"); return 0; }
