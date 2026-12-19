#version 330 core

in vec2 textureUV;
out vec4 fragmentColor;

uniform sampler2D sourceTexture;
uniform vec2 texelSize;
uniform int extractBright;
uniform int horizontal;
uniform float threshold;

void main() {
    if (extractBright != 0) {
        vec3 sceneColor = pow(max(texture(sourceTexture, textureUV).rgb,
            vec3(0.0)), vec3(2.2));
        float brightness = max(max(sceneColor.r, sceneColor.g), sceneColor.b);
        float contribution = smoothstep(threshold - 0.1,
            threshold + 0.1, brightness);
        fragmentColor = vec4(sceneColor * contribution, 1.0);
        return;
    }

    vec2 direction = horizontal != 0
        ? vec2(texelSize.x, 0.0) : vec2(0.0, texelSize.y);
    vec3 blurred = texture(sourceTexture, textureUV).rgb * 0.227027;
    blurred += texture(sourceTexture, textureUV + direction).rgb * 0.1945946;
    blurred += texture(sourceTexture, textureUV - direction).rgb * 0.1945946;
    blurred += texture(sourceTexture, textureUV + direction * 2.0).rgb * 0.1216216;
    blurred += texture(sourceTexture, textureUV - direction * 2.0).rgb * 0.1216216;
    blurred += texture(sourceTexture, textureUV + direction * 3.0).rgb * 0.054054;
    blurred += texture(sourceTexture, textureUV - direction * 3.0).rgb * 0.054054;
    blurred += texture(sourceTexture, textureUV + direction * 4.0).rgb * 0.016216;
    blurred += texture(sourceTexture, textureUV - direction * 4.0).rgb * 0.016216;
    fragmentColor = vec4(blurred, 1.0);
}
