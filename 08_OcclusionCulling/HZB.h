#pragma once

#include "HZBTypes.h"
#include <algorithm>
#include <utility>

inline HZB buildHZB(const DepthLevel& base) {
  if (base.width <= 0 || base.height <= 0 ||
      base.depth.size() != std::size_t(base.width)*std::size_t(base.height)) return {};
  HZB result{base};
  while (result.back().width > 1 || result.back().height > 1) {
    const DepthLevel& previous = result.back();
    DepthLevel next;
    next.width = (previous.width+1)/2;
    next.height = (previous.height+1)/2;
    next.depth.resize(std::size_t(next.width)*next.height);
    for (int y=0; y<next.height; ++y) for (int x=0; x<next.width; ++x) {
      float farthest = 0;
      for (int dy=0; dy<2; ++dy) for (int dx=0; dx<2; ++dx) {
        const int px=2*x+dx, py=2*y+dy;
        if (px < previous.width && py < previous.height)
          farthest = std::max(farthest, previous.depth[std::size_t(py)*previous.width+px]);
      }
      next.depth[std::size_t(y)*next.width+x] = farthest;
    }
    result.push_back(std::move(next));
  }
  return result;
}

inline bool isVisible(const ScreenBounds& box, const HZB& hzb) {
  if (box.crossesNearPlane || hzb.empty()) return true;
  int minX=box.minX, minY=box.minY, maxX=box.maxX, maxY=box.maxY;
  std::size_t level = 0;
  while (level+1 < hzb.size() && (maxX-minX > 1 || maxY-minY > 1)) {
    minX/=2; minY/=2; maxX/=2; maxY/=2;
    ++level;
  }
  const DepthLevel& mip = hzb[level];
  float farthest = 0;
  for (int y=minY; y<=maxY; ++y) for (int x=minX; x<=maxX; ++x)
    farthest = std::max(farthest, mip.depth[std::size_t(y)*mip.width+x]);
  return box.nearestDepth <= farthest + depthBias;
}
