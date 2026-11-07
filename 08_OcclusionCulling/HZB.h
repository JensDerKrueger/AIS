#pragma once

#include "HZBTypes.h"

inline HZB buildHZB(const DepthLevel& base) {
  // TODO 1: Keep base as level zero. Repeatedly reduce each 2x2 group using
  // its MAXIMUM depth until the last level is 1x1. Handle odd dimensions.
  return {base};
}

inline bool isVisible(const ScreenBounds& box, const HZB& hzb) {
  // TODO 2: Select a mip level covering the projected rectangle with at most
  // 2x2 texels. Query EVERY texel overlapped by that rectangle. Reject only
  // when nearestDepth is greater than their maximum depth plus depthBias.
  // An empty HZB or a box crossing the near plane must remain visible.
  return true;
}
