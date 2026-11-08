#include <algorithm>
#include <ImageLoader.h>
#include <GLApp.h>
#include <Vec2.h>
#include <GLFramebuffer.h>

#include "Teapot.h"
#include "UnitPlane.h"

static const std::string shadowVertexShader{R"(uniform mat4 MVP;
in vec3 vertexPosition;

void main() {
  gl_Position = MVP * vec4(vertexPosition, 1.0);
})"};

static const std::string shadowFragmentShader{R"(void main() {})"};

class LightProperties {
public:
  float degreesPerSecond{45.0f};
  float angle{0};
};

class MyGLApp : public GLApp {
public:
  LightProperties light;
  Mat4 projectionMatrix;

  GLTexture2D stonesDiffuse{GL_LINEAR, GL_LINEAR};
  GLTexture2D stonesSpecular{GL_LINEAR, GL_LINEAR};
  GLTexture2D stonesNormals{GL_LINEAR, GL_LINEAR};
  GLTexture2D udeNormals{GL_LINEAR, GL_LINEAR};

  GLTexture2D diffuseBuffer, specularBuffer, normalBuffer, positionBuffer;
  GLDepthBuffer gbufferDepth;
  GLFramebuffer gbuffer;
  int width{800}, height{600};

  GLProgram gbufferProgram;
  GLProgram compositeProgram;
  GLProgram shadowProgram;

  GLDepthTexture shadowMap{GL_LINEAR, GL_LINEAR};
  GLFramebuffer shadowFramebuffer;

  GLArray planeArray;
  GLBuffer planePosBuffer{GL_ARRAY_BUFFER};
  GLBuffer planeNormalBuffer{GL_ARRAY_BUFFER};
  GLBuffer planeTangBuffer{GL_ARRAY_BUFFER};
  GLBuffer planeBinBuffer{GL_ARRAY_BUFFER};
  GLBuffer planeTexCoordBuffer{GL_ARRAY_BUFFER};

  GLArray teapotArray;
  GLBuffer teapotPosBuffer{GL_ARRAY_BUFFER};
  GLBuffer teapotNormalBuffer{GL_ARRAY_BUFFER};
  GLBuffer teapotTangBuffer{GL_ARRAY_BUFFER};
  GLBuffer teapotBinBuffer{GL_ARRAY_BUFFER};
  GLBuffer teapotTexCoordBuffer{GL_ARRAY_BUFFER};
  GLBuffer teapotIndexBuffer{GL_ELEMENT_ARRAY_BUFFER};

  GLArray fullscreenArray;

  bool showGBuffer{false};
  bool leftMouseDown{false};
  bool rightMouseDown{false};
  bool controlDown{false};

  bool cameraActive{false};
  bool firstCameraUpdate{true};
  Vec3 viewPosition = {0, 0, 100};
  Vec3 viewRotation = {-45, 0, 0};
  Vec2 mouse = {0, 0};
  float mouseSensitivity{0.15f};
  float mousewheelFactor{10.0f};

  Mat4 viewMatrix;
  Mat4 lightModelMatrix;
  Mat4 lightProjectionMatrix;
  Mat4 lightViewMatrix;
  Mat4 worldToShadowMatrix;
  const Mat4 clipToTextureMatrix{
    0.5f, 0.0f, 0.0f, 0.5f,
    0.0f, 0.5f, 0.0f, 0.5f,
    0.0f, 0.0f, 0.5f, 0.5f,
    0.0f, 0.0f, 0.0f, 1.0f
  };
  Vec3 lightPosition;
  Vec3 cameraPosition;

  MyGLApp() :
  GLApp(800, 600, 1, "11 - Deferred Shadows"),
  gbufferProgram{GLProgram::createFromFile("gbuffer.vert", "gbuffer.frag", "", false, true)},
  compositeProgram{GLProgram::createFromFile("deferred.vert", "deferred.frag", "", false, true)},
  shadowProgram{GLProgram::createFromString(shadowVertexShader, shadowFragmentShader, "", false, true)}
  {
    shadowMap.setEmpty(2048, 2048);
  }

  virtual void init() override {
    setupTextures();
    setupGeometry();
    GL(glDisable(GL_CULL_FACE));
    GL(glEnable(GL_DEPTH_TEST));
    GL(glDepthFunc(GL_LESS));
    GL(glClearColor(0.0f, 0.0f, 0.0f, 1.0f));
    setAnimation(false);
    resetAnimation();
  }

