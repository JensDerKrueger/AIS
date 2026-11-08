#pragma once
#include <string>

static const std::string gbufferFragmentShader = R"(
in vec3 normal;
in vec3 worldPosition;
in vec3 color;
flat in float hasWindows;
layout(location=0) out vec4 outDiffuse;
layout(location=1) out vec4 outSpecular;
layout(location=2) out vec4 outNormal;
layout(location=3) out vec4 outPosition;

float windowMask() {
  if (hasWindows<0.5 || abs(normal.y)>=0.5 || worldPosition.y<=0.5) return 0.0;
  vec2 uv=vec2(abs(normal.x)>0.5 ? worldPosition.z : worldPosition.x, worldPosition.y);
  vec2 cell=fract(uv*vec2(0.8,0.65));
  return step(0.25,cell.x)*step(cell.x,0.7)*step(0.3,cell.y)*step(cell.y,0.75);
}

vec3 surfaceMaterial() {
  return mix(color,vec3(0.12,0.18,0.22),windowMask());
}

vec3 surfaceSpecular() {
  return vec3(0.6)*windowMask();
}

void main() {
  outDiffuse=vec4(surfaceMaterial(),1.0);
  outSpecular=vec4(surfaceSpecular(),24.0/128.0);
  outNormal=vec4(normalize(normal)*0.5+0.5,1.0);
  outPosition=vec4(worldPosition,1.0);
})";

static const std::string compositeVertexShader = R"(
out vec2 texCoords;
void main() {
  vec2 p=vec2(float((gl_VertexID<<1)&2),float(gl_VertexID&2));
  texCoords=p;
  gl_Position=vec4(p*2.0-1.0,0.0,1.0);
})";

static const std::string compositeFragmentShader = R"(
uniform sampler2D diffuseBuffer;
uniform sampler2D specularBuffer;
uniform sampler2D normalBuffer;
uniform sampler2D positionBuffer;
in vec2 texCoords;
out vec4 fragColor;

)" + cityLightingShader + R"(
vec3 shadePixel() {
  vec4 diffuse=texture(diffuseBuffer,texCoords);
  if (diffuse.a==0.0) {
    vec3 mapped=pow(vec3(0.025,0.035,0.05),vec3(2.2));
    return mapped/(vec3(1.0)-mapped);
  }
  vec3 position=texture(positionBuffer,texCoords).xyz;
  vec3 N=normalize(texture(normalBuffer,texCoords).rgb*2.0-1.0);
  vec4 specular=texture(specularBuffer,texCoords);
  return illuminate(position,N,diffuse.rgb,specular.rgb,max(1.0,specular.a*128.0));
}

void main() {
  fragColor=vec4(shadePixel(),1.0);
})";

static const std::string gbufferInspectionShader = R"(
vec3 inspectBuffers() {
  vec2 uv=fract(texCoords*2.0);
  bool right=texCoords.x>=0.5, top=texCoords.y>=0.5;
  if (!right && top) return texture(diffuseBuffer,uv).rgb;
  if (right && top) return texture(specularBuffer,uv).rgb;
  if (!right && !top) return texture(normalBuffer,uv).rgb;
  vec4 position=texture(positionBuffer,uv);
  return position.a==0.0 ? vec3(0.0) : vec3(0.5)+position.xyz*0.003;
}

)";
