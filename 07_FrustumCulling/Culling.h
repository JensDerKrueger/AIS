#pragma once

#include <Mat4.h>
#include <cstddef>

struct AABB {
  Vec3 min;
  Vec3 max;
};

// The teapots do not move: compute their world-space bounds once at startup.
inline AABB computeAABB(const float* vertices, std::size_t vertexCount,
                        const Mat4& model) {
  // TODO 1: Transform each vertex by model and accumulate component-wise
  // minima and maxima. vertexCount is the number of xyz triples.
  // This deliberately generous placeholder keeps the unfinished exercise usable.
  const Vec3 center = model * Vec3{0, 0, 0};
  return {center - Vec3{3, 3, 3}, center + Vec3{3, 3, 3}};
}

inline bool intersectsFrustum(const AABB& box, const Mat4& viewProjection) {
  // TODO 2: Return false only when box is completely outside a frustum plane.
  // Return true for intersecting boxes as well as boxes entirely inside.
  return true;
}

inline AABB mergeAABBs(const AABB& a, const AABB& b) {
  // TODO 3: Return the smallest axis-aligned box enclosing both a and b.
  // The hierarchy uses this to merge each group of up to four children.
  return a;
}