  void setupTextures() {
    Image image = ImageLoader::load("Stones_Diffuse.png");
    stonesDiffuse.setData(image.data, image.width, image.height, image.componentCount);

    image = ImageLoader::load("Stones_Specular.png");
    stonesSpecular.setData(image.data, image.width, image.height, image.componentCount);

    image = ImageLoader::load("Stones_Normals.png");
    stonesNormals.setData(image.data, image.width, image.height, image.componentCount);

    image = ImageLoader::load("teapot_normals.png");
    udeNormals.setData(image.data, image.width, image.height, image.componentCount);
  }

  virtual void animate(double animationTime) override {
    light.angle = light.degreesPerSecond * float(animationTime);
  }

  void updateState() {
    viewMatrix = Mat4::lookAt(viewPosition, {0, 0, 0}, {0, 1, 0});

    viewMatrix = viewMatrix * Mat4::rotationX(viewRotation[0]);
    viewMatrix = viewMatrix * Mat4::rotationY(viewRotation[1]);
    viewMatrix = viewMatrix * Mat4::rotationZ(viewRotation[2]);

    lightModelMatrix = Mat4::rotationY(light.angle) * Mat4::translation(-80, 60, 80);
    lightPosition = lightModelMatrix * Vec3{0, 0, 0};
    cameraPosition = Mat4::inverse(viewMatrix) * Vec3{0, 0, 0};

    // TODO Task 1:
    // Build the matrices used for shadow mapping. The shadow map is rendered
    // from the light position, so compute a light projection matrix and a
    // light view matrix. Then build worldToShadowMatrix by applying the
    // clip-to-texture transform after the light projection and light view
    // matrices. As in exercise 10, the G-buffer stores world-space positions,
    // so no camera-space conversion is needed in the deferred shader.
  }

  void setGBufferMatrices(const Mat4& vp, const Mat4& modelMatrix) {
    gbufferProgram.setUniform("VP", vp);
    gbufferProgram.setUniform("modelMatrix", modelMatrix);
    gbufferProgram.setUniform("normalMatrix", Mat4::transpose(Mat4::inverse(modelMatrix)));
  }

  void setGBufferMaterial(const Vec3& diffuse,
                          const Vec3& specular,
                          const float shininess,
                          const float texCoordScale,
                          const int useDiffuseTexture,
                          const int useSpecularTexture,
                          const int useNormalTexture) {
    gbufferProgram.setUniform("materialDiffuse", diffuse);
    gbufferProgram.setUniform("materialSpecular", specular);
    gbufferProgram.setUniform("shininess", shininess);
    gbufferProgram.setUniform("texCoordScale", texCoordScale);
    gbufferProgram.setUniform("useDiffuseTexture", useDiffuseTexture);
    gbufferProgram.setUniform("useSpecularTexture", useSpecularTexture);
    gbufferProgram.setUniform("useNormalTexture", useNormalTexture);
  }

  void renderScene(const Mat4& vp) {
    gbufferProgram.enable();

    Mat4 modelMatrix = Mat4::scaling(100, 100, 100);
    setGBufferMatrices(vp, modelMatrix);
    setGBufferMaterial({1, 1, 1}, {1, 1, 1}, 50.0f, 8.0f, 1, 1, 1);
    gbufferProgram.setTexture("diffuseTexture", stonesDiffuse, 0);
    gbufferProgram.setTexture("specularTexture", stonesSpecular, 1);
    gbufferProgram.setTexture("normalTexture", stonesNormals, 2);
    planeArray.bind();
    GL(glDrawArrays(GL_TRIANGLES, 0, sizeof(UnitPlane::vertices) / (3 * sizeof(UnitPlane::vertices[0]))));

    modelMatrix = {};
    setGBufferMatrices(vp, modelMatrix);
    setGBufferMaterial({0.10f, 0.28f, 0.85f}, {1.0f, 1.0f, 1.0f}, 80.0f, 1.0f, 0, 0, 1);
    gbufferProgram.setTexture("normalTexture", udeNormals, 2);
    teapotArray.bind();
    GL(glDrawElements(GL_TRIANGLES, sizeof(Teapot::indices) / sizeof(Teapot::indices[0]), GL_UNSIGNED_INT, (void*)0));
  }

  void renderSceneToShadowMap() {
    shadowProgram.enable();

    // TODO Task 2:
    // Render the same scene as in renderScene, but with shadowProgram.
    // This pass only writes depth into the shadow map. For each object, set
    // MVP = lightProjectionMatrix * lightViewMatrix * modelMatrix, bind the
    // corresponding vertex array, and draw it.
  }

