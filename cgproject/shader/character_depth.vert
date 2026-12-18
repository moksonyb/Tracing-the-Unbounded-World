#version 330 core

layout(location = 0) in vec3 vertexPosition;
layout(location = 3) in ivec4 vertexJoints;
layout(location = 4) in vec4 vertexWeights;

uniform mat4 MVP;
uniform mat4 jointMatrices[52];

void main() {
    mat4 skinMatrix =
        vertexWeights.x * jointMatrices[vertexJoints.x] +
        vertexWeights.y * jointMatrices[vertexJoints.y] +
        vertexWeights.z * jointMatrices[vertexJoints.z] +
        vertexWeights.w * jointMatrices[vertexJoints.w];
    gl_Position = MVP * skinMatrix * vec4(vertexPosition, 1.0);
}
