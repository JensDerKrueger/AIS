#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <GLApp.h>
#include <algorithm>
#include <array>
#include <chrono>
#include <cmath>
#include <sstream>
#include <vector>

#include "Teapot.h"
#include "CullingHierarchy.h"

static const std::string vertexShader = R"(
uniform mat4 MVP;
uniform mat4 model;
uniform mat4 MV;
in vec3 vertexPosition;
in vec3 vertexNormal;
out vec3 normal;
out float viewDepth;
void main() {
  gl_Position = MVP * vec4(vertexPosition, 1.0);
  normal = mat3(model) * vertexNormal;
  viewDepth = -(MV * vec4(vertexPosition, 1.0)).z;
})";

static const std::string fragmentShader = R"(
uniform vec3 color;
uniform int lighting;
uniform int fogEnabled;
uniform vec3 fogColor;
uniform float fogStart;
uniform float fogEnd;
in vec3 normal;
in float viewDepth;
out vec4 fragColor;
void main() {
  float light = 1.0;
  if (lighting != 0)
    light = 0.35 + 0.65 * max(dot(normalize(normal), normalize(vec3(0.4, 1.0, 0.3))), 0.0);
  float fog = fogEnabled != 0 ? smoothstep(fogStart, fogEnd, viewDepth) : 0.0;
  fragColor = vec4(mix(color * light, fogColor, fog), 1.0);
})";

static const std::string overviewVertexShader = R"(
uniform mat4 VP;
in vec3 vertexPosition;
in vec3 vertexNormal;
in vec4 modelRow0;
in vec4 modelRow1;
in vec4 modelRow2;
in vec4 modelRow3;
out vec3 normal;
void main() {
  mat4 model = transpose(mat4(modelRow0, modelRow1, modelRow2, modelRow3));
  gl_Position = VP * model * vec4(vertexPosition, 1.0);
  normal = mat3(model) * vertexNormal;
})";

static const std::string overviewFragmentShader = R"(
uniform vec3 color;
in vec3 normal;
out vec4 fragColor;
void main() {
  float light = 0.35 + 0.65 * max(dot(normalize(normal), normalize(vec3(0.4, 1.0, 0.3))), 0.0);
  fragColor = vec4(color * light, 1.0);
})";

class FrustumApp : public GLApp {
  const int gridSize;
  static constexpr float spacing = 5.0f;
  const float groundExtent;
  static constexpr float farPlane = 150.0f;
  const Vec3 background{0.12f, 0.16f, 0.18f};
  struct TeapotInstance { Mat4 model; AABB bounds; bool drawn; };
  std::vector<TeapotInstance> pots;
  CullingHierarchy hierarchy;
  std::size_t hierarchyLevel{0};
  std::vector<float> hierarchyLines;
  GLProgram program{GLProgram::createFromString(vertexShader, fragmentShader, "", false, true)};
  GLProgram overviewProgram{GLProgram::createFromString(overviewVertexShader, overviewFragmentShader, "", false, true)};
  GLArray mesh;
  GLArray overviewMesh;
  GLBuffer instanceModels{GL_ARRAY_BUFFER};
  GLArray groundArray, gridArray;
  GLBuffer groundPositions{GL_ARRAY_BUFFER}, gridPositions{GL_ARRAY_BUFFER};
  GLsizei gridVertexCount{0};
  GLBuffer positions{GL_ARRAY_BUFFER}, normals{GL_ARRAY_BUFFER}, indices{GL_ELEMENT_ARRAY_BUFFER};
  Mat4 projection, view;
  int width{1000}, height{700};
  float yaw{0}, pitch{25};
  Vec3 cameraPosition{0, 19.01782f, 40.78385f};
  std::array<bool, 4> movementKeys{};
  std::chrono::steady_clock::time_point lastCameraUpdate{std::chrono::steady_clock::now()};
  bool culling{true}, boxes{false}, dragging{false}, fog{true};
  bool showOverview{false};
  double mouseX{0}, mouseY{0};

