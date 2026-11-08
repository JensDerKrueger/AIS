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
#include "Lighting.h"
#include "GBufferShaders.h"
#ifdef SOLUTION
#include "Reference/DepthOfField.h"
#else
#include "DepthOfField.h"
#endif

static const std::string cityVertexShader = R"(
uniform mat4 VP;
in vec3 vertexPosition;
in vec3 vertexNormal;
in vec3 instanceMin;
in vec3 instanceMax;
in vec3 instanceColor;
in float instanceHasWindows;
out vec3 normal;
out vec3 worldPosition;
out vec3 color;
flat out float hasWindows;
void main() {
  worldPosition = mix(instanceMin, instanceMax, vertexPosition);
  gl_Position = VP * vec4(worldPosition, 1.0);
  normal = vertexNormal;
  color = instanceColor;
  hasWindows = instanceHasWindows;
})";

class CityApp : public GLApp {
  struct Box { Vec3 min, max; };
  std::vector<float> sceneGeometry;
  static constexpr int buildingsPerBlock=4;
  static constexpr float lotSpacing=8.0f, streetWidth=10.0f;
  static constexpr float lampHeight=4.0f;
  const int citySize;
  const float extent;
  static constexpr float nearPlane=0.5f, farPlane=300.0f;
  int width{1000}, height{700};
  Vec3 cameraPosition;
  float yaw{0}, pitch{0};
  std::array<bool, 4> movementKeys{};
  bool dragging{false};
  double mouseX{0}, mouseY{0};
  std::chrono::steady_clock::time_point lastUpdate{std::chrono::steady_clock::now()};
  Mat4 view, projection;
  bool showGBuffer{false};
  bool enableDoF{true};
  float focusDistance{35.0f}, apertureRadius{3.0f};
  float maxMipLevel{0};

  GLProgram gbufferProgram{GLProgram::createFromString(cityVertexShader,gbufferFragmentShader,"",true,true)};
  GLProgram compositeProgram{GLProgram::createFromString(compositeVertexShader,compositeFragmentShader,"",true,true)};
  GLProgram postProcessProgram{GLProgram::createFromString(compositeVertexShader,depthOfFieldFragmentShader,"",true,true)};
  GLArray gbufferCube, fullscreenArray;
  GLTexture2D diffuseBuffer{GL_NEAREST,GL_NEAREST,GL_CLAMP_TO_EDGE,GL_CLAMP_TO_EDGE};
  GLTexture2D specularBuffer{GL_NEAREST,GL_NEAREST,GL_CLAMP_TO_EDGE,GL_CLAMP_TO_EDGE};
  GLTexture2D normalBuffer{GL_NEAREST,GL_NEAREST,GL_CLAMP_TO_EDGE,GL_CLAMP_TO_EDGE};
  GLTexture2D positionBuffer{GL_NEAREST,GL_NEAREST,GL_CLAMP_TO_EDGE,GL_CLAMP_TO_EDGE};
  GLTexture2D lampBuffer{GL_NEAREST,GL_NEAREST,GL_CLAMP_TO_EDGE,GL_CLAMP_TO_EDGE};
  GLTexture2D sceneBuffer{GL_LINEAR,GL_LINEAR,GL_CLAMP_TO_EDGE,GL_CLAMP_TO_EDGE};
  GLDepthBuffer gbufferDepth;
  GLFramebuffer gbuffer;
  GLFramebuffer sceneFramebuffer;
  GLBuffer vertices{GL_ARRAY_BUFFER}, indices{GL_ELEMENT_ARRAY_BUFFER}, instances{GL_ARRAY_BUFFER};

