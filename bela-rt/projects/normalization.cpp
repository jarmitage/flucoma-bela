// flucoma-suite / Normalize — complete C++ API (FluidNormalize, Normalization). Fits a dataset's
// per-dim min/max, maps to a target range. Light TU (no FFT — RealMatrix/Eigen only). Oracle
// (exact null-test): fit a known 3x2 dataset to [0,1] -> the per-dim min row maps to 0, max row
// to 1, the midpoint to 0.5, each dimension independently.
#include <flucoma/algorithms/public/Normalization.hpp>
#include <flucoma/data/TensorTypes.hpp>
#include <flucoma/data/FluidTensor.hpp>
#include <cmath>
#include <cstdio>
#include <algorithm>
using namespace fluid; using namespace fluid::algorithm;
int main(){
  // dataset: dim0 in [10,20], dim1 in [100,300]; rows = min, mid, max
  RealMatrix data(3,2);
  double vals[3][2]={{10,100},{15,200},{20,300}};
  for(int r=0;r<3;++r) for(int c=0;c<2;++c) data.data()[r*2+c]=vals[r][c];
  Normalization norm;
  norm.init(0.0, 1.0, data);                       // fit to [0,1] from the dataset
  double maxerr=0; double exp[3][2]={{0,0},{0.5,0.5},{1,1}};
  for(int r=0;r<3;++r){
    RealVector out(2);
    norm.processFrame(data.row(r), out, /*inverse*/false);
    for(int c=0;c<2;++c) maxerr=std::max(maxerr, std::fabs(out.data()[c]-exp[r][c]));
    std::printf("  NORM row%d in=(%.0f,%.0f) out=(%.4f,%.4f) expect=(%.1f,%.1f)\n",
                r, vals[r][0], vals[r][1], out.data()[0], out.data()[1], exp[r][0], exp[r][1]);
  }
  std::printf("NORM_RESULT max_abs_err=%.2e (expect ~0: min->0, mid->0.5, max->1 per dim)\n", maxerr);
  return 0;
}