  void composite() {
    GL(glDisable(GL_DEPTH_TEST));
    compositeProgram.enable();
    compositeProgram.setTexture("diffuseBuffer", diffuseBuffer, 0);
    compositeProgram.setTexture("specularBuffer", specularBuffer, 1);
    compositeProgram.setTexture("normalBuffer", normalBuffer, 2);
    compositeProgram.setTexture("positionBuffer", positionBuffer, 3);
    compositeProgram.setUniform("showGBuffer", showGBuffer ? 1 : 0);
    compositeProgram.setUniform("cameraPosition", cameraPosition);
    compositeProgram.setUniform("lightPosition", lightPosition);

    // TODO Task 3:
    // Pass worldToShadowMatrix as worldToShadow to the deferred shader and
    // bind shadowMap to an additional texture unit. The shader already
    // receives the G-buffer textures above.

    fullscreenArray.bind();
    GL(glDrawArrays(GL_TRIANGLES, 0, 3));
    GL(glEnable(GL_DEPTH_TEST));
  }

  virtual void draw() override {
    updateState();

    const Mat4 vp = projectionMatrix * viewMatrix;

    // TODO Task 2:
    // First render the shadow map. Bind shadowFramebuffer with shadowMap,
    // switch the viewport to the shadow map resolution, clear depth, enable a
    // small polygon offset, render the scene from the light, disable polygon
    // offset again, and unbind the framebuffer.

    gbuffer.bind(diffuseBuffer, specularBuffer, normalBuffer, positionBuffer, gbufferDepth);
    GL(glViewport(0, 0, width, height));
    GL(glClearColor(0.025f, 0.035f, 0.05f, 0));
    GL(glClear(GL_COLOR_BUFFER_BIT | GL_DEPTH_BUFFER_BIT));
    renderScene(vp);
    GL(glBindFramebuffer(GL_FRAMEBUFFER, 0));

    GL(glViewport(0, 0, width, height));
    GL(glClearColor(0.025f, 0.035f, 0.05f, 1));
    GL(glClear(GL_COLOR_BUFFER_BIT | GL_DEPTH_BUFFER_BIT));
    composite();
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
    GL(glBindFramebuffer(GL_FRAMEBUFFER,0));
    projectionMatrix = Mat4::perspective(60.0f, float(width)/float(height), 0.1f, 10000.0f);
  }

  void setupGeometry() {
    planePosBuffer.setData(UnitPlane::vertices,
                           sizeof(UnitPlane::vertices) / sizeof(UnitPlane::vertices[0]),
                           3, GL_STATIC_DRAW);
    planeArray.connectVertexAttrib(planePosBuffer, gbufferProgram, "vertexPosition", 3);
    // TODO Task 2:
    // Connect the plane position buffer to shadowProgram as well. The depth-only
    // shadow shader only needs vertex positions.
    planeNormalBuffer.setData(UnitPlane::normals,
                              sizeof(UnitPlane::normals) / sizeof(UnitPlane::normals[0]),
                              3, GL_STATIC_DRAW);
    planeArray.connectVertexAttrib(planeNormalBuffer, gbufferProgram, "vertexNormal", 3);
    planeTangBuffer.setData(UnitPlane::tangents,
                            sizeof(UnitPlane::tangents) / sizeof(UnitPlane::tangents[0]),
                            3, GL_STATIC_DRAW);
    planeArray.connectVertexAttrib(planeTangBuffer, gbufferProgram, "vertexTangent", 3);
    planeBinBuffer.setData(UnitPlane::binormals,
                           sizeof(UnitPlane::binormals) / sizeof(UnitPlane::binormals[0]),
                           3, GL_STATIC_DRAW);
    planeArray.connectVertexAttrib(planeBinBuffer, gbufferProgram, "vertexBinormal", 3);
    planeTexCoordBuffer.setData(UnitPlane::texCoords,
                                sizeof(UnitPlane::texCoords) / sizeof(UnitPlane::texCoords[0]),
                                2, GL_STATIC_DRAW);
    planeArray.connectVertexAttrib(planeTexCoordBuffer, gbufferProgram, "vertexTexCoords", 2);

    teapotPosBuffer.setData(Teapot::vertices,
                            sizeof(Teapot::vertices) / sizeof(Teapot::vertices[0]),
                            3, GL_STATIC_DRAW);
    teapotArray.connectVertexAttrib(teapotPosBuffer, gbufferProgram, "vertexPosition", 3);
    // TODO Task 2:
    // Connect the teapot position buffer to shadowProgram as well.
    teapotNormalBuffer.setData(Teapot::normals,
                               sizeof(Teapot::normals) / sizeof(Teapot::normals[0]),
                               3, GL_STATIC_DRAW);
    teapotArray.connectVertexAttrib(teapotNormalBuffer, gbufferProgram, "vertexNormal", 3);
    teapotTangBuffer.setData(Teapot::tangents,
                             sizeof(Teapot::tangents) / sizeof(Teapot::tangents[0]),
                             3, GL_STATIC_DRAW);
    teapotArray.connectVertexAttrib(teapotTangBuffer, gbufferProgram, "vertexTangent", 3);
    teapotBinBuffer.setData(Teapot::binormals,
                            sizeof(Teapot::binormals) / sizeof(Teapot::binormals[0]),
                            3, GL_STATIC_DRAW);
    teapotArray.connectVertexAttrib(teapotBinBuffer, gbufferProgram, "vertexBinormal", 3);
    teapotTexCoordBuffer.setData(Teapot::texCoords,
                                 sizeof(Teapot::texCoords) / sizeof(Teapot::texCoords[0]),
                                 3, GL_STATIC_DRAW);
    teapotArray.connectVertexAttrib(teapotTexCoordBuffer, gbufferProgram, "vertexTexCoords", 3);
    teapotIndexBuffer.setData(Teapot::indices, sizeof(Teapot::indices) / sizeof(Teapot::indices[0]));
  }

