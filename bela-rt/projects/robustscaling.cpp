// flucoma-suite / RobustScale — complete C++ API (FluidRobustScale, RobustScaling). Fits median +
// inter-percentile range (low/high pctiles), maps out=(in-median)/IQR. Light TU (RealMatrix).
// Oracle: a symmetric dataset [1..5] -> the MEDIAN (3) maps to ~0, and output is monotonic in input
// (robust center at 0; outliers don't move the median like mean/std would).
#include <flucoma/algorithms/public/RobustScaling.hpp>
#include <flucoma/data/TensorTypes.hpp>
#include <flucoma/data/FluidTensor.hpp>
#include <cmath>
#include <cstdio>
using namespace fluid; using namespace fluid::algorithm;
int main(){
  const int N=5, D=1;
  RealMatrix data(N,D);
  double vals[N]={1,2,3,4,5};
  for(int r=0;r<N;++r) data.data()[r]=vals[r];
  RobustScaling rs;
  rs.init(/*low pct*/25.0, /*high pct*/75.0, data);
  double out[N]; bool mono=true;
  for(int r=0;r<N;++r){ RealVector o(D); rs.processFrame(data.row(r), o, false); out[r]=o.data()[0]; if(r>0 && out[r]<=out[r-1]) mono=false; }
  double medErr=std::fabs(out[2]);   // value 3 = the median -> expect ~0
  std::printf("ROBUST_RESULT median_out=%.4f (expect ~0) monotonic=%d out=[%.2f %.2f %.2f %.2f %.2f]\n",
              out[2], mono?1:0, out[0],out[1],out[2],out[3],out[4]);
  (void)medErr;
  return 0;
}