  static void append(std::vector<float>& data, const Box& box, const Vec3& color, bool hasWindows=false) {
    data.insert(data.end(), {box.min.x, box.min.y, box.min.z, box.max.x, box.max.y, box.max.z,
                             color.x, color.y, color.z, hasWindows ? 1.0f : 0.0f});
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
    for (int z=0; z<blockCount; ++z) for (int x=0; x<blockCount; ++x) {
      const float left=float(x)*blockPitch-halfSpan, front=float(z)*blockPitch-halfSpan;
      const float w=float(std::min(buildingsPerBlock,citySize-x*buildingsPerBlock))*lotSpacing;
      const float d=float(std::min(buildingsPerBlock,citySize-z*buildingsPerBlock))*lotSpacing;
      append(sceneGeometry,{{left+0.3f,0,front+0.3f},{left+w-0.3f,0.14f,front+d-0.3f}},
             {0.42f,0.44f,0.43f});
    }
    // Stop center-line dashes at intersections, leaving crossing streets clear.
    for (int road=1; road<blockCount; ++road) {
      const float center=float(road)*blockPitch-streetWidth*0.5f-halfSpan;
      for (int block=0; block<blockCount; ++block) {
        const float start=float(block)*blockPitch-halfSpan;
        const float length=float(std::min(buildingsPerBlock,citySize-block*buildingsPerBlock))*lotSpacing;
        for (float along=start+2; along+2.8f<start+length-1; along+=6) {
          append(sceneGeometry,{{center-0.09f,0.01f,along},{center+0.09f,0.025f,along+2.8f}},
                 {0.82f,0.84f,0.78f});
          append(sceneGeometry,{{along,0.01f,center-0.09f},{along+2.8f,0.025f,center+0.09f}},
                 {0.82f,0.84f,0.78f});
        }
      }
    }
  }
  void createStreetLamps() {
    const int blockCount=(citySize+buildingsPerBlock-1)/buildingsPerBlock;
    const float blockPitch=buildingsPerBlock*lotSpacing+streetWidth;
    const float halfSpan=citySpan(citySize)*0.5f;
    const int positionsPerRow=4*(blockCount-1)*blockCount;
    const int lampsPerSegment=positionsPerRow>0 ? std::max(1,(streetLampCount+positionsPerRow-1)/positionsPerRow) : 1;
    std::vector<Vec3> candidates;
    for (int road=1; road<blockCount; ++road) {
      const float center=float(road)*blockPitch-streetWidth*0.5f-halfSpan;
      for (int block=0; block<blockCount; ++block) {
        const float length=float(std::min(buildingsPerBlock,citySize-block*buildingsPerBlock))*lotSpacing;
        for (int slot=0; slot<lampsPerSegment; ++slot) {
          const float along=float(block)*blockPitch-halfSpan+length*float(slot+1)/float(lampsPerSegment+1);
          for (float side : {-1.0f,1.0f}) {
            candidates.push_back({center+side*(streetWidth*0.5f-0.6f),lampHeight,along});
            candidates.push_back({along,lampHeight,center+side*(streetWidth*0.5f-0.6f)});
          }
        }
      }
    }
    // Tiny test cities have no internal streets; place lamps around their perimeter.
    if (candidates.empty()) {
      for (int i=0; i<streetLampCount; ++i) {
        const float angle=float(i)*6.2831853f/streetLampCount;
        const float radius=(halfSpan+3.0f)/std::max(std::abs(std::cos(angle)),std::abs(std::sin(angle)));
        candidates.push_back({radius*std::cos(angle),lampHeight,radius*std::sin(angle)});
      }
    }
    std::vector<GLfloat> lights;
    lights.reserve(streetLampCount*4);
    for (int i=0; i<streetLampCount; ++i) {
      const Vec3 p=candidates[std::size_t(i)*candidates.size()/streetLampCount];
      const bool warm=i%3!=0;
      lights.insert(lights.end(),{p.x,p.y,p.z,warm ? 1.0f : 0.0f});
      append(sceneGeometry,{{p.x-0.09f,0,p.z-0.09f},{p.x+0.09f,p.y-0.18f,p.z+0.09f}},
             {0.18f,0.2f,0.21f});
      append(sceneGeometry,{{p.x-0.35f,p.y-0.18f,p.z-0.35f},{p.x+0.35f,p.y+0.18f,p.z+0.35f}},
             warm ? Vec3{1.0f,0.85f,0.4f} : Vec3{0.55f,0.8f,1.0f});
    }
    lampBuffer.setData(lights,streetLampCount,1);
  }
  void renderScene(const Mat4& vp) {
    gbufferProgram.enable();
    gbufferProgram.setUniform("VP",vp);
    gbufferProgram.setUniform("cameraPosition",cameraPosition);
    gbufferProgram.setTexture("lampBuffer",lampBuffer,4);
    gbufferCube.bind();
    GL(glDrawElementsInstanced(GL_TRIANGLES, 36, GL_UNSIGNED_INT, nullptr, GLsizei(sceneGeometry.size()/10)));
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
    instances.setData(sceneGeometry,10,GL_STATIC_DRAW);
    gbufferCube.connectVertexAttrib(vertices,gbufferProgram,"vertexPosition",3);
    gbufferCube.connectVertexAttrib(vertices,gbufferProgram,"vertexNormal",3,3);
    gbufferCube.connectVertexAttrib(instances,gbufferProgram,"instanceMin",3,0,1);
    gbufferCube.connectVertexAttrib(instances,gbufferProgram,"instanceMax",3,3,1);
    gbufferCube.connectVertexAttrib(instances,gbufferProgram,"instanceColor",3,6,1);
    gbufferCube.connectVertexAttrib(instances,gbufferProgram,"instanceHasWindows",1,9,1);
    gbufferCube.connectIndexBuffer(indices);
  }
  void createCity() {
    sceneGeometry.clear();
    append(sceneGeometry,{{-extent,-0.2f,-extent},{extent,0,extent}},{0.22f,0.25f,0.27f});
    createStreets();
    createStreetLamps();
    const std::array<Vec3, 6> colors{{{0.75f,0.27f,0.2f}, {0.25f,0.58f,0.72f},
      {0.85f,0.65f,0.25f}, {0.45f,0.65f,0.4f}, {0.68f,0.4f,0.65f}, {0.7f,0.73f,0.76f}}};
    for (int z=0; z<citySize; ++z) for (int x=0; x<citySize; ++x) {
      const std::uint32_t seed = std::uint32_t(x)*73856093u ^ std::uint32_t(z)*19349663u;
      const float cx=buildingCoordinate(x), cz=buildingCoordinate(z);
      float y=0.14f, halfWidth=3.0f, halfDepth=3.4f;
      for (int tier=0; tier<2+int(seed%3); ++tier) {
        const float height = tier == 0 ? 5.0f+float(seed%15) : 3.0f+float((seed>>4)%5);
        append(sceneGeometry,{{cx-halfWidth,y,cz-halfDepth},{cx+halfWidth,y+height,cz+halfDepth}},
               colors[(seed+std::uint32_t(tier))%colors.size()],true);
        y += height;
        halfWidth *= 0.78f; halfDepth *= 0.82f;
      }
    }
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
public:
  explicit CityApp(int buildingsPerSide=32) : GLApp(1000,700,1,"12 - Depth of Field"),
    citySize{buildingsPerSide}, extent{citySpan(buildingsPerSide)*0.5f+10}, cameraPosition{0,4,extent+8} {
    if (buildingsPerSide<1) throw GLException{"buildingsPerSide must be positive"};
  }
  void init() override {
    createCity(); setupCube();
    GL(glEnable(GL_DEPTH_TEST)); GL(glDepthFunc(GL_LESS));
    GL(glDisable(GL_CULL_FACE)); GL(glDisable(GL_BLEND)); GL(glDisable(GL_DITHER));
  }
  void resize(const Dimensions win, const Dimensions fb) override {
    GLApp::resize(win,fb);
    width=std::max(1,int(fb.width)); height=std::max(1,int(fb.height));
    // All four render targets start with identical formats and dimensions.
    diffuseBuffer.setEmpty(width,height,4,GLDataType::HALF);
    specularBuffer.setEmpty(width,height,4,GLDataType::HALF);
    normalBuffer.setEmpty(width,height,4,GLDataType::HALF);
    positionBuffer.setEmpty(width,height,4,GLDataType::HALF);
    gbufferDepth.setSize(width,height);
    gbuffer.bind(diffuseBuffer,specularBuffer,normalBuffer,positionBuffer,gbufferDepth);
    if (!gbuffer.checkBinding()) throw GLException{"Four floating-point G-buffer attachments are not supported"};
    sceneBuffer.setEmpty(width,height,4,GLDataType::HALF);
    sceneFramebuffer.bind(sceneBuffer);
    if (!sceneFramebuffer.checkBinding()) throw GLException{"The HDR scene buffer is not supported"};
    GL(glBindFramebuffer(GL_FRAMEBUFFER,0));
    maxMipLevel=std::floor(std::log2(float(std::max(width,height))));
  }
  void draw() override {
    updateCamera();
    const Mat4 vp=projection*view;
    gbuffer.bind(diffuseBuffer,specularBuffer,normalBuffer,positionBuffer,gbufferDepth);
    GL(glClearColor(0.025f,0.035f,0.05f,0));
    GL(glClear(GL_COLOR_BUFFER_BIT | GL_DEPTH_BUFFER_BIT));
    renderScene(vp);
    GL(glBindFramebuffer(GL_FRAMEBUFFER,0));
    sceneFramebuffer.bind(sceneBuffer);
    composite();
    GL(glBindFramebuffer(GL_FRAMEBUFFER,0));
    generateSceneMipmaps(sceneBuffer);
    GL(glViewport(0,0,width,height));
    GL(glClearColor(0.025f,0.035f,0.05f,1));
    GL(glClear(GL_COLOR_BUFFER_BIT | GL_DEPTH_BUFFER_BIT));
    postProcess();
  }
  void composite() {
    GL(glDisable(GL_DEPTH_TEST));
    compositeProgram.enable();
    compositeProgram.setTexture("diffuseBuffer",diffuseBuffer,0);
    compositeProgram.setTexture("specularBuffer",specularBuffer,1);
    compositeProgram.setTexture("normalBuffer",normalBuffer,2);
    compositeProgram.setTexture("positionBuffer",positionBuffer,3);
    compositeProgram.setUniform("cameraPosition",cameraPosition);
    compositeProgram.setTexture("lampBuffer",lampBuffer,4);
    fullscreenArray.bind();
    GL(glDrawArrays(GL_TRIANGLES,0,3));
    GL(glEnable(GL_DEPTH_TEST));
  }
  void postProcess() {
    GL(glDisable(GL_DEPTH_TEST));
    postProcessProgram.enable();
    postProcessProgram.setTexture("diffuseBuffer",diffuseBuffer,0);
    postProcessProgram.setTexture("specularBuffer",specularBuffer,1);
    postProcessProgram.setTexture("normalBuffer",normalBuffer,2);
    postProcessProgram.setTexture("positionBuffer",positionBuffer,3);
    postProcessProgram.setTexture("sceneBuffer",sceneBuffer,4);
    postProcessProgram.setUniform("showGBuffer",showGBuffer ? 1 : 0);
    postProcessProgram.setUniform("cameraPosition",cameraPosition);
    postProcessProgram.setUniform("cameraForward",cameraForward());
    postProcessProgram.setUniform("enableDoF",enableDoF ? 1 : 0);
    postProcessProgram.setUniform("focusDistance",focusDistance);
    postProcessProgram.setUniform("apertureRadius",apertureRadius);
    postProcessProgram.setUniform("maxMipLevel",maxMipLevel);
    postProcessProgram.setUniform("farPlane",farPlane);
    fullscreenArray.bind();
    GL(glDrawArrays(GL_TRIANGLES,0,3));
    GL(glEnable(GL_DEPTH_TEST));
  }
  void keyboard(int key,int,int action,int) override {
    const std::array<int,4> keys{GLENV_KEY_W,GLENV_KEY_A,GLENV_KEY_S,GLENV_KEY_D};
    for (std::size_t i=0; i<keys.size(); ++i) if (key==keys[i]) movementKeys[i]=action!=GLENV_RELEASE;
    if (action!=GLENV_PRESS) return;
    if (key==GLENV_KEY_G) showGBuffer=!showGBuffer;
    if (key==GLENV_KEY_F) enableDoF=!enableDoF;
    if (key==GLENV_KEY_LEFT) focusDistance=std::max(1.0f,focusDistance/1.1f);
    if (key==GLENV_KEY_RIGHT) focusDistance=std::min(farPlane,focusDistance*1.1f);
    if (key==GLENV_KEY_DOWN) apertureRadius=std::max(0.0f,apertureRadius-0.5f);
    if (key==GLENV_KEY_UP) apertureRadius=std::min(64.0f,apertureRadius+0.5f);
    if (key==GLENV_KEY_R) {
      cameraPosition={0,4,extent+8}; yaw=0; pitch=0; movementKeys.fill(false);
      focusDistance=35.0f; apertureRadius=3.0f; enableDoF=true; showGBuffer=false;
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
