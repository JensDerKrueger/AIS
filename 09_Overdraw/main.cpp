#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <GLApp.h>
#include <GLFramebuffer.h>
#include <algorithm>
#include <array>
#include <chrono>
#include <cmath>
#include <cstdint>
#include <vector>
#include "ScreenProjection.h"
#include "HZB.h"

static const std::string cityVertexShader = R"(
uniform mat4 VP;
in vec3 vertexPosition;
in vec3 vertexNormal;
in vec3 instanceMin;
in vec3 instanceMax;
in vec3 instanceColor;
out vec3 normal;
out vec3 worldPosition;
out vec3 color;
void main() {
  worldPosition = mix(instanceMin, instanceMax, vertexPosition);
  gl_Position = VP * vec4(worldPosition, 1.0);
  normal = vertexNormal;
  color = instanceColor;
})";

static const std::string cityFragmentShader = R"(
uniform int renderMode;
in vec3 normal;
in vec3 worldPosition;
in vec3 color;
out vec4 fragColor;
void main() {
  if (renderMode == 1) {
    // Round depth UP before encoding it in RGBA8: quantization must not hide objects.
    float q = ceil(gl_FragCoord.z * 65535.0);
    fragColor = vec4(floor(q / 256.0), mod(q, 256.0), 0.0, 255.0) / 255.0;
  } else if (renderMode == 2) {
    fragColor = vec4(color, 1.0);
  } else if (renderMode == 3) {
    fragColor = vec4(vec3(1.0 / 64.0), 1.0);
  } else {
    float light = 0.35 + 0.65 * max(dot(normal, normalize(vec3(0.4, 1.0, 0.3))), 0.0);
    vec3 material = color;
    if (abs(normal.y) < 0.5 && worldPosition.y > 0.5) {
      vec2 uv = vec2(abs(normal.x) > 0.5 ? worldPosition.z : worldPosition.x, worldPosition.y);
      vec2 cell = fract(uv * vec2(0.8, 0.65));
      float windowMask = step(0.25, cell.x) * step(cell.x, 0.7) * step(0.3, cell.y) * step(cell.y, 0.75);
      material = mix(material, vec3(0.12, 0.18, 0.22), windowMask);
    }
    fragColor = vec4(material * light, 1.0);
  }
})";

class CityApp : public GLApp {
  struct Brick { AABB bounds; Vec3 color; std::size_t building; bool visible{true}; };
  std::vector<Brick> bricks;
  std::vector<std::size_t> previousWinners;
  std::vector<bool> buildingVisible;
  std::vector<float> streetGeometry;
  static constexpr int buildingsPerBlock=4;
  static constexpr float lotSpacing=8.0f, streetWidth=10.0f;
  const int citySize;
  const float extent;
  static constexpr float nearPlane=0.5f, farPlane=300.0f;
  int width{1000}, height{700};
  Vec3 cameraPosition;
  float yaw{0}, pitch{0};
  std::array<bool, 4> movementKeys{};
  bool culling{true}, showOverview{false}, dragging{false};
  bool showOverdraw{false};
  double mouseX{0}, mouseY{0};
  std::chrono::steady_clock::time_point lastUpdate{std::chrono::steady_clock::now()};
  Mat4 view, projection;

  GLProgram program{GLProgram::createFromString(cityVertexShader, cityFragmentShader, "", false, true)};
  GLArray cube;
  GLBuffer vertices{GL_ARRAY_BUFFER}, indices{GL_ELEMENT_ARRAY_BUFFER}, instances{GL_ARRAY_BUFFER};
  GLTexture2D encodedDepth;
  GLDepthBuffer depthBuffer;
  GLFramebuffer framebuffer;
  std::vector<GLubyte> depthPixels;
  DepthLevel initialDepth;
  HZB hzb;

