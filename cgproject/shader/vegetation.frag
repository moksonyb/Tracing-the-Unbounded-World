#version 330 core

in vec3 worldPosition;
in vec3 worldNormal;
in vec2 uv;
in vec4 nearLightSpacePosition;
in vec4 farLightSpacePosition;

uniform sampler2D baseColorTexture;
uniform sampler2D nearShadowMap;
uniform sampler2D farShadowMap;
uniform vec4 baseColorFactor;
uniform int hasBaseColorTexture;
uniform vec3 cameraPosition;
uniform vec3 cameraForward;
uniform vec3 lightPosition;
uniform vec3 lightIntensity;

out vec4 finalColor;

float shadowVisibility(vec4 lightSpacePosition, int cascade) {
    vec3 shadowCoordinates = lightSpacePosition.xyz / lightSpacePosition.w;
    shadowCoordinates = shadowCoordinates * 0.5 + 0.5;
    if (shadowCoordinates.x < 0.0 || shadowCoordinates.x > 1.0 ||
        shadowCoordinates.y < 0.0 || shadowCoordinates.y > 1.0 ||
        shadowCoordinates.z < 0.0 || shadowCoordinates.z > 1.0)
        return 1.0;

    vec2 texelSize = 1.0 / vec2(textureSize(nearShadowMap, 0));
    float visibility = 0.0;
    for (int x = -1; x <= 1; ++x) {
        for (int y = -1; y <= 1; ++y) {
            vec2 sampleUV = shadowCoordinates.xy + vec2(x, y) * texelSize;
            float existingDepth = cascade == 0
                ? texture(nearShadowMap, sampleUV).r
                : texture(farShadowMap, sampleUV).r;
            visibility += shadowCoordinates.z >= existingDepth + 0.0004
                ? 0.2 : 1.0;
        }
    }
    return visibility / 9.0;
}

void main() {
    vec4 albedo = baseColorFactor;
    if (hasBaseColorTexture != 0)
        albedo *= texture(baseColorTexture, uv);

    vec3 lightVector = lightPosition - worldPosition;
    float distanceSquared = max(dot(lightVector, lightVector), 1.0);
    vec3 lightDirection = normalize(lightVector);
    float diffuse = max(dot(normalize(worldNormal), lightDirection), 0.0);
    vec3 radiance = albedo.rgb * 0.08 +
        albedo.rgb * lightIntensity * diffuse / distanceSquared;

    float cameraViewDepth = dot(
        worldPosition - cameraPosition, cameraForward);
    float shadow;
    if (cameraViewDepth <= 85.0) {
        shadow = shadowVisibility(nearLightSpacePosition, 0);
    } else {
        float farShadow = shadowVisibility(farLightSpacePosition, 1);
        if (cameraViewDepth < 115.0) {
            float nearShadow =
                shadowVisibility(nearLightSpacePosition, 0);
            shadow = mix(nearShadow, farShadow,
                smoothstep(85.0, 115.0, cameraViewDepth));
        } else {
            shadow = farShadow;
        }
    }

    vec3 mapped = (radiance * shadow) / (vec3(1.0) + radiance * shadow);
    finalColor = vec4(pow(mapped, vec3(1.0 / 2.2)), albedo.a);
}
