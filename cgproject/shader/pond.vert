#version 330 core

layout(location = 0) in vec3 vertexPosition;
layout(location = 1) in vec2 vertexUV;

uniform mat4 MVP;
uniform mat4 Model;
uniform mat4 reflectionViewProjection;

out vec2 pondPosition;
out vec2 reflectionUV;

void main() {
    vec4 worldPosition = Model * vec4(vertexPosition, 1.0);
    vec4 reflectedPosition = reflectionViewProjection * worldPosition;
    pondPosition = vertexPosition.xz;
    reflectionUV = reflectedPosition.xy / reflectedPosition.w * 0.5 + 0.5;
    gl_Position = MVP * vec4(vertexPosition, 1.0);
}
