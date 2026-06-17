// flucoma-suite / MFCC — complete C++ API (FluidMFCC = MelBands(logOutput)->DCT chain).
// STFT->mag->MelBands(40,log)->DCT(40->13)->13 cepstral coeffs. Oracle (cepstral property): in
// the log domain, gain only shifts c0 (overall energy); the timbre-shape coeffs c1..12 are
// gain-INVARIANT. So a 0.5 vs 0.25 amp 440 sine: |dc0| is large, max|dc1..12| is tiny.
#include <flucoma/algorithms/public/STFT.hpp>
#include <flucoma/algorithms/public/MelBands.hpp>
#include <flucoma/algorithms/public/DCT.hpp>
#include <flucoma/data/TensorTypes.hpp>
#include <flucoma/data/FluidTensor.hpp>
#include <cmath>
#include <cstdio>
#include <algorithm>
using namespace fluid; using namespace fluid::algorithm;
static void mfcc_of(double amp, double out[13]){
  Allocator& alloc=FluidDefaultAllocator();
  const fluid::index win=1024,fft=1024,hop=512; const double sr=44100.0,freq=440.0;
  const fluid::index nBins=fft/2+1, nBands=40, nCoefs=13;
  RealVector frame(win); for(fluid::index i=0;i<win;++i) frame.data()[i]=amp*std::sin(2.0*M_PI*freq*(double)i/sr);
  STFT stft(win,fft,hop); FluidTensor<std::complex<double>,1> spec(nBins); stft.processFrame(frame,spec);
  RealVector mag(nBins); STFT::magnitude(spec,mag);
  MelBands mb(nBands,fft,alloc); mb.init(20.0,sr/2.0,nBands,nBins,sr,win,alloc);
  RealVector bands(nBands); mb.processFrame(mag,bands,false,false,/*logOutput*/true,alloc);
  DCT dct(nBands,nCoefs,alloc); dct.init(nBands,nCoefs,alloc);
  RealVector coefs(nCoefs); dct.processFrame(bands,coefs);
  for(int k=0;k<13;++k) out[k]=coefs.data()[k];
}
int main(){
  double a[13],b[13]; mfcc_of(0.5,a); mfcc_of(0.25,b);
  double dc0=std::fabs(a[0]-b[0]), dmax=0; for(int k=1;k<13;++k) dmax=std::max(dmax,std::fabs(a[k]-b[k]));
  std::printf("MFCC_RESULT n=13 c0_0.5=%.3f c0_0.25=%.3f d_c0=%.3f max_d_c1to12=%.4f (expect d_c0 large, shape gain-invariant)\n",
              a[0], b[0], dc0, dmax);
  return 0;
}
