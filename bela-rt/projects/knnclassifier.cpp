// flucoma-suite / KNNClassifier — complete C++ API (FluidKNNClassifier). Build a KDTree from points
// + a LabelSet (id->class), predict() = majority label of k nearest. Oracle: low-group points
// labeled "A", high-group "B"; a query near (0,0) classifies "A", near (10,10) classifies "B".
#include <flucoma/algorithms/public/KDTree.hpp>
#include <flucoma/algorithms/public/KNNClassifier.hpp>
#include <flucoma/data/FluidDataSet.hpp>
#include <flucoma/data/TensorTypes.hpp>
#include <cstdio>
#include <string>
using namespace fluid; using namespace fluid::algorithm;
int main(){
  Allocator& alloc=FluidDefaultAllocator();
  const fluid::index D=2;
  FluidDataSet<std::string,double,1> ds(D);
  FluidDataSet<std::string,std::string,1> labels(1);
  double pts[6][2]={{0,0},{1,0},{0,1},{10,10},{11,10},{10,11}};
  const char* lab[6]={"A","A","A","B","B","B"};
  for(int i=0;i<6;++i){
    RealVector p(D); p.data()[0]=pts[i][0]; p.data()[1]=pts[i][1]; ds.add("p"+std::to_string(i), p);
    FluidTensor<std::string,1> lv(1); lv.data()[0]=lab[i]; labels.add("p"+std::to_string(i), lv);
  }
  KDTree tree(ds);
  KNNClassifier knn;
  auto classify=[&](double x,double y)->std::string{
    RealVector q(D); q.data()[0]=x; q.data()[1]=y;
    return knn.predict(tree, q, labels, /*k*/3, /*weighted*/false, alloc);
  };
  std::string cLo=classify(0.1,0.1), cHi=classify(10.1,10.1);
  std::printf("KNNCLASS_RESULT q_low->%s q_high->%s (expect A, B)\n", cLo.c_str(), cHi.c_str());
  return 0;
}
