#version 330 core

in vec3 color;
in vec2 uv;
in vec3 worldPosition;
in vec4 nearLightSpacePosition;
in vec4 farLightSpacePosition;

uniform sampler2D diffuseMap;
uniform sampler2D normalMap;
uniform sampler2D roughnessMap;
uniform sampler2D displacementMap;
uniform sampler2D skyboxMap;
uniform sampler2D nearShadowMap;
uniform sampler2D farShadowMap;
uniform vec3 cameraPosition;
uniform vec3 cameraForward;
uniform vec3 lightPosition;
uniform vec3 lightIntensity;
uniform float textureTileSize;

out vec3 finalColor;

vec3 sampleSkybox(vec3 direction) {
    vec3 absDirection = abs(direction);
    vec2 face;
    vec2 faceUV;

    if (absDirection.x >= absDirection.y && absDirection.x >= absDirection.z) {
        if (direction.x > 0.0) {
            face = vec2(0.0, 1.0);
            faceUV = vec2(direction.z / absDirection.x,
                direction.y / absDirection.x) * 0.5 + 0.5;
        } else {
            face = vec2(2.0, 1.0);
            faceUV = vec2(-direction.z / absDirection.x,
                direction.y / absDirection.x) * 0.5 + 0.5;
        }
    } else if (absDirection.y >= absDirection.x &&
        absDirection.y >= absDirection.z) {
        if (direction.y > 0.0) {
            face = vec2(1.0, 2.0);
            faceUV = vec2(-direction.x / absDirection.y,
                -direction.z / absDirection.y) * 0.5 + 0.5;
        } else {
            face = vec2(1.0, 0.0);
            faceUV = vec2(-direction.x / absDirection.y,
                direction.z / absDirection.y) * 0.5 + 0.5;
        }
    } else if (direction.z > 0.0) {
        face = vec2(1.0, 1.0);
        faceUV = vec2(-direction.x / absDirection.z,
            direction.y / absDirection.z) * 0.5 + 0.5;
    } else {
        face = vec2(3.0, 1.0);
        faceUV = vec2(direction.x / absDirection.z,
            direction.y / absDirection.z) * 0.5 + 0.5;
    }

    vec2 atlasGrid = vec2(4.0, 3.0);
    vec2 faceResolution = vec2(textureSize(skyboxMap, 0)) / atlasGrid;
    vec2 inset = 0.5 / faceResolution;
    vec2 atlasUV = (face + clamp(faceUV, inset, 1.0 - inset)) / atlasGrid;
    return pow(texture(skyboxMap, atlasUV).rgb, vec3(2.2));
}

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
    float height = texture(displacementMap, uv).r;
    vec3 viewDirection = normalize(cameraPosition - worldPosition);
    vec3 tangentViewDirection = vec3(
        viewDirection.x, -viewDirection.z, viewDirection.y);
    vec2 materialUV = uv + tangentViewDirection.xy
        / max(tangentViewDirection.z, 0.15) * (height - 0.5)
        * (0.24 / textureTileSize);

    vec3 baseColor = texture(diffuseMap, materialUV).rgb * color * 1.45;
    vec3 tangentNormal = texture(normalMap, materialUV).rgb * 2.0 - 1.0;
    vec3 normal = normalize(vec3(
        tangentNormal.x, tangentNormal.z, -tangentNormal.y));
    float roughness = clamp(texture(roughnessMap, materialUV).r, 0.04, 1.0);

    vec3 lightVector = lightPosition - worldPosition;
    float distanceSquared = max(dot(lightVector, lightVector), 1.0);
    vec3 lightDirection = normalize(lightVector);
    float diffuse = max(dot(normal, lightDirection), 0.0);
    vec3 halfDirection = normalize(lightDirection + viewDirection);
    float specularPower = mix(128.0, 4.0, roughness);
    float specular = pow(max(dot(normal, halfDirection), 0.0), specularPower)
        * (1.0 - roughness) * 0.18;

    vec3 radiance = baseColor * 0.08 +
        baseColor * lightIntensity * diffuse / distanceSquared +
        vec3(specular);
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
    vec3 mapped = (radiance * shadow) /
        (vec3(1.0) + radiance * shadow);
    vec3 skyboxColor = sampleSkybox(normalize(worldPosition - cameraPosition));
    float horizonBlend = smoothstep(
        600.0, 7500.0, length(worldPosition - cameraPosition));
    vec3 linearColor = mix(mapped, skyboxColor, horizonBlend);
    finalColor = pow(max(linearColor, vec3(0.0)), vec3(1.0 / 2.2));
}
