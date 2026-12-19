#version 330 core

in vec2 textureUV;
out float blurredOcclusion;

uniform sampler2D ambientOcclusionTexture;
uniform sampler2D depthTexture;
uniform vec2 aoTexelSize;
uniform vec2 blurDirection;
uniform float nearPlane;
uniform float farPlane;

float linearizeDepth(float depth) {
    float clipDepth = depth * 2.0 - 1.0;
    return (2.0 * nearPlane * farPlane) /
        (farPlane + nearPlane - clipDepth * (farPlane - nearPlane));
}

void main() {
    float centerDepth = texture(depthTexture, textureUV).r;
    if (centerDepth >= 0.99999) {
        blurredOcclusion = 1.0;
        return;
    }

    float centerLinearDepth = linearizeDepth(centerDepth);
    float depthScale = max(0.5, centerLinearDepth * 0.03);
    float weightedOcclusion = 0.0;
    float totalWeight = 0.0;
    for (int offset = -2; offset <= 2; ++offset) {
        vec2 sampleUV = clamp(
            textureUV + blurDirection * aoTexelSize * float(offset),
            vec2(0.0), vec2(1.0));
        float sampleDepth = texture(depthTexture, sampleUV).r;
        if (sampleDepth >= 0.99999)
            continue;

        float sampleLinearDepth = linearizeDepth(sampleDepth);
        float depthWeight = exp(
            -abs(sampleLinearDepth - centerLinearDepth) / depthScale);
        float spatialWeight = offset == 0 ? 6.0 :
            (abs(offset) == 1 ? 4.0 : 1.0);
        float weight = depthWeight * spatialWeight;
        weightedOcclusion += texture(
            ambientOcclusionTexture, sampleUV).r * weight;
        totalWeight += weight;
    }

    blurredOcclusion = totalWeight > 0.0
        ? weightedOcclusion / totalWeight
        : texture(ambientOcclusionTexture, textureUV).r;
}
