#version 330 core

// Input
layout(location = 0) in vec3 vertexPosition;
layout(location = 1) in vec3 vertexNormal;
layout(location = 2) in vec2 vertexUV;
layout(location = 3) in ivec4 vertexJoints;
layout(location = 4) in vec4 vertexWeights;

// Output data, to be interpolated for each fragment
out vec3 worldPosition;
out vec3 worldNormal;
out vec2 textureUV;
out vec4 nearLightSpacePosition;
out vec4 farLightSpacePosition;

uniform mat4 MVP;
uniform mat4 Model;
uniform mat4 nearLightSpaceMatrix;
uniform mat4 farLightSpaceMatrix;
uniform mat4 jointMatrices[52];

void main() {
    mat4 skinMatrix =
        vertexWeights.x * jointMatrices[vertexJoints.x] +
        vertexWeights.y * jointMatrices[vertexJoints.y] +
        vertexWeights.z * jointMatrices[vertexJoints.z] +
        vertexWeights.w * jointMatrices[vertexJoints.w];

    vec4 skinnedPosition = skinMatrix * vec4(vertexPosition, 1.0);
    vec3 skinnedNormal = mat3(skinMatrix) * vertexNormal;

    vec4 world = Model * skinnedPosition;
    gl_Position = MVP * skinnedPosition;
    worldPosition = world.xyz;
    worldNormal = normalize(
        transpose(inverse(mat3(Model))) * skinnedNormal);
    textureUV = vertexUV;
    nearLightSpacePosition = nearLightSpaceMatrix * world;
    farLightSpacePosition = farLightSpaceMatrix * world;
}
