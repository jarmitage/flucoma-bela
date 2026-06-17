// flucoma-suite / OnsetFeature — complete C++ API exercise (FluidOnsetFeature,
// OnsetDetectionFunctions algorithm). Per-frame onset-detection function (internal FFT, spectral
// difference vs previous frames). Oracle: the silence->tone ONSET frame spikes the ODF well above
// steady-tone frames. onset >> steady.
#include <flucoma/algorithms/public/OnsetDetectionFunctions.hpp>
#include <flucoma/data/TensorTypes.hpp>
#include <cmath>
#include <cstdio>
#include <algorithm>
using namespace fluid; using namespace fluid::algorithm;
int main(){
  Allocator& alloc = FluidDefaultAllocator();
  const fluid::index win=1024, fft=1024, filt=5; const double sr=44100.0, freq=440.0;
  OnsetDetectionFunctions odf(win, filt, alloc);
  odf.init(win, fft, filt);
  RealVector frame(win);
  double onsetODF=0.0, steadyODF=0.0;
  const int nFrames=10, onsetFrame=4;       // frames 0..3 silence, 4 = onset, 5..9 steady tone
  for(int f=0; f<nFrames; ++f){
    bool tone = (f>=onsetFrame);
    for(fluid::index i=0;i<win;++i){
      double t=(double)(f*win+i)/sr;
      frame.data()[i] = tone ? 0.5*std::sin(2.0*M_PI*freq*t) : 0.0;
    }
    double v = odf.processFrame(frame, /*function*/0, filt, /*frameDelta*/0, alloc);
    if(f==onsetFrame) onsetODF = v;
    if(f>=onsetFrame+2) steadyODF = std::max(steadyODF, v);  // settled tone frames
    std::printf("  ODF frame=%d tone=%d val=%.4f\n", f, tone?1:0, v);
  }
  std::printf("ONSET_RESULT onset_odf=%.4f steady_odf=%.4f ratio=%.2f (expect onset >> steady)\n",
              onsetODF, steadyODF, steadyODF>1e-9?onsetODF/steadyODF:onsetODF);
  return 0;
}
