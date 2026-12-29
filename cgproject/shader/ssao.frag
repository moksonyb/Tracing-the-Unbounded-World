#version 330 core

in vec2 textureUV;
out float ambientOcclusion;

uniform sampler2D depthTexture;
uniform sampler2D noiseTexture;
uniform mat4 inverseProjection;
uniform mat4 projection;
uniform vec2 depthTexelSize;
uniform vec2 noiseScale;
uniform vec3 samples[64];
uniform float sampleRadius;
uniform float depthBias;
uniform float strength;

vec3 reconstructViewPosition(vec2 uv) {
    float depth = texture(depthTexture, uv).r;
    vec4 clipPosition = vec4(uv * 2.0 - 1.0, depth * 2.0 - 1.0, 1.0);
    vec4 viewPosition = inverseProjection * clipPosition;
    return viewPosition.xyz / viewPosition.w;
}

void main() {
    float depth = texture(depthTexture, textureUV).r;
    if (depth >= 0.99999) {
        ambientOcclusion = 1.0;
        return;
    }

    vec3 position = reconstructViewPosition(textureUV);
    vec2 leftUV = clamp(textureUV - vec2(depthTexelSize.x, 0.0),
        vec2(0.0), vec2(1.0));
    vec2 rightUV = clamp(textureUV + vec2(depthTexelSize.x, 0.0),
        vec2(0.0), vec2(1.0));
    vec2 downUV = clamp(textureUV - vec2(0.0, depthTexelSize.y),
        vec2(0.0), vec2(1.0));
    vec2 upUV = clamp(textureUV + vec2(0.0, depthTexelSize.y),
        vec2(0.0), vec2(1.0));
    float leftDepth = texture(depthTexture, leftUV).r;
    float rightDepth = texture(depthTexture, rightUV).r;
    float downDepth = texture(depthTexture, downUV).r;
    float upDepth = texture(depthTexture, upUV).r;
    vec3 leftPosition = reconstructViewPosition(leftUV);
    vec3 rightPosition = reconstructViewPosition(rightUV);
    vec3 downPosition = reconstructViewPosition(downUV);
    vec3 upPosition = reconstructViewPosition(upUV);
    vec3 horizontalDelta = abs(rightDepth - depth) < abs(leftDepth - depth)
        ? rightPosition - position : position - leftPosition;
    vec3 verticalDelta = abs(upDepth - depth) < abs(downDepth - depth)
        ? upPosition - position : position - downPosition;
    vec3 normalCandidate = cross(horizontalDelta, verticalDelta);
    vec3 normal = dot(normalCandidate, normalCandidate) > 0.00000001
        ? normalize(normalCandidate) : normalize(-position);
    if (dot(normal, -position) < 0.0)
        normal = -normal;

    vec3 randomVector = texture(
        noiseTexture, textureUV * noiseScale).xyz;
    vec3 tangent = randomVector - normal * dot(randomVector, normal);
    if (dot(tangent, tangent) < 0.0001) {
        vec3 axis = abs(normal.z) < 0.9
            ? vec3(0.0, 0.0, 1.0) : vec3(0.0, 1.0, 0.0);
        tangent = cross(normal, axis);
    }
    tangent = normalize(tangent);
    vec3 bitangent = cross(normal, tangent);
    mat3 tangentBasis = mat3(tangent, bitangent, normal);

    float occlusion = 0.0;
    float effectiveBias = max(depthBias, abs(position.z) * 0.001);
    for (int i = 0; i < 64; ++i) {
        vec3 samplePosition = position +
            tangentBasis * samples[i] * sampleRadius;
        vec4 clipPosition = projection * vec4(samplePosition, 1.0);
        if (clipPosition.w <= 0.0001)
            continue;

        vec3 normalizedPosition = clipPosition.xyz / clipPosition.w;
        if (normalizedPosition.z < -1.0 || normalizedPosition.z > 1.0)
            continue;
        vec2 sampleUV = normalizedPosition.xy * 0.5 + 0.5;
        if (sampleUV.x < 0.0 || sampleUV.x > 1.0 ||
            sampleUV.y < 0.0 || sampleUV.y > 1.0)
            continue;

        float sampleDepth = texture(depthTexture, sampleUV).r;
        if (sampleDepth >= 0.99999)
            continue;
        vec3 surfacePosition = reconstructViewPosition(sampleUV);
        float rangeWeight = smoothstep(0.0, 1.0,
            sampleRadius /
                max(abs(position.z - surfacePosition.z), 0.0001));
        float isOccluded = step(
            samplePosition.z + effectiveBias, surfacePosition.z);
        occlusion += isOccluded * rangeWeight;
    }

    ambientOcclusion = clamp(
        1.0 - strength * occlusion / 64.0, 0.55, 1.0);
}
