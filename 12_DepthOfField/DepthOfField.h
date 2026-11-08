#pragma once
#include <GLTexture2D.h>
#include <string>

inline void generateSceneMipmaps(GLTexture2D& sceneBuffer) {
  // TODO Task 1: Generate the mip chain of the completed HDR lighting image.
  // Enable linear magnification and trilinear minification. Do not change
  // the G-buffer textures or the lamp data texture.
  (void)sceneBuffer;
}

static const std::string depthOfFieldFragmentShader = R"(
uniform sampler2D sceneBuffer;
uniform sampler2D diffuseBuffer;
uniform sampler2D specularBuffer;
uniform sampler2D normalBuffer;
uniform sampler2D positionBuffer;
uniform int showGBuffer;
uniform int enableDoF;
uniform vec3 cameraPosition;
uniform vec3 cameraForward;
uniform float focusDistance;
uniform float apertureRadius;
uniform float maxMipLevel;
uniform float farPlane;
in vec2 texCoords;
out vec4 fragColor;

float depthOfFieldLod(vec3 position) {
  // TODO Task 2: Project the sharp world position onto the camera axis and
  // convert its distance from the focus plane into a fractional mip level.
  // Return zero when disabled, at the focus plane, or with zero aperture.
  return 0.0;
}

vec3 depthOfFieldColor() {
  // TODO Task 3: Read the sharp position, select the LOD and sample sceneBuffer
  // with textureLod(). For the background, use a position on the far plane.
  // Do not filter the G-buffer or recompute illumination here.
  return textureLod(sceneBuffer,texCoords,0.0).rgb;
}
)" + gbufferInspectionShader + R"(
void main() {
  if (showGBuffer!=0) {
    fragColor=vec4(inspectBuffers(),1.0);
  } else {
    vec3 linearColor=depthOfFieldColor();
    vec3 mapped=linearColor/(vec3(1.0)+linearColor);
    fragColor=vec4(pow(mapped,vec3(1.0/2.2)),1.0);
  }
})";
