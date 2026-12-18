#version 330 core

in vec3 worldPosition;
in vec3 worldNormal; 
in vec2 textureUV;

out vec3 finalColor;

uniform vec3 lightPosition;
uniform vec3 lightIntensity;
uniform sampler2D baseColorTexture;
uniform int hasBaseColorTexture;
uniform vec4 baseColorFactor;

void main()
{
	// Lighting
	vec3 lightDir = lightPosition - worldPosition;
	float lightDist = dot(lightDir, lightDir);
	lightDir = normalize(lightDir);
	vec3 baseColor = vec3(1.0);
	if (hasBaseColorTexture != 0)
		baseColor = texture(baseColorTexture, textureUV).rgb *
			baseColorFactor.rgb;
	vec3 v = baseColor * lightIntensity *
		clamp(dot(lightDir, worldNormal), 0.0, 1.0) / lightDist;

	// Tone mapping
	v = v / (1.0 + v);

	// Gamma correction
	finalColor = pow(v, vec3(1.0 / 2.2));
}
