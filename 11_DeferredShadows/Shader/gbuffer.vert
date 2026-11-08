in vec3 vertexPosition;
in vec3 vertexNormal;
in vec3 vertexTangent;
in vec3 vertexBinormal;
in vec2 vertexTexCoords;

uniform mat4 VP;
uniform mat4 modelMatrix;
uniform mat4 normalMatrix;
uniform float texCoordScale;

out vec3 worldPosition;
out vec3 normal;
out vec3 tangent;
out vec3 binormal;
out vec2 texCoords;

void main() {
  worldPosition = vec3(modelMatrix * vec4(vertexPosition, 1.0));
  gl_Position = VP * vec4(worldPosition, 1.0);
  normal = normalize((normalMatrix * vec4(vertexNormal, 0.0)).xyz);
  tangent = normalize((modelMatrix * vec4(vertexTangent, 0.0)).xyz);
  binormal = normalize((modelMatrix * vec4(vertexBinormal, 0.0)).xyz);
  texCoords = vertexTexCoords * texCoordScale;
}
