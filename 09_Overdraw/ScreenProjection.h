#pragma once

#include "HZBTypes.h"
#include <Mat4.h>
#include <algorithm>
#include <array>
#include <cmath>
#include <optional>

struct AABB { Vec3 min, max; };

inline std::optional<ScreenBounds> projectAABB(const AABB& box, const Mat4& vp,
                                               int width, int height) {
  std::array<Vec4, 8> corners;
  for (int i=0; i<8; ++i)
    corners[i] = vp * Vec4{(i&1) ? box.max.x : box.min.x,
                           (i&2) ? box.max.y : box.min.y,
                           (i&4) ? box.max.z : box.min.z, 1};
  for (int plane=0; plane<6; ++plane) {
    bool outside = true;
    for (const Vec4& p : corners)
      if (p.w + ((plane%2 == 0) ? p[plane/2] : -p[plane/2]) >= 0) {
        outside = false;
        break;
      }
    if (outside) return std::nullopt;
  }
  // Do not perspective-divide a box crossing the near plane or the eye.
  for (const Vec4& p : corners)
    if (p.w <= 0 || p.z <= -p.w + 1e-5f)
      return ScreenBounds{0, 0, width-1, height-1, 0, true};
  float minX=1, minY=1, maxX=-1, maxY=-1, depth=1;
  for (const Vec4& p : corners) {
    minX=std::min(minX, p.x/p.w); maxX=std::max(maxX, p.x/p.w);
    minY=std::min(minY, p.y/p.w); maxY=std::max(maxY, p.y/p.w);
    depth=std::min(depth, p.z/p.w*0.5f+0.5f);
  }
  const auto pixel = [](float ndc, int size) {
    return int(std::floor((std::clamp(ndc, -1.0f, 1.0f)*0.5f+0.5f)*float(size)));
  };
  // Include a one-pixel guard band for rasterization and floating-point boundaries.
  return ScreenBounds{std::clamp(pixel(minX,width)-1, 0, width-1),
                      std::clamp(pixel(minY,height)-1, 0, height-1),
                      std::clamp(pixel(maxX,width)+1, 0, width-1),
                      std::clamp(pixel(maxY,height)+1, 0, height-1), depth, false};
}
