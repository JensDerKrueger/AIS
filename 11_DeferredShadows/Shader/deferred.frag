in vec2 texCoords;

uniform sampler2D diffuseBuffer;
uniform sampler2D specularBuffer;
uniform sampler2D normalBuffer;
uniform sampler2D positionBuffer;
uniform sampler2DShadow shadowMap;
uniform vec3 lightPosition;
uniform vec3 cameraPosition;
uniform mat4 worldToShadow;
uniform int showGBuffer;

out vec4 fragColor;

float shadowVisibility(vec3 position, vec3 N, vec3 L) {
  // TODO Task 4:
  // Transform the world-space position into shadow texture space using
  // worldToShadow. If the projected coordinate is outside the shadow map,
  // return 1.0 because the point is not shadowed by this light.
  //
  // Then estimate the visibility with a 3 x 3 PCF filter: sample the shadow map
  // at the center texel and at the eight neighboring texels, add the nine
  // comparison results, and divide by 9. Use a small depth bias before the
  // comparison to reduce self-shadowing.
  return 1.0;
}

vec3 illuminate(vec3 position, vec3 N, vec3 diffuse, vec3 specular, float shininess) {
  vec3 L = normalize(lightPosition - position);
  vec3 V = normalize(cameraPosition - position);
  vec3 R = reflect(-L, N);

  float diffuseWeight = max(dot(N, L), 0.0);
  float specularWeight = 0.0;
  float visibility = 1.0;
  if(diffuseWeight > 0.0) {
    visibility = shadowVisibility(position, N, L);
    specularWeight = pow(max(dot(V, R), 0.0), shininess);
  }

  vec3 ambient = 0.08 * diffuse;
  return ambient + visibility * (diffuseWeight * diffuse + specularWeight * specular);
}

vec3 shadePixel() {
  vec4 diffuse=texture(diffuseBuffer,texCoords);
  if (diffuse.a==0.0) return vec3(0.025,0.035,0.05);
  vec3 position=texture(positionBuffer,texCoords).xyz;
  vec3 N=normalize(texture(normalBuffer,texCoords).rgb*2.0-1.0);
  vec4 specular=texture(specularBuffer,texCoords);
  return illuminate(position,N,diffuse.rgb,specular.rgb,max(1.0,specular.a*128.0));
}

vec3 inspectBuffers() {
  vec2 uv=fract(texCoords*2.0);
  bool right=texCoords.x>=0.5, top=texCoords.y>=0.5;
  if (!right && top) return texture(diffuseBuffer,uv).rgb;
  if (right && top) return texture(specularBuffer,uv).rgb;
  if (!right && !top) return texture(normalBuffer,uv).rgb;
  vec4 position=texture(positionBuffer,uv);
  return position.a==0.0 ? vec3(0.0) : vec3(0.5)+position.xyz*0.003;
}

void main() {
  vec3 result=showGBuffer!=0 ? inspectBuffers() : shadePixel();
  fragColor=vec4(result,1.0);
}
