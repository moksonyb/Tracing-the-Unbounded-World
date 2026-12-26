#version 330 core

in vec2 textureUV;
out vec4 fragmentColor;

uniform sampler2D sceneTexture;
uniform sampler2D ambientOcclusionTexture;
uniform sampler2D bloomTexture;
uniform sampler2D depthTexture;
uniform sampler2D raytracedShadowTexture;
uniform float bloomStrength;

void main() {
    vec3 sceneColor = pow(max(texture(sceneTexture, textureUV).rgb,
        vec3(0.0)), vec3(2.2));
    float centerDepth = texture(depthTexture, textureUV).r;
    float ambientOcclusion = centerDepth < 0.99999
        ? texture(ambientOcclusionTexture, textureUV).r
        : 1.0;
    float raytracedShadow = texture(raytracedShadowTexture, textureUV).r;

    vec3 bloom = texture(bloomTexture, textureUV).rgb;
    vec3 result = min(sceneColor * ambientOcclusion * raytracedShadow +
        bloom * bloomStrength, vec3(1.0));
    fragmentColor = vec4(pow(result, vec3(1.0 / 2.2)), 1.0);
}
