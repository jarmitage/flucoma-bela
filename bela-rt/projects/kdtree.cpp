// flucoma-suite / KDTree — complete C++ API (FluidKDTree). Build from a FluidDataSet, kNearest()
// query. Oracle (exact NN): 6 points in two groups (near (0,0) and (10,10)); a query at (0.1,0.1)
// returns a LOW-group point as nearest (small dist); a query at (10.1,10.1) returns a HIGH-group
// point. host-judged: each query's nearest id is in the right group + dist is small.
#include <flucoma/algorithms/public/KDTree.hpp>
#include <flucoma/data/FluidDataSet.hpp>
#include <flucoma/data/TensorTypes.hpp>
#include <cmath>
#include <cstdio>
#include <string>
using namespace fluid; using namespace fluid::algorithm;
int main(){
  Allocator& alloc=FluidDefaultAllocator();
  const fluid::index D=2;
  FluidDataSet<std::string,double,1> ds(D);
  double pts[6][2]={{0,0},{1,0},{0,1},{10,10},{11,10},{10,11}};
  for(int i=0;i<6;++i){ RealVector p(D); p.data()[0]=pts[i][0]; p.data()[1]=pts[i][1]; ds.add("p"+std::to_string(i), p); }
  KDTree tree(ds);
  auto query=[&](double x,double y, std::string& id, double& dist){
    RealVector q(D); q.data()[0]=x; q.data()[1]=y;
    auto r = tree.kNearest(q, 1, 0, alloc);     // (dists, ids)
    dist = r.first[0]; id = *r.second[0];
  };
  std::string idLo,idHi; double dLo,dHi;
  query(0.1,0.1, idLo, dLo);     // expect a low-group point (p0/p1/p2), small dist
  query(10.1,10.1, idHi, dHi);   // expect a high-group point (p3/p4/p5)
  bool loOK=(idLo=="p0"||idLo=="p1"||idLo=="p2") && dLo<1.0;
  bool hiOK=(idHi=="p3"||idHi=="p4"||idHi=="p5") && dHi<1.0;
  std::printf("KDTREE_RESULT q(0.1,0.1)->id=%s dist=%.3f q(10.1,10.1)->id=%s dist=%.3f loOK=%d hiOK=%d\n",
              idLo.c_str(), dLo, idHi.c_str(), dHi, loOK, hiOK);
  return 0;
}
