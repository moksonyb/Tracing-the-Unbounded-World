#version 330 core

in vec3 color;
in vec2 uv;
in vec3 worldPosition;

uniform sampler2D diffuseMap;
uniform sampler2D normalMap;
uniform sampler2D roughnessMap;
uniform sampler2D displacementMap;
uniform vec3 cameraPosition;
uniform float textureTileSize;

out vec3 finalColor;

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
    finalColor = pow(max(linearColor, vec3(0.0)), vec3(1.0 / 2.2));
}