  virtual void keyboard(int key, int scancode, int action, int mods) override {
    if (key == GLENV_KEY_LEFT_CONTROL) controlDown = action == GLENV_PRESS;

    if (action == GLENV_PRESS) {
      switch (key) {
        case GLENV_KEY_ESCAPE:
          closeWindow();
          break;
        case GLENV_KEY_SPACE:
          setAnimation(!getAnimation());
          break;
        case GLENV_KEY_G:
          showGBuffer = !showGBuffer;
          break;
        case GLENV_KEY_R:
          resetAnimation();
          viewPosition = Vec3{0, 0, 100};
          viewRotation = Vec3{-45, 0, 0};
          showGBuffer = false;
          break;
      }
    }
  }

  virtual void mouseMove(double xPosition, double yPosition) override {
    if (cameraActive) {
      if (firstCameraUpdate) {
        mouse[0] = float(xPosition);
        mouse[1] = float(yPosition);
        firstCameraUpdate = false;
      }

      if (leftMouseDown) {
        viewRotation[0] += (mouse[1] - float(yPosition)) * mouseSensitivity;
        viewRotation[1] += (mouse[0] - float(xPosition)) * mouseSensitivity;
      } else if (rightMouseDown) {
        const float f = 0.6f;
        if (!controlDown) {
          viewPosition[0] -= (mouse[0] - float(xPosition)) * mouseSensitivity * f;
          viewPosition[1] += (mouse[1] - float(yPosition)) * mouseSensitivity * f;
        } else {
          viewPosition[2] -= (mouse[1] - float(yPosition)) * mouseSensitivity * f;
        }
      }
      mouse[0] = float(xPosition);
      mouse[1] = float(yPosition);
    }
  }

  virtual void mouseButton(int button, int action, int mods, double xPosition, double yPosition) override {
    if (button == GLENV_MOUSE_BUTTON_RIGHT) rightMouseDown = action == GLENV_MOUSE_PRESS;
    if (button == GLENV_MOUSE_BUTTON_LEFT) leftMouseDown = action == GLENV_MOUSE_PRESS;

    if ((button == GLENV_MOUSE_BUTTON_LEFT ||
         button == GLENV_MOUSE_BUTTON_RIGHT) && action == GLENV_MOUSE_PRESS) {
      mouse[0] = static_cast<float>(xPosition);
      mouse[1] = static_cast<float>(yPosition);
      cameraActive = true;
      firstCameraUpdate = true;
    } else if ((button == GLENV_MOUSE_BUTTON_LEFT ||
                button == GLENV_MOUSE_BUTTON_RIGHT) && action == GLENV_MOUSE_RELEASE) {
      cameraActive = false;
      firstCameraUpdate = false;
    }
  }

  virtual void mouseWheel(double xOffset, double yOffset, double xPosition, double yPosition) override {
    const float f = viewPosition[2] / mousewheelFactor;
    viewPosition[0] -= float(xOffset) * f;
    viewPosition[2] -= float(yOffset) * f;
  }
};


#ifdef _WIN32
#include <Windows.h>

INT WinMain(HINSTANCE hInstance, HINSTANCE hPrevInstance, PSTR lpCmdLine, INT nCmdShow) {
  std::vector<std::string> args = getArgsWindows();
#else
int main(int argc, char** argv) {
  std::vector<std::string> args{ argv + 1, argv + argc };
#endif
  try {
    MyGLApp myApp;
    myApp.run();
  }
  catch (const GLException& e) {
    std::stringstream ss;
    ss << "Insufficient OpenGL Support " << e.what();
#ifndef _WIN32
    std::cerr << ss.str().c_str() << std::endl;
#else
    MessageBoxA(
      NULL,
      ss.str().c_str(),
      "OpenGL Error",
      MB_ICONERROR | MB_OK
    );
#endif
    return EXIT_FAILURE;
  }
  return EXIT_SUCCESS;
}

