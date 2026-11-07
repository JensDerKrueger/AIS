#pragma once

#include <cstddef>
#include <vector>

struct DepthLevel {
  int width{0};
  int height{0};
  std::vector<float> depth;
};

// OpenGL window depth: zero is near, one is far or empty background.
using HZB = std::vector<DepthLevel>;

struct ScreenBounds {
  int minX, minY, maxX, maxY; // Inclusive base-level pixel coordinates, origin bottom-left.
  float nearestDepth;
  bool crossesNearPlane{false};
};

inline constexpr float depthBias = 2.0f / 65535.0f;
