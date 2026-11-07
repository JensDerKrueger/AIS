#include "CullingHierarchy.h"
#include "Teapot.h"
#include <cassert>
#include <iostream>

static std::size_t compareSelection(const CullingHierarchy& hierarchy,
                                    const std::vector<AABB>& boxes, const Mat4& vp) {
  std::vector<bool> selected(boxes.size(), false);
  const auto tests = hierarchy.forEachVisible(vp, [&](std::size_t i) {
    assert(i < boxes.size());
    assert(!selected[i]);
    selected[i] = true;
  });
  for (std::size_t i=0; i<boxes.size(); ++i)
    assert(selected[i] == intersectsFrustum(boxes[i], vp));
  return tests;
}

static void testHierarchy(std::size_t side) {
  std::vector<AABB> boxes;
  for (std::size_t z=0; z<side; ++z) for (std::size_t x=0; x<side; ++x) {
    const float center = float(side-1)*0.5f;
    const Mat4 model = Mat4::translation((float(x)-center)*5, 0, (float(z)-center)*5) *
                       Mat4::rotationY(float((x*71+z*137)%360)) * Mat4::scaling(0.05f);
    boxes.push_back(computeAABB(Teapot::vertices, sizeof(Teapot::vertices)/(3*sizeof(float)), model));
  }
  CullingHierarchy hierarchy;
  hierarchy.build(boxes, side);
  std::size_t levelSide = side, level = 0;
  for (;;) {
    std::size_t count = 0;
    hierarchy.forEachBox(level, [&](const AABB&) { ++count; });
    assert(count == levelSide*levelSide);
    ++level;
    if (levelSide == 1) break;
    levelSide = (levelSide+1)/2;
  }
  assert(hierarchy.levelCount() == level);
  hierarchy.forEachBox(level, [](const AABB&) { assert(false); });
  const Mat4 projection = Mat4::perspective(50.0f, 1000.0f/700.0f, 1.0f, 150.0f);
  for (int yaw=0; yaw<360; yaw+=30) {
    const float angle = float(yaw)*3.14159265f/180;
    const Vec3 eye{45*std::sin(angle), 19, 45*std::cos(angle)};
    compareSelection(hierarchy, boxes, projection * Mat4::lookAt(eye, {0,0,0}, {0,1,0}));
  }
  const Mat4 outside = projection * Mat4::lookAt({1000,10,0}, {1001,10,0}, {0,1,0});
  assert(compareSelection(hierarchy, boxes, outside) == 1);
  const Mat4 allInside = Mat4::ortho(-1000.0f, 1000.0f, -1000.0f, 1000.0f, 1.0f, 2000.0f) *
                        Mat4::lookAt({0,1000,0}, {0,0,0}, {0,0,-1});
  compareSelection(hierarchy, boxes, allInside);
  if (side >= 60) {
    const Mat4 initial = projection * Mat4::lookAt({0,19.01782f,40.78385f}, {0,0,0}, {0,1,0});
    const auto tests = compareSelection(hierarchy, boxes, initial);
    assert(tests < boxes.size());
    std::cout << "Initial view: " << tests << " hierarchy AABB tests instead of " << boxes.size() << '\n';
  }
  hierarchy.build({}, 0);
  assert(hierarchy.levelCount() == 0);
  assert(hierarchy.forEachVisible(projection, [](std::size_t) { assert(false); }) == 0);
}

int main() {
  const AABB a{{-2,1,-3}, {2,4,1}}, b{{-1,-5,0}, {8,3,2}};
  const AABB merged = mergeAABBs(a,b), reversed = mergeAABBs(b,a);
  for (int axis=0; axis<3; ++axis) {
    assert(merged.min[axis] == std::min(a.min[axis], b.min[axis]));
    assert(merged.max[axis] == std::max(a.max[axis], b.max[axis]));
    assert(merged.min[axis] == reversed.min[axis] && merged.max[axis] == reversed.max[axis]);
  }
  const AABB nested = mergeAABBs(merged, a);
  const AABB point = mergeAABBs({{0,0,0},{0,0,0}}, {{1,1,1},{1,1,1}});
  for (int axis=0; axis<3; ++axis) {
    assert(nested.min[axis] == merged.min[axis] && nested.max[axis] == merged.max[axis]);
    assert(point.min[axis] == 0 && point.max[axis] == 1);
  }
  const float points[] = {-2, -1, -3, 2, 1, 3, -2, 1, 3, 2, -1, -3};
  const Mat4 model = Mat4::translation(4, 2, -5) * Mat4::rotationY(90);
  const AABB box = computeAABB(points, 4, model);
  for (int i=0; i<4; ++i) {
    const Vec3 p = model * Vec3{points[3*i], points[3*i+1], points[3*i+2]};
    for (int a=0; a<3; ++a) assert(p[a] >= box.min[a] && p[a] <= box.max[a]);
  }
  const Mat4 vp = Mat4::perspective(90.0f, 1.0f, 1.0f, 10.0f);
  assert(intersectsFrustum({{-0.5f,-0.5f,-3}, {0.5f,0.5f,-2}}, vp));
  assert(intersectsFrustum({{-0.5f,-0.5f,-1.5f}, {0.5f,0.5f,-0.5f}}, vp));
  assert(!intersectsFrustum({{-0.5f,-0.5f,-0.8f}, {0.5f,0.5f,-0.2f}}, vp));
  assert(!intersectsFrustum({{-0.5f,-0.5f,-12}, {0.5f,0.5f,-11}}, vp));
  assert(!intersectsFrustum({{4,-0.5f,-3}, {5,0.5f,-2}}, vp));
  assert(!intersectsFrustum({{-5,-0.5f,-3}, {-4,0.5f,-2}}, vp));
  assert(!intersectsFrustum({{-0.5f,4,-3}, {0.5f,5,-2}}, vp));
  assert(!intersectsFrustum({{-0.5f,-5,-3}, {0.5f,-4,-2}}, vp));
  assert(!intersectsFrustum({{-1,-1,1}, {1,1,2}}, vp));
  testHierarchy(1);
  testHierarchy(3);
  testHierarchy(60);
  testHierarchy(120);
  testHierarchy(240);
  testHierarchy(256);
}
