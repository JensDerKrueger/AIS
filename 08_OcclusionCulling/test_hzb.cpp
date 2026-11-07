#ifdef SOLUTION
#include "Reference/HZB.h"
#else
#include "HZB.h"
#endif
#include "ScreenProjection.h"
#include <cassert>
#include <cmath>
#include <iostream>
#include <random>

static float bruteMaximum(const DepthLevel& base, const ScreenBounds& box) {
  float result=0;
  for (int y=box.minY; y<=box.maxY; ++y) for (int x=box.minX; x<=box.maxX; ++x)
    result=std::max(result,base.depth[std::size_t(y)*base.width+x]);
  return result;
}

int main() {
  const DepthLevel odd{5,3,{0.1f,0.2f,0.3f,0.4f,0.5f,
                            0.6f,0.7f,0.8f,0.9f,0.1f,
                            0.2f,0.3f,0.4f,0.5f,1.0f}};
  const HZB levels=buildHZB(odd);
  assert(levels.size()==4);
  assert(levels[1].width==3 && levels[1].height==2);
  assert(levels[1].depth[0]==0.7f && levels[1].depth[2]==0.5f);
  assert(levels[1].depth[5]==1.0f);
  assert(levels.back().width==1 && levels.back().height==1 && levels.back().depth[0]==1.0f);
  assert(buildHZB({1,1,{0.4f}}).size()==1);
  assert(buildHZB({}).empty());
  assert(buildHZB({2,2,{0}}).empty());
  assert(isVisible({0,0,0,0,0.8f,false},{}));

  DepthLevel wall{8,8,std::vector<float>(64,0.25f)};
  HZB wallHZB=buildHZB(wall);
  const ScreenBounds behind{0,0,7,7,0.8f,false};
  assert(!isVisible(behind,wallHZB));
  assert(isVisible({0,0,7,7,0.25f,false},wallHZB)); // Self-occlusion must not discard the occluder.
  assert(isVisible({0,0,7,7,0.25f+depthBias*0.5f,false},wallHZB));
  assert(isVisible({0,0,7,7,0.8f,true},wallHZB));
  wall.depth[63]=1;
  assert(isVisible(behind,buildHZB(wall))); // A single hole must survive max reduction.
  wall.depth.assign(64,1);
  assert(isVisible(behind,buildHZB(wall))); // Previously hidden candidates recover in a new view.

  std::minstd_rand rng{42};
  for (int height=1; height<=17; ++height) for (int width=1; width<=19; ++width) {
    DepthLevel base{width,height,std::vector<float>(std::size_t(width)*height)};
    for (float& d : base.depth) d=float(rng()%1000)/1000;
    const HZB hzb=buildHZB(base);
    for (int trial=0; trial<100; ++trial) {
      int x0=int(rng()%width), x1=int(rng()%width), y0=int(rng()%height), y1=int(rng()%height);
      ScreenBounds box{std::min(x0,x1),std::min(y0,y1),std::max(x0,x1),std::max(y0,y1),
                        float(rng()%1000)/1000,false};
      const bool flatVisible=box.nearestDepth<=bruteMaximum(base,box)+depthBias;
      assert(!flatVisible || isVisible(box,hzb));
    }
  }

  const Mat4 vp=Mat4::perspective(60.0f,1.0f,0.5f,300.0f);
  assert(!projectAABB({{-1,-1,1},{1,1,2}},vp,100,100));
  assert(!projectAABB({{100,0,-3},{101,1,-2}},vp,100,100));
  const auto near=projectAABB({{-1,-1,-1},{1,1,-0.25f}},vp,100,100);
  assert(near && near->crossesNearPlane);
  const auto eye=projectAABB({{-1,-1,-1},{1,1,1}},vp,100,100);
  assert(eye && eye->crossesNearPlane);
  const auto ordinary=projectAABB({{-1,-1,-10},{1,1,-8}},vp,100,100);
  assert(ordinary && !ordinary->crossesNearPlane);
  assert(ordinary->minX<50 && ordinary->maxX>50 && ordinary->nearestDepth>0);
  assert(ordinary->maxX<100 && ordinary->maxY<100 && ordinary->minX>=0 && ordinary->minY>=0);
  const auto tiny=projectAABB({{-0.01f,-0.01f,-2},{0.01f,0.01f,-1}},vp,1,1);
  assert(tiny && tiny->minX==0 && tiny->maxX==0 && tiny->minY==0 && tiny->maxY==0);
  std::cout << "HZB: odd dimensions, max reduction, holes, self-depth, near-plane and 32,300 conservative rectangle tests passed\n";
}
