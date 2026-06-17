// flucoma-suite / AmpFeature — complete C++ API exercise (FluidAmpFeature, Envelope algorithm).
// Envelope::processSample returns (fast - slow) dB envelope difference = a transient / amplitude-
// CHANGE detector (NOT absolute level). Oracle: a silence->sine amplitude STEP makes (fast-slow)
// spike strongly positive at the onset; the steady tail settles to a small value. step >> steady.
#include <flucoma/algorithms/public/Envelope.hpp>
#include <cmath>
#include <cstdio>
#include <algorithm>
using namespace fluid; using namespace fluid::algorithm;
int main(){
  const double sr=44100.0, freq=440.0, floor=-144.0, hiPass=85.0;
  Envelope env; env.init(floor, hiPass);
  const int sil=(int)(0.20*sr), tone=(int)(0.30*sr);
  double onsetPeak=0.0, steadyPeak=0.0;
  for(int i=0;i<sil+tone;++i){
    double amp = (i>=sil) ? 0.5 : 0.0;           // silence -> 0.5 sine STEP at i=sil
    double in = amp*std::sin(2.0*M_PI*freq*(double)i/sr);
    double v = env.processSample(in, floor, /*fastRU*/10,/*slowRU*/2205,/*fastRD*/10,/*slowRD*/2205, hiPass);
    if(i>=sil && i<sil+(int)(0.05*sr)) onsetPeak = std::max(onsetPeak, v);   // first 50ms after step
    if(i>=sil+(int)(0.20*sr))          steadyPeak= std::max(steadyPeak, v);  // settled tail
  }
  std::printf("AMP_RESULT onset_peak=%.3f steady_peak=%.3f ratio=%.2f (expect onset >> steady)\n",
              onsetPeak, steadyPeak, steadyPeak>1e-6?onsetPeak/steadyPeak:onsetPeak);
  return 0;
}
