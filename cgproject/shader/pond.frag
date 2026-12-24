#version 330 core

in vec2 pondPosition;
in vec2 reflectionUV;
out vec4 fragmentColor;

uniform sampler2D reflectionTexture;

void main() {
    vec3 reflection = texture(reflectionTexture,
        clamp(reflectionUV, vec2(0.0), vec2(1.0))).rgb;
    float angle = atan(pondPosition.y, pondPosition.x);
    float shoreline = 1.0 + 0.14 * sin(2.0 * angle + 0.7) +
        0.09 * sin(3.0 * angle - 1.1) +
        0.045 * cos(5.0 * angle + 0.4);
    float depth = clamp(1.0 - length(pondPosition) / shoreline, 0.0, 1.0);
    float deepness = smoothstep(0.0, 0.78, depth);
    float edgeFade = smoothstep(0.0, 0.16, depth);

    vec3 shallowColor = vec3(0.34, 0.39, 0.29);
    vec3 deepColor = vec3(0.025, 0.105, 0.14);
    vec3 waterColor = mix(shallowColor, deepColor, deepness);
    float reflectionAmount = mix(0.24, 0.82, deepness);
    waterColor = mix(waterColor, reflection, reflectionAmount);
    fragmentColor = vec4(waterColor, edgeFade);
}
