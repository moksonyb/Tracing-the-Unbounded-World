#version 330 core

layout(location = 0) in vec3 vertexPosition;
layout(location = 1) in vec3 vertexNormal;
layout(location = 2) in vec2 vertexUV;

uniform mat4 MVP;
uniform mat4 Model;
uniform mat4 nearLightSpaceMatrix;
uniform mat4 farLightSpaceMatrix;

out vec3 worldPosition;
out vec3 worldNormal;
out vec2 uv;
out vec4 nearLightSpacePosition;
out vec4 farLightSpacePosition;

void main() {
    vec4 world = Model * vec4(vertexPosition, 1.0);
    worldPosition = world.xyz;
    worldNormal = normalize(transpose(inverse(mat3(Model))) * vertexNormal);
    uv = vertexUV;
    nearLightSpacePosition = nearLightSpaceMatrix * world;
    farLightSpacePosition = farLightSpaceMatrix * world;
    gl_Position = MVP * vec4(vertexPosition, 1.0);
}