  static void append(std::vector<float>& data, const AABB& box, const Vec3& color) {
    data.insert(data.end(), {box.min.x, box.min.y, box.min.z, box.max.x, box.max.y, box.max.z,
                             color.x, color.y, color.z});
  }
  void appendGround(std::vector<float>& data) const {
    append(data, {{-extent,-0.2f,-extent},{extent,0,extent}}, {0.22f,0.25f,0.27f});
    data.insert(data.end(),streetGeometry.begin(),streetGeometry.end());
  }
  static float citySpan(int side) {
    return float(side)*lotSpacing + float((side-1)/buildingsPerBlock)*streetWidth;
  }
  float buildingCoordinate(int index) const {
    return (float(index)+0.5f)*lotSpacing + float(index/buildingsPerBlock)*streetWidth - citySpan(citySize)*0.5f;
  }
  void createStreets() {
    const int blockCount=(citySize+buildingsPerBlock-1)/buildingsPerBlock;
    const float blockPitch=buildingsPerBlock*lotSpacing+streetWidth;
    const float halfSpan=citySpan(citySize)*0.5f;
    streetGeometry.clear();
    for (int z=0; z<blockCount; ++z) for (int x=0; x<blockCount; ++x) {
      const float left=float(x)*blockPitch-halfSpan, front=float(z)*blockPitch-halfSpan;
      const float w=float(std::min(buildingsPerBlock,citySize-x*buildingsPerBlock))*lotSpacing;
      const float d=float(std::min(buildingsPerBlock,citySize-z*buildingsPerBlock))*lotSpacing;
      append(streetGeometry,{{left+0.3f,0,front+0.3f},{left+w-0.3f,0.14f,front+d-0.3f}},
             {0.42f,0.44f,0.43f});
    }
    // Stop center-line dashes at intersections, leaving crossing streets clear.
    for (int road=1; road<blockCount; ++road) {
      const float center=float(road)*blockPitch-streetWidth*0.5f-halfSpan;
      for (int block=0; block<blockCount; ++block) {
        const float start=float(block)*blockPitch-halfSpan;
        const float length=float(std::min(buildingsPerBlock,citySize-block*buildingsPerBlock))*lotSpacing;
        for (float along=start+2; along+2.8f<start+length-1; along+=6) {
          append(streetGeometry,{{center-0.09f,0.01f,along},{center+0.09f,0.025f,along+2.8f}},
                 {0.82f,0.84f,0.78f});
          append(streetGeometry,{{along,0.01f,center-0.09f},{along+2.8f,0.025f,center+0.09f}},
                 {0.82f,0.84f,0.78f});
        }
      }
    }
  }
  void renderBricks(const std::vector<float>& data, const Mat4& vp, int mode) {
    if (data.empty()) return;
    program.enable();
    program.setUniform("VP", vp);
    program.setUniform("renderMode", mode);
    instances.setData(data, 9, GL_DYNAMIC_DRAW);
    cube.bind();
    GL(glDrawElementsInstanced(GL_TRIANGLES, 36, GL_UNSIGNED_INT, nullptr, GLsizei(data.size()/9)));
  }
  void setupCube() {
    // Four corners per face, each carrying its outward face normal.
    const std::vector<float> data{
      0,0,0, 0,0,-1,  0,1,0, 0,0,-1,  1,1,0, 0,0,-1,  1,0,0, 0,0,-1,
      0,0,1, 0,0,1,   1,0,1, 0,0,1,   1,1,1, 0,0,1,   0,1,1, 0,0,1,
      0,0,0, -1,0,0,  0,0,1, -1,0,0,  0,1,1, -1,0,0,  0,1,0, -1,0,0,
      1,0,0, 1,0,0,   1,1,0, 1,0,0,   1,1,1, 1,0,0,   1,0,1, 1,0,0,
      0,0,0, 0,-1,0,  1,0,0, 0,-1,0,  1,0,1, 0,-1,0,  0,0,1, 0,-1,0,
      0,1,0, 0,1,0,   0,1,1, 0,1,0,   1,1,1, 0,1,0,   1,1,0, 0,1,0};
    std::vector<GLuint> index;
    for (GLuint i=0; i<24; i+=4) index.insert(index.end(), {i,i+1,i+2,i,i+2,i+3});
    vertices.setData(data, 6);
    indices.setData(index);
    instances.setData(std::vector<float>(9), 9, GL_DYNAMIC_DRAW);
    cube.connectVertexAttrib(vertices, program, "vertexPosition", 3);
    cube.connectVertexAttrib(vertices, program, "vertexNormal", 3, 3);
    cube.connectVertexAttrib(instances, program, "instanceMin", 3, 0, 1);
    cube.connectVertexAttrib(instances, program, "instanceMax", 3, 3, 1);
    cube.connectVertexAttrib(instances, program, "instanceColor", 3, 6, 1);
    cube.connectIndexBuffer(indices);
  }
  void createCity() {
    createStreets();
    const std::array<Vec3, 6> colors{{{0.75f,0.27f,0.2f}, {0.25f,0.58f,0.72f},
      {0.85f,0.65f,0.25f}, {0.45f,0.65f,0.4f}, {0.68f,0.4f,0.65f}, {0.7f,0.73f,0.76f}}};
    buildingVisible.assign(std::size_t(citySize)*citySize, true);
    for (int z=0; z<citySize; ++z) for (int x=0; x<citySize; ++x) {
      const std::uint32_t seed = std::uint32_t(x)*73856093u ^ std::uint32_t(z)*19349663u;
      const float cx=buildingCoordinate(x), cz=buildingCoordinate(z);
      float y=0.14f, halfWidth=3.0f, halfDepth=3.4f;
      for (int tier=0; tier<2+int(seed%3); ++tier) {
        const float height = tier == 0 ? 5.0f+float(seed%15) : 3.0f+float((seed>>4)%5);
        bricks.push_back({{{cx-halfWidth,y,cz-halfDepth},{cx+halfWidth,y+height,cz+halfDepth}},
                           colors[(seed+std::uint32_t(tier))%colors.size()], std::size_t(z)*citySize+x});
        y += height;
        halfWidth *= 0.78f; halfDepth *= 0.82f;
      }
    }
    resetHistory();
  }
  void resetHistory() {
    previousWinners.resize(bricks.size());
    for (std::size_t i=0; i<bricks.size(); ++i) previousWinners[i]=i;
  }
  Vec3 cameraForward() const {
    const float y=yaw*3.14159265f/180, p=pitch*3.14159265f/180;
    return {-std::sin(y)*std::cos(p), -std::sin(p), -std::cos(y)*std::cos(p)};
  }
  void updateCamera() {
    const auto now=std::chrono::steady_clock::now();
    const float dt=std::clamp(std::chrono::duration<float>(now-lastUpdate).count(), 0.0f, 0.1f);
    lastUpdate=now;
    if (!isFocused()) { movementKeys.fill(false); dragging=false; }
    const Vec3 forward=cameraForward(), right=Vec3::normalize(Vec3::cross(forward,{0,1,0}));
    const Vec3 movement=forward*float(int(movementKeys[0])-int(movementKeys[2])) +
                        right*float(int(movementKeys[3])-int(movementKeys[1]));
    if (Vec3::dot(movement,movement)>0)
      cameraPosition=cameraPosition+Vec3::normalize(movement)*(20.0f*dt);
    view=Mat4::lookAt(cameraPosition,cameraPosition+forward,{0,1,0});
    projection=Mat4::perspective(60.0f,float(width)/height,nearPlane,farPlane);
  }
  void renderInitialDepth(const Mat4& vp) {
    // Previous winners are re-rendered at the CURRENT camera pose, not reprojected.
    std::vector<float> occluders;
    occluders.reserve((previousWinners.size()+1)*9);
    appendGround(occluders);
    for (std::size_t i : previousWinners) append(occluders,bricks[i].bounds,bricks[i].color);
    framebuffer.bind(encodedDepth,depthBuffer);
    if (!framebuffer.checkBinding()) throw GLException{"Incomplete occluder framebuffer"};
    GL(glClearColor(1,1,1,1));
    GL(glClear(GL_COLOR_BUFFER_BIT | GL_DEPTH_BUFFER_BIT));
    renderBricks(occluders,vp,1);
    GL(glReadBuffer(GL_COLOR_ATTACHMENT0));
    GL(glReadPixels(0,0,width,height,GL_RGBA,GL_UNSIGNED_BYTE,depthPixels.data()));
    GL(glBindFramebuffer(GL_FRAMEBUFFER,0));
    for (std::size_t i=0; i<initialDepth.depth.size(); ++i)
      initialDepth.depth[i]=float(unsigned(depthPixels[4*i])*256u+unsigned(depthPixels[4*i+1]))/65535.0f;
    hzb=buildHZB(initialDepth);
  }
  void selectVisible(const Mat4& vp) {
    std::fill(buildingVisible.begin(),buildingVisible.end(),false);
    previousWinners.clear();
    // Test ALL candidates, including last frame's losers, to recover disocclusions.
    for (std::size_t i=0; i<bricks.size(); ++i) {
      Brick& brick=bricks[i];
      const auto screen=projectAABB(brick.bounds,vp,width,height);
      brick.visible=screen && (!culling || isVisible(*screen,hzb));
      if (brick.visible) {
        previousWinners.push_back(i);
        buildingVisible[brick.building]=true;
      }
    }
  }
  void drawOverview() {
    const int ow=std::max(1,width/2), oh=std::max(1,height/2);
    GL(glEnable(GL_SCISSOR_TEST)); GL(glScissor(0,height-oh,ow,oh));
    GL(glViewport(0,height-oh,ow,oh));
    GL(glClearColor(0.08f,0.11f,0.13f,1));
    GL(glClear(GL_COLOR_BUFFER_BIT | GL_DEPTH_BUFFER_BIT));
    GL(glDisable(GL_SCISSOR_TEST));
    const float aspect=float(ow)/oh, span=(extent+10)/std::min(1.0f,aspect);
    const Mat4 top=Mat4::ortho(-span*aspect,span*aspect,-span,span,1.0f,500.0f)*
                   Mat4::lookAt({0,300,0},{0,0,0},{0,0,-1});
    std::vector<float> scene;
    appendGround(scene);
    for (const Brick& brick : bricks)
      append(scene,brick.bounds,buildingVisible[brick.building] ? Vec3{1,0.12f,0.12f} : Vec3{1,1,1});
    renderBricks(scene,top,2);
    const Mat4 inv=Mat4::inverse(projection*view);
    const auto groundCorner=[&](float x,float z) {
      const Vec4 p=inv*Vec4{x,-1,z,1};
      return Vec3{p.x/p.w,0,p.z/p.w};
    };
    const Vec3 a=groundCorner(-1,-1), b=groundCorner(1,-1),
               c=groundCorner(1,1), d=groundCorner(-1,1);
    std::vector<float> lines;
    for (const Vec3& p : {a,b,c,d,a}) lines.insert(lines.end(),{p.x,p.y,p.z,1,0.8f,0.1f,1});
    GL(glDisable(GL_DEPTH_TEST));
    setDrawProjection(top); setDrawTransform(Mat4{});
    drawLines(lines,LineDrawType::STRIP);
    GL(glEnable(GL_DEPTH_TEST));
    GL(glViewport(0,0,width,height));
  }
public:
  explicit CityApp(int buildingsPerSide=32) : GLApp(1000,700,1,"09 - Overdraw"),
    citySize{buildingsPerSide}, extent{citySpan(buildingsPerSide)*0.5f+10}, cameraPosition{0,4,extent+8} {
    if (buildingsPerSide<1) throw GLException{"buildingsPerSide must be positive"};
  }
  void init() override {
    setupCube(); createCity();
    GL(glEnable(GL_DEPTH_TEST)); GL(glDepthFunc(GL_LESS));
    GL(glDisable(GL_CULL_FACE)); GL(glDisable(GL_BLEND)); GL(glDisable(GL_DITHER));
  }
  void resize(const Dimensions win, const Dimensions fb) override {
    GLApp::resize(win,fb);
    width=std::max(1,int(fb.width)); height=std::max(1,int(fb.height));
    encodedDepth.setEmpty(width,height,4);
    depthBuffer.setSize(width,height);
    depthPixels.resize(std::size_t(width)*height*4);
    initialDepth={width,height,std::vector<float>(std::size_t(width)*height,1)};
    hzb.clear(); resetHistory();
  }
  void draw() override {
    updateCamera();
    const Mat4 vp=projection*view;
    if (culling) renderInitialDepth(vp);
    selectVisible(vp);
    GL(glViewport(0,0,width,height));
    if (showOverdraw) GL(glClearColor(0,0,0,1));
    else GL(glClearColor(0.15f,0.19f,0.23f,1));
    GL(glClear(GL_COLOR_BUFFER_BIT | GL_DEPTH_BUFFER_BIT));
    std::vector<float> scene;
    appendGround(scene);
    for (const Brick& brick : bricks) if (brick.visible) append(scene,brick.bounds,brick.color);
    if (showOverdraw) {
      // Count submitted fragments, including hidden surfaces, without changing the HZB pass.
      GL(glDisable(GL_DEPTH_TEST));
      GL(glDepthMask(GL_FALSE));
      GL(glEnable(GL_BLEND));
      GL(glBlendEquation(GL_FUNC_ADD));
      GL(glBlendFunc(GL_ONE,GL_ONE));
      renderBricks(scene,vp,3);
      GL(glDisable(GL_BLEND));
      GL(glDepthMask(GL_TRUE));
      GL(glEnable(GL_DEPTH_TEST));
    } else renderBricks(scene,vp,0);
    if (showOverview) drawOverview();
  }
  void keyboard(int key,int,int action,int) override {
    const std::array<int,4> keys{GLENV_KEY_W,GLENV_KEY_A,GLENV_KEY_S,GLENV_KEY_D};
    for (std::size_t i=0; i<keys.size(); ++i) if (key==keys[i]) movementKeys[i]=action!=GLENV_RELEASE;
    if (action!=GLENV_PRESS) return;
    if (key==GLENV_KEY_C) { culling=!culling; resetHistory(); }
    if (key==GLENV_KEY_O) showOverview=!showOverview;
    if (key==GLENV_KEY_V) showOverdraw=!showOverdraw;
    if (key==GLENV_KEY_R) {
      cameraPosition={0,4,extent+8}; yaw=0; pitch=0; movementKeys.fill(false); resetHistory();
    }
    if (key==GLENV_KEY_ESCAPE) closeWindow();
  }
  void mouseButton(int button,int action,int,double x,double y) override {
    if (button==GLENV_MOUSE_BUTTON_LEFT) { dragging=action==GLENV_MOUSE_PRESS; mouseX=x; mouseY=y; }
  }
  void mouseMove(double x,double y) override {
    if (dragging) { yaw-=float(x-mouseX)*0.35f; pitch=std::clamp(pitch+float(y-mouseY)*0.35f,-89.0f,89.0f); }
    mouseX=x; mouseY=y;
  }
  void mouseWheel(double,double y,double,double) override {
    cameraPosition=cameraPosition+cameraForward()*(float(y)*2);
  }
};

#ifdef _WIN32
#include <Windows.h>
INT WinMain(HINSTANCE,HINSTANCE,PSTR,INT) {
#else
int main(int,char**) {
#endif
  try { CityApp app; app.run(); }
  catch (const GLException& e) {
#ifdef _WIN32
    MessageBoxA(nullptr,e.what(),"OpenGL Error",MB_OK|MB_ICONERROR);
#else
    std::cerr << "OpenGL Error: " << e.what() << std::endl;
#endif
    return EXIT_FAILURE;
  }
  return EXIT_SUCCESS;
}
