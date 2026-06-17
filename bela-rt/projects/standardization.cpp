// flucoma-suite / Standardize — complete C++ API (FluidStandardize, Standardization). Fits per-dim
// mean+std (population), maps to zero-mean/unit-variance. Light TU (RealMatrix/Eigen). Oracle
// (exact): standardizing the fit dataset -> each output column has mean 0 and std 1.
#include <flucoma/algorithms/public/Standardization.hpp>
#include <flucoma/data/TensorTypes.hpp>
#include <flucoma/data/FluidTensor.hpp>
#include <cmath>
#include <cstdio>
#include <algorithm>
using namespace fluid; using namespace fluid::algorithm;
int main(){
  const int N=4, D=2;
  RealMatrix data(N,D);
  double vals[N][D]={{1,10},{2,20},{3,30},{4,40}};
  for(int r=0;r<N;++r) for(int c=0;c<D;++c) data.data()[r*D+c]=vals[r][c];
  Standardization st;
  st.init(data);                                   // fit per-col mean/std
  // standardize all rows, collect outputs
  double outm[N][D];
  for(int r=0;r<N;++r){ RealVector o(D); st.processFrame(data.row(r), o, false); for(int c=0;c<D;++c) outm[r][c]=o.data()[c]; }
  // verify each output column: mean ~0, std ~1
  double maxMean=0, maxStdErr=0;
  for(int c=0;c<D;++c){
    double m=0; for(int r=0;r<N;++r) m+=outm[r][c]; m/=N;
    double v=0; for(int r=0;r<N;++r) v+=(outm[r][c]-m)*(outm[r][c]-m); v/=N;
    maxMean=std::max(maxMean,std::fabs(m)); maxStdErr=std::max(maxStdErr,std::fabs(std::sqrt(v)-1.0));
  }
  std::printf("STD_RESULT cols=%d max_|col_mean|=%.2e max_|col_std-1|=%.2e (expect ~0 each: zero-mean/unit-var)\n",
              D, maxMean, maxStdErr);
  return 0;
}
