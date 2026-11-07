#pragma once

#ifdef SOLUTION
#include "Reference/Culling.h"
#else
#include "Culling.h"
#endif
#include <array>
#include <stdexcept>
#include <utility>
#include <vector>

class CullingHierarchy {
  struct Node {
    AABB bounds;
    std::array<std::size_t, 4> children{};
    std::size_t childCount{0};
    std::size_t object{0};
  };
  std::vector<Node> nodes;
  std::vector<std::pair<std::size_t, std::size_t>> levels;
  std::size_t root{0};

  template<typename Visible>
  std::size_t visit(std::size_t index, const Mat4& vp, const Visible& onVisible) const {
    const Node& node = nodes[index];
    if (!intersectsFrustum(node.bounds, vp)) return 1;
    if (node.childCount == 0) {
      onVisible(node.object);
      return 1;
    }
    std::size_t tests = 1;
    for (std::size_t i=0; i<node.childCount; ++i)
      tests += visit(node.children[i], vp, onVisible);
    return tests;
  }
public:
  // Input order is z * side + x, matching the teapot grid.
  void build(const std::vector<AABB>& boxes, std::size_t side) {
    if (boxes.size() != side*side) throw std::invalid_argument("Expected a square grid of AABBs");
    nodes.clear();
    levels.clear();
    nodes.reserve(boxes.size()*2);
    if (boxes.empty()) return;
    std::vector<std::size_t> level;
    level.reserve(boxes.size());
    for (std::size_t i=0; i<boxes.size(); ++i) {
      Node leaf;
      leaf.bounds = boxes[i];
      leaf.object = i;
      level.push_back(nodes.size());
      nodes.push_back(leaf);
    }
    levels.emplace_back(0, nodes.size());
    // Merge neighboring 2x2 blocks bottom-up. Odd edges have fewer children.
    while (side > 1) {
      const std::size_t first = nodes.size();
      std::vector<std::size_t> next;
      for (std::size_t z=0; z<side; z+=2) for (std::size_t x=0; x<side; x+=2) {
        Node parent;
        for (std::size_t dz=0; dz<2 && z+dz<side; ++dz)
          for (std::size_t dx=0; dx<2 && x+dx<side; ++dx) {
            const std::size_t child = level[(z+dz)*side + x+dx];
            parent.bounds = parent.childCount == 0 ? nodes[child].bounds :
                            mergeAABBs(parent.bounds, nodes[child].bounds);
            parent.children[parent.childCount++] = child;
          }
        next.push_back(nodes.size());
        nodes.push_back(parent);
      }
      levels.emplace_back(first, nodes.size());
      side = (side+1)/2;
      level = std::move(next);
    }
    root = level.front();
  }

  std::size_t levelCount() const { return levels.size(); }

  // Level zero contains individual teapots, level one their 2x2 blocks, etc.
  template<typename Box>
  void forEachBox(std::size_t level, const Box& onBox) const {
    if (level >= levels.size()) return;
    const auto [first, end] = levels[level];
    for (std::size_t i=first; i<end; ++i) onBox(nodes[i].bounds);
  }

  // Return the number of AABB tests; only surviving leaves reach the callback.
  template<typename Visible>
  std::size_t forEachVisible(const Mat4& vp, const Visible& onVisible) const {
    return nodes.empty() ? 0 : visit(root, vp, onVisible);
  }
};
