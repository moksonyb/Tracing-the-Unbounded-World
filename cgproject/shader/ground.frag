#version 330 core

in vec3 color;
in vec2 uv;
in vec3 worldPosition;

uniform sampler2D diffuseMap;
uniform sampler2D normalMap;
uniform sampler2D roughnessMap;
uniform sampler2D displacementMap;
uniform sampler2D skyboxMap;
uniform vec3 cameraPosition;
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

void main() {
    float height = texture(displacementMap, uv).r;
    vec3 viewDirection = normalize(cameraPosition - worldPosition);
    vec3 tangentViewDirection = vec3(
        viewDirection.x, -viewDirection.z, viewDirection.y);
    vec2 materialUV = uv + tangentViewDirection.xy
        / max(tangentViewDirection.z, 0.15) * (height - 0.5)
        * (0.24 / textureTileSize);

    vec3 baseColor = texture(diffuseMap, materialUV).rgb * color;
    vec3 tangentNormal = texture(normalMap, materialUV).rgb * 2.0 - 1.0;
    vec3 normal = normalize(vec3(
        tangentNormal.x, tangentNormal.z, -tangentNormal.y));
    float roughness = clamp(texture(roughnessMap, materialUV).r, 0.04, 1.0);

    vec3 lightDirection = normalize(vec3(0.35, 0.82, 0.45));
    float diffuse = max(dot(normal, lightDirection), 0.0);
    vec3 halfDirection = normalize(lightDirection + viewDirection);
    float specularPower = mix(128.0, 4.0, roughness);
    float specular = pow(max(dot(normal, halfDirection), 0.0), specularPower)
        * (1.0 - roughness) * 0.18;

    vec3 linearColor = baseColor * (0.28 + 0.72 * diffuse) + vec3(specular);
    vec3 skyboxColor = sampleSkybox(normalize(worldPosition - cameraPosition));
    float horizonBlend = smoothstep(
        600.0, 7500.0, length(worldPosition - cameraPosition));
    linearColor = mix(linearColor, skyboxColor, horizonBlend);
    finalColor = pow(max(linearColor, vec3(0.0)), vec3(1.0 / 2.2));
}
