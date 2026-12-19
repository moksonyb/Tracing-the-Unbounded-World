#version 330 core

in vec2 textureUV;
out float ambientOcclusion;

uniform sampler2D depthTexture;
uniform mat4 inverseProjection;
uniform mat4 projection;
uniform vec2 depthTexelSize;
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
    vec3 normalCandidate = cross(
        horizontalDelta, verticalDelta);
    vec3 normal = dot(normalCandidate, normalCandidate) > 0.00000001
        ? normalize(normalCandidate) : normalize(-position);
    vec3 viewDirection = normalize(-position);
    if (dot(normal, viewDirection) < 0.0)
        normal = -normal;

    float ign = fract(52.9829189 * fract(dot(gl_FragCoord.xy,
        vec2(0.06711056, 0.00583715))));
    float rotation = ign * 6.28318530718;
    vec3 randomDirection = vec3(cos(rotation), sin(rotation), 0.25);
    vec3 tangent = randomDirection - normal * dot(randomDirection, normal);
    if (dot(tangent, tangent) < 0.0001) {
        vec3 axis = abs(normal.z) < 0.9
            ? vec3(0.0, 0.0, 1.0) : vec3(0.0, 1.0, 0.0);
        tangent = cross(normal, axis);
    }
    tangent = normalize(tangent);
    vec3 bitangent = cross(normal, tangent);

    const int sampleCount = 12;
    float occlusion = 0.0;
    float effectiveBias = max(depthBias, abs(position.z) * 0.001);
    for (int i = 0; i < sampleCount; ++i) {
        float fraction = (float(i) + 0.5) / float(sampleCount);
        float phi = float(i) * 2.39996323 + rotation;
        float radial = sqrt(1.0 - fraction * fraction);
        vec3 kernel = vec3(cos(phi) * radial, sin(phi) * radial, fraction);
        vec3 sampleDirection = tangent * kernel.x +
            bitangent * kernel.y + normal * kernel.z;
        float sampleDistance = sampleRadius *
            (0.1 + 0.9 * fraction * fraction);
        vec3 samplePosition = position + sampleDirection * sampleDistance;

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
            sampleRadius / max(abs(position.z - surfacePosition.z), 0.0001));
        float depthDifference = surfacePosition.z - samplePosition.z;
        float occlusionFactor = smoothstep(
            effectiveBias, effectiveBias * 2.0, depthDifference);
        occlusion += rangeWeight * occlusionFactor;
    }

    float viewAngleFade = smoothstep(0.05, 0.3,
        dot(normal, viewDirection));
    float distanceFade = 1.0 - smoothstep(40.0, 250.0,
        abs(position.z));
    ambientOcclusion = clamp(
        1.0 - strength * viewAngleFade * distanceFade *
            occlusion / float(sampleCount),
        0.55, 1.0);
}
