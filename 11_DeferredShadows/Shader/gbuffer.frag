in vec3 worldPosition;
in vec3 normal;
in vec3 tangent;
in vec3 binormal;
in vec2 texCoords;

uniform sampler2D diffuseTexture;
uniform sampler2D specularTexture;
uniform sampler2D normalTexture;

uniform vec3 materialDiffuse;
uniform vec3 materialSpecular;
uniform float shininess;
uniform int useDiffuseTexture;
uniform int useSpecularTexture;
uniform int useNormalTexture;

layout(location = 0) out vec4 outDiffuse;
layout(location = 1) out vec4 outSpecular;
layout(location = 2) out vec4 outNormal;
layout(location = 3) out vec4 outPosition;

vec3 surfaceMaterial() {
  vec3 diffuse = materialDiffuse;
  if(useDiffuseTexture != 0) {
    diffuse *= texture(diffuseTexture, texCoords).rgb;
  }
  return diffuse;
}

vec3 surfaceSpecular() {
  vec3 specular = materialSpecular;
  if(useSpecularTexture != 0) {
    specular *= texture(specularTexture, texCoords).rgb;
  }
  return specular;
}

void main() {
  vec3 N = normalize(normal);

  if(useNormalTexture != 0) {
    vec3 T = normalize(tangent);
    vec3 B = normalize(binormal);
    vec3 normalMap = texture(normalTexture, texCoords).xyz * 2.0 - vec3(1.0);
    normalMap = normalize(normalMap);
    N = normalize(mat3(T, B, N) * normalMap);
  }

  outDiffuse = vec4(surfaceMaterial(), 1.0);
  outSpecular = vec4(surfaceSpecular(), shininess / 128.0);
  outNormal = vec4(N * 0.5 + vec3(0.5), 1.0);
  outPosition = vec4(worldPosition, 1.0);
}
