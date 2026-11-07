#pragma once
#include <string>

static constexpr int streetLampCount=400;

// Shared by forward and deferred shading so both evaluate the same lighting.
static const std::string cityLightingShader="\nconst int streetLampCount="+std::to_string(streetLampCount)+R"(;
// Each texel stores the world position in XYZ and cool (0) or warm (1) light in W.
uniform sampler2D lampBuffer;
uniform vec3 cameraPosition;

vec3 illuminate(vec3 position, vec3 N, vec3 diffuse, vec3 specular, float shininess) {
  vec3 V=normalize(cameraPosition-position);
  vec3 daylight=normalize(vec3(0.4,1.0,0.3));
  vec3 result=diffuse*0.01*max(dot(N,daylight),0.0);
  for (int i=0; i<streetLampCount; ++i) {
    vec4 lamp=texelFetch(lampBuffer,ivec2(i,0),0);
    vec3 toLight=lamp.xyz-position;
    vec3 lightColor=mix(vec3(1.5,2.6,3.5),vec3(3.5,2.5,1.2),lamp.w);
    float distanceSquared=max(dot(toLight,toLight),0.0001);
    float distanceToLight=sqrt(distanceSquared);
    vec3 L=toLight/distanceToLight;
    float diffuseWeight=max(dot(N,L),0.0);
    float specularWeight=pow(max(dot(V,reflect(-L,N)),0.0),shininess);
    specularWeight*=step(0.0001,diffuseWeight);
    float rangeWeight=1.0-smoothstep(6.0,9.0,distanceToLight);
    float attenuation=rangeWeight/(1.0+0.08*distanceToLight+0.035*distanceSquared);
    float downwardWeight=0.25+0.75*max(L.y,0.0);
    result+=(diffuse*diffuseWeight+specular*specularWeight)*lightColor*attenuation*downwardWeight;
  }
  vec3 mapped=result/(vec3(1.0)+result);
  return pow(mapped,vec3(1.0/2.2));
}
)";