  static void vertex(std::vector<float>& data, const Vec3& p, const Vec4& color) {
    data.insert(data.end(), {p.x, p.y, p.z, color.x, color.y, color.z, color.w});
  }
  static void line(std::vector<float>& data, const Vec3& a, const Vec3& b, const Vec4& color) {
    vertex(data, a, color); vertex(data, b, color);
  }
  static void boxLines(std::vector<float>& data, const AABB& b, const Vec4& color) {
    Vec3 p[8];
    for (int i=0; i<8; ++i) p[i] = {(i&1) ? b.max.x : b.min.x,
                                    (i&2) ? b.max.y : b.min.y,
                                    (i&4) ? b.max.z : b.min.z};
    for (int i=0; i<8; ++i) for (int bit=1; bit<=4; bit<<=1)
      if (!(i & bit)) line(data, p[i], p[i|bit], color);
  }
  void setMaterial(const Mat4& model, const Mat4& vp, const Vec3& color,
                   bool lighting, bool fogForPass) {
    program.enable();
    program.setUniform("MVP", vp * model);
    program.setUniform("model", model);
    program.setUniform("MV", view * model);
    program.setUniform("color", color);
    program.setUniform("lighting", lighting ? 1 : 0);
    program.setUniform("fogEnabled", fog && fogForPass ? 1 : 0);
    program.setUniform("fogColor", background);
    program.setUniform("fogStart", farPlane * 0.55f);
    program.setUniform("fogEnd", farPlane * 0.95f);
  }
  void drawPot(const TeapotInstance& pot, const Mat4& vp, const Vec3& color, bool fogForPass = true) {
    setMaterial(pot.model, vp, color, true, fogForPass);
    mesh.bind();
    GL(glDrawElements(GL_TRIANGLES, GLsizei(sizeof(Teapot::indices)/sizeof(Teapot::indices[0])), GL_UNSIGNED_INT, nullptr));
  }
  Vec3 cameraForward() const {
    const float y = yaw * 3.14159265f / 180.0f;
    const float p = pitch * 3.14159265f / 180.0f;
    return {-std::sin(y) * std::cos(p), -std::sin(p), -std::cos(y) * std::cos(p)};
  }
  void updateCamera() {
    const auto now = std::chrono::steady_clock::now();
    const float dt = std::clamp(std::chrono::duration<float>(now-lastCameraUpdate).count(), 0.0f, 0.1f);
    lastCameraUpdate = now;
    if (!isFocused()) { movementKeys.fill(false); dragging = false; }
    const Vec3 forward = cameraForward();
    const Vec3 right = Vec3::normalize(Vec3::cross(forward, {0, 1, 0}));
    const Vec3 movement = forward * float(int(movementKeys[0])-int(movementKeys[2])) +
                          right * float(int(movementKeys[3])-int(movementKeys[1]));
    // Normalize combined input so diagonal movement is not faster.
    if (Vec3::dot(movement, movement) > 0)
      cameraPosition = cameraPosition + Vec3::normalize(movement) * (20.0f * dt);
    view = Mat4::lookAt(cameraPosition, cameraPosition + forward, {0, 1, 0});
    projection = Mat4::perspective(50.0f, float(width)/float(height), 1.0f, farPlane);
  }
  void floor(const Mat4& vp, bool fogForPass = true) {
    setMaterial(Mat4{}, vp, {0.19f, 0.24f, 0.23f}, false, fogForPass);
    groundArray.bind();
    GL(glDrawArrays(GL_TRIANGLE_STRIP, 0, 4));
    setMaterial(Mat4{}, vp, {0.33f, 0.40f, 0.40f}, false, fogForPass);
    gridArray.bind();
    GL(glDrawArrays(GL_LINES, 0, gridVertexCount));
  }
  void drawOverviewBatch(const std::vector<float>& models, const Mat4& vp, const Vec3& color) {
    if (models.empty()) return;
    overviewProgram.enable();
    overviewProgram.setUniform("VP", vp);
    overviewProgram.setUniform("color", color);
    instanceModels.setData(models, 16, GL_DYNAMIC_DRAW);
    overviewMesh.bind();
    GL(glDrawElementsInstanced(GL_TRIANGLES, GLsizei(sizeof(Teapot::indices)/sizeof(Teapot::indices[0])),
                               GL_UNSIGNED_INT, nullptr, GLsizei(models.size()/16)));
  }
  void drawOverlay(const Mat4& vp) {
    const int ow = std::max(1, width / 2), oh = std::max(1, height / 2);
    GL(glEnable(GL_SCISSOR_TEST));
    GL(glScissor(0, height-oh, ow, oh));
    GL(glViewport(0, height-oh, ow, oh));
    GL(glClearColor(0.08f, 0.12f, 0.14f, 1));
    GL(glClear(GL_COLOR_BUFFER_BIT | GL_DEPTH_BUFFER_BIT));
    GL(glDisable(GL_SCISSOR_TEST));
    const float aspect = float(ow)/float(oh);
    const float overviewHeight = (groundExtent + spacing) / std::min(1.0f, aspect);
    const Mat4 top = Mat4::ortho(-overviewHeight*aspect, overviewHeight*aspect,
                                -overviewHeight, overviewHeight, 1.0f, 150.0f) *
                     Mat4::lookAt({0, 80, 0}, {0, 0, 0}, {0, 0, -1});
    floor(top, false);
    // Keep the diagnostic view cheap without changing the exercise's main draw loop.
    std::vector<float> drawnModels;
    drawnModels.reserve(pots.size()*16);
    for (const auto& pot : pots) {
      if (!pot.drawn) continue;
      const float* matrix = pot.model;
      drawnModels.insert(drawnModels.end(), matrix, matrix+16);
    }
    drawOverviewBatch(drawnModels, top, {1, 0.12f, 0.12f});

    std::vector<float> lines;
    const Mat4 inv = Mat4::inverse(vp);
    Vec3 corner[8];
    for (int i=0; i<8; ++i) {
      const Vec4 p = inv * Vec4{(i&1) ? 1.0f : -1.0f, (i&2) ? 1.0f : -1.0f,
                                 (i&4) ? 1.0f : -1.0f, 1};
      corner[i] = {p.x/p.w, p.y/p.w, p.z/p.w};
    }
    const Vec4 frustumColor{1, 0.8f, 0.1f, 1};
    for (int i=0; i<8; ++i) for (int bit=1; bit<=4; bit<<=1)
      if (!(i&bit)) line(lines, corner[i], corner[i|bit], frustumColor);
    if (boxes) for (const auto& pot : pots)
      if (pot.drawn) boxLines(lines, pot.bounds, {1, 0.25f, 0.25f, 1});
    GL(glDisable(GL_DEPTH_TEST));
    setDrawProjection(top); setDrawTransform(Mat4{});
    drawLines(lines, LineDrawType::LIST);
    if (!hierarchyLines.empty()) drawLines(hierarchyLines, LineDrawType::LIST);
    GL(glEnable(GL_DEPTH_TEST));
    GL(glViewport(0, 0, width, height));
  }
public:
  // Number of teapots along each axis; the total instance count is its square.
  explicit FrustumApp(int teapotsPerSide = 256) :
    GLApp(1000, 700, 1, "07 - Frustum Culling"),
    gridSize{teapotsPerSide},
    groundExtent{(float(teapotsPerSide) + 2.0f) * spacing * 0.5f} {
    if (teapotsPerSide < 1) throw GLException{"teapotsPerSide must be positive"};
  }
  void init() override {
    positions.setData(Teapot::vertices, sizeof(Teapot::vertices)/sizeof(float), 3, GL_STATIC_DRAW);
    normals.setData(Teapot::normals, sizeof(Teapot::normals)/sizeof(float), 3, GL_STATIC_DRAW);
    indices.setData(Teapot::indices, sizeof(Teapot::indices)/sizeof(Teapot::indices[0]));
    mesh.connectVertexAttrib(positions, program, "vertexPosition", 3);
    mesh.connectVertexAttrib(normals, program, "vertexNormal", 3);
    mesh.connectIndexBuffer(indices);
    overviewMesh.connectVertexAttrib(positions, overviewProgram, "vertexPosition", 3);
    overviewMesh.connectVertexAttrib(normals, overviewProgram, "vertexNormal", 3);
    overviewMesh.connectIndexBuffer(indices);
    instanceModels.setData(std::vector<float>(16), 16, GL_DYNAMIC_DRAW);
    overviewMesh.connectVertexAttrib(instanceModels, overviewProgram, "modelRow0", 4, 0, 1);
    overviewMesh.connectVertexAttrib(instanceModels, overviewProgram, "modelRow1", 4, 4, 1);
    overviewMesh.connectVertexAttrib(instanceModels, overviewProgram, "modelRow2", 4, 8, 1);
    overviewMesh.connectVertexAttrib(instanceModels, overviewProgram, "modelRow3", 4, 12, 1);
    const std::vector<float> ground{
      -groundExtent, -0.04f, -groundExtent, groundExtent, -0.04f, -groundExtent,
      -groundExtent, -0.04f, groundExtent, groundExtent, -0.04f, groundExtent};
    groundPositions.setData(ground, 3, GL_STATIC_DRAW);
    groundArray.connectVertexAttrib(groundPositions, program, "vertexPosition", 3);
    std::vector<float> grid;
    for (float i=-groundExtent; i<=groundExtent; i+=spacing)
      grid.insert(grid.end(), {i, 0, -groundExtent, i, 0, groundExtent,
                              -groundExtent, 0, i, groundExtent, 0, i});
    gridVertexCount = GLsizei(grid.size()/3);
    gridPositions.setData(grid, 3, GL_STATIC_DRAW);
    gridArray.connectVertexAttrib(gridPositions, program, "vertexPosition", 3);
    pots.reserve(gridSize * gridSize);
    const float center = (gridSize - 1) * 0.5f;
    for (int z=0; z<gridSize; ++z) for (int x=0; x<gridSize; ++x) {
      const float angle = float((x*71 + z*137) % 360);
      Mat4 model = Mat4::translation((x-center)*spacing, 0, (z-center)*spacing) *
                   Mat4::rotationY(angle) * Mat4::scaling(0.05f);
      pots.push_back({model, computeAABB(Teapot::vertices, sizeof(Teapot::vertices)/(3*sizeof(float)), model), true});
    }
    std::vector<AABB> bounds;
    bounds.reserve(pots.size());
    for (const auto& pot : pots) bounds.push_back(pot.bounds);
    hierarchy.build(bounds, gridSize);
    GL(glEnable(GL_DEPTH_TEST));
    GL(glDisable(GL_CULL_FACE));
  }
  void resize(const Dimensions win, const Dimensions fb) override {
    GLApp::resize(win, fb);
    width = std::max(1, int(fb.width)); height = std::max(1, int(fb.height));
  }
  void draw() override {
    updateCamera();
    const Mat4 vp = projection * view;
    GL(glViewport(0, 0, width, height));
    GL(glClearColor(background.x, background.y, background.z, 1));
    GL(glClear(GL_COLOR_BUFFER_BIT | GL_DEPTH_BUFFER_BIT));
    floor(vp);
    for (auto& pot : pots) pot.drawn = !culling;
    if (culling) hierarchy.forEachVisible(vp, [&](std::size_t i) { pots[i].drawn = true; });
    for (const auto& pot : pots)
      if (pot.drawn) drawPot(pot, vp, {0.25f, 0.60f, 0.85f});
    if (boxes) {
      std::vector<float> lines;
      for (const auto& pot : pots) if (pot.drawn) boxLines(lines, pot.bounds, {1, 0.8f, 0.1f, 1});
      setDrawProjection(vp); setDrawTransform(Mat4{}); drawLines(lines, LineDrawType::LIST);
    }
    if (!hierarchyLines.empty()) {
      setDrawProjection(vp); setDrawTransform(Mat4{});
      drawLines(hierarchyLines, LineDrawType::LIST);
    }
    if (showOverview) drawOverlay(vp);
  }
  void keyboard(int key, int, int action, int) override {
    const std::array<int, 4> keys{GLENV_KEY_W, GLENV_KEY_A, GLENV_KEY_S, GLENV_KEY_D};
    for (std::size_t i=0; i<keys.size(); ++i)
      if (key == keys[i]) movementKeys[i] = action != GLENV_RELEASE;
    if (action != GLENV_PRESS) return;
    if (key == GLENV_KEY_C) culling = !culling;
    if (key == GLENV_KEY_B) boxes = !boxes;
    if (key == GLENV_KEY_H && hierarchy.levelCount() > 1) {
      hierarchyLevel = (hierarchyLevel + 1) % (hierarchy.levelCount() + 1);
      hierarchyLines.clear();
      static const std::array<Vec4, 8> colors{{
        {0.1f, 0.9f, 0.85f, 1}, {1, 0.3f, 0.8f, 1},
        {0.4f, 1, 0.2f, 1}, {1, 0.55f, 0.15f, 1},
        {0.3f, 0.6f, 1, 1}, {0.8f, 0.55f, 1, 1},
        {1, 0.65f, 0.7f, 1}, {1, 1, 1, 1}
      }};
      const auto appendLevel = [&](std::size_t level) {
        hierarchy.forEachBox(level, [&](const AABB& box) {
          boxLines(hierarchyLines, box, colors[(level-1) % colors.size()]);
        });
      };
      if (hierarchyLevel == hierarchy.levelCount()) {
        for (std::size_t level=1; level<hierarchy.levelCount(); ++level) appendLevel(level);
      } else if (hierarchyLevel != 0) appendLevel(hierarchyLevel);
    }
    if (key == GLENV_KEY_F) fog = !fog;
    if (key == GLENV_KEY_O) showOverview = !showOverview;
    if (key == GLENV_KEY_R) {
      yaw=0; pitch=25; cameraPosition = cameraForward() * -45.0f;
      movementKeys.fill(false);
    }
    if (key == GLENV_KEY_ESCAPE) closeWindow();
  }
  void mouseButton(int button, int action, int, double x, double y) override {
    if (button == GLENV_MOUSE_BUTTON_LEFT) { dragging = action == GLENV_MOUSE_PRESS; mouseX=x; mouseY=y; }
  }
  void mouseMove(double x, double y) override {
    if (dragging) { yaw -= float(x-mouseX)*0.35f; pitch = std::clamp(pitch+float(y-mouseY)*0.35f, -89.0f, 89.0f); }
    mouseX=x; mouseY=y;
  }
  void mouseWheel(double, double y, double, double) override {
    cameraPosition = cameraPosition + cameraForward() * (float(y)*2.0f);
  }
};

#ifdef _WIN32
#include <Windows.h>
INT WinMain(HINSTANCE, HINSTANCE, PSTR, INT) {
#else
int main(int, char**) {
#endif
  try { FrustumApp app; app.run(); }
  catch (const GLException& e) {
#ifdef _WIN32
    MessageBoxA(nullptr, e.what(), "OpenGL Error", MB_OK | MB_ICONERROR);
#else
    std::cerr << "OpenGL Error: " << e.what() << std::endl;
#endif
    return EXIT_FAILURE;
  }
  return EXIT_SUCCESS;
}
