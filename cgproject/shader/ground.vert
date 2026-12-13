#version 330 core

layout(location = 0) in vec3 vertexPosition;
layout(location = 1) in vec3 vertexColor;
layout(location = 2) in vec2 vertexUV;

uniform mat4 MVP;
uniform mat4 Model;
uniform mat4 nearLightSpaceMatrix;
uniform mat4 farLightSpaceMatrix;

out vec3 color;
out vec2 uv;
out vec3 worldPosition;
out vec4 nearLightSpacePosition;
out vec4 farLightSpacePosition;

void main() {
    vec4 world = Model * vec4(vertexPosition, 1.0);
    gl_Position = MVP * vec4(vertexPosition, 1.0);
    color = vertexColor;
    uv = vertexUV;
    worldPosition = world.xyz;
    nearLightSpacePosition = nearLightSpaceMatrix * world;
    farLightSpacePosition = farLightSpaceMatrix * world;
}
