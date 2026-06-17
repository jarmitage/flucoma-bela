// flucoma-suite / KMeans — complete C++ API (FluidKMeans). Build a FluidDataSet, train(k), then
// vq()/getMeans(). Light TU (no FFT). Oracle: 6 points in two well-separated groups (near (0,0)
// and (10,10)) -> KMeans(k=2) assigns the 3 low points to one cluster, the 3 high to the other
// (groups not split), and the 2 centroids land at the group means (~0.33,0.33) and (~10.33,10.33).
#include <flucoma/algorithms/public/KMeans.hpp>
#include <flucoma/data/FluidDataSet.hpp>
#include <flucoma/data/TensorTypes.hpp>
#include <cmath>
#include <cstdio>
#include <string>
using namespace fluid; using namespace fluid::algorithm;
int main(){
  const fluid::index D=2, K=2;
  FluidDataSet<std::string,double,1> ds(D);
  double pts[6][2]={{0,0},{1,0},{0,1},{10,10},{11,10},{10,11}};
  for(int i=0;i<6;++i){ RealVector p(D); p.data()[0]=pts[i][0]; p.data()[1]=pts[i][1]; ds.add("p"+std::to_string(i), p); }
  KMeans km;
  km.train(ds, K, /*maxIter*/100, KMeans::InitMethod::randomSampling, /*seed*/0);
  int cl[6]; for(int i=0;i<6;++i){ RealVector p(D); p.data()[0]=pts[i][0]; p.data()[1]=pts[i][1]; cl[i]=(int)km.vq(p); }
  RealMatrix means(K,D); km.getMeans(means);
  // groups not split: low{0,1,2} same cluster, high{3,4,5} same, low!=high
  bool lowSame = (cl[0]==cl[1] && cl[1]==cl[2]);
  bool hiSame  = (cl[3]==cl[4] && cl[4]==cl[5]);
  bool sep     = (cl[0]!=cl[3]);
  // centroids: the one for the low group ~ (0.33,0.33), high ~ (10.33,10.33)
  int lowC=cl[0]; double lm0=means.data()[lowC*D+0], lm1=means.data()[lowC*D+1];
  int hiC=cl[3];  double hm0=means.data()[hiC*D+0],  hm1=means.data()[hiC*D+1];
  std::printf("KMEANS_RESULT assign=[%d%d%d|%d%d%d] lowSame=%d hiSame=%d sep=%d lowC=(%.2f,%.2f) hiC=(%.2f,%.2f)\n",
              cl[0],cl[1],cl[2],cl[3],cl[4],cl[5], lowSame,hiSame,sep, lm0,lm1, hm0,hm1);
  return 0;
}
