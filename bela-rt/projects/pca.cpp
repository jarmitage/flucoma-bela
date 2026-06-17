// flucoma-suite / PCA — complete C++ API (FluidPCA). init(dataset) fits bases/variances;
// process(in,out,k) projects to k PCs + returns the FRACTION of variance explained. Oracle (exact):
// perfectly collinear data (y=2x) has variance along ONE axis -> 1 principal component explains
// ~100% of the variance (fracVar ~= 1.0); the 2D->1D projection loses nothing.
#include <flucoma/algorithms/public/PCA.hpp>
#include <flucoma/data/TensorTypes.hpp>
#include <flucoma/data/FluidTensor.hpp>
#include <cmath>
#include <cstdio>
using namespace fluid; using namespace fluid::algorithm;
int main(){
  const int N=5, D=2;
  RealMatrix data(N,D);
  double v[N][2]={{1,2},{2,4},{3,6},{4,8},{5,10}};   // exactly collinear (y=2x)
  for(int r=0;r<N;++r){ data.data()[r*D]=v[r][0]; data.data()[r*D+1]=v[r][1]; }
  PCA pca; pca.init(data);
  RealMatrix out(N,1);
  double fracVar = pca.process(data, out, /*k*/1, /*whiten*/false);
  std::printf("PCA_RESULT fracVar_1pc=%.6f (expect ~1.0: collinear data, 1 PC explains all variance)\n", fracVar);
  return 0;
}
