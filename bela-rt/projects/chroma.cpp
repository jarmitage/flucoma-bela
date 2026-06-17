// flucoma-suite / Chroma — complete C++ API (FluidChroma, ChromaFilterBank). STFT->mag->12 chroma
// pitch classes. Oracle: a 440 Hz tone (A4, ref=440) -> ONE dominant chroma bin (the A class);
// a 523.25 Hz tone (C5) -> a DIFFERENT dominant bin. host-judged: 440 peak-bin != 523 peak-bin,
// each clearly dominant.
#include <flucoma/algorithms/public/STFT.hpp>
#include <flucoma/algorithms/public/ChromaFilterBank.hpp>
#include <flucoma/data/TensorTypes.hpp>
#include <flucoma/data/FluidTensor.hpp>
#include <cmath>
#include <cstdio>
using namespace fluid; using namespace fluid::algorithm;
static void chroma_of(double freq, const char* tag){
  Allocator& alloc=FluidDefaultAllocator();
  const fluid::index win=1024,fft=1024,hop=512; const double sr=44100.0; const fluid::index nBins=fft/2+1, nChroma=12;
  RealVector frame(win); for(fluid::index i=0;i<win;++i) frame.data()[i]=0.5*std::sin(2.0*M_PI*freq*(double)i/sr);
  STFT stft(win,fft,hop); FluidTensor<std::complex<double>,1> spec(nBins); stft.processFrame(frame,spec);
  RealVector mag(nBins); STFT::magnitude(spec,mag);
  ChromaFilterBank ch(nBins,fft,alloc); ch.init(nChroma,nBins,440.0,sr,alloc);
  RealVector out(nChroma); ch.processFrame(mag,out,0,-1,0);
  int peak=0; double pmax=-1,sum=0; for(int k=0;k<nChroma;++k){ double v=out.data()[k]; sum+=v; if(v>pmax){pmax=v;peak=k;} }
  std::printf("CHROMA_RESULT tag=%s freq=%.2f peak_bin=%d peak_frac=%.3f\n", tag, freq, peak, sum>0?pmax/sum:0);
}
int main(){ chroma_of(440.0,"A4"); chroma_of(523.25,"C5"); return 0; }
