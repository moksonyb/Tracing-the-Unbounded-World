#version 330 core

in vec3 worldPosition;
in vec3 worldNormal;
in vec2 uv;

uniform sampler2D baseColorTexture;
uniform vec4 baseColorFactor;
uniform int hasBaseColorTexture;

out vec4 finalColor;

void main() {
    vec4 albedo = baseColorFactor;
    if (hasBaseColorTexture != 0)
        albedo *= texture(baseColorTexture, uv);

    vec3 lightDirection = normalize(vec3(-0.45, 0.82, 0.35));
    float diffuse = max(dot(normalize(worldNormal), lightDirection), 0.0);
    float ambient = 0.38 + 0.12 * max(normalize(worldNormal).y, 0.0);
    vec3 linearColor = albedo.rgb * (ambient + diffuse * 0.72);
    finalColor = vec4(pow(max(linearColor, vec3(0.0)), vec3(1.0 / 2.2)),
        albedo.a);
}
