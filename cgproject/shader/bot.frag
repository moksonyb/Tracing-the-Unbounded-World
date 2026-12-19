#version 330 core

in vec3 worldPosition;
in vec3 worldNormal; 
in vec2 textureUV;
in vec4 nearLightSpacePosition;
in vec4 farLightSpacePosition;

out vec3 finalColor;

uniform vec3 lightPosition;
uniform vec3 lightIntensity;
uniform vec3 cameraPosition;
uniform vec3 cameraForward;
uniform sampler2D baseColorTexture;
uniform int hasBaseColorTexture;
uniform vec4 baseColorFactor;
uniform sampler2D nearShadowMap;
uniform sampler2D farShadowMap;
uniform int hasShadowMaps;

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
	vec3 directLight = baseColor * lightIntensity *
		clamp(dot(lightDir, normalize(worldNormal)), 0.0, 1.0) / lightDist;
	vec3 radiance = hasShadowMaps != 0
		? baseColor * 0.08 + directLight
		: directLight;
	float shadow = 1.0;
	if (hasShadowMaps != 0) {
		float cameraViewDepth =
			dot(worldPosition - cameraPosition, cameraForward);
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
	}

	// Tone mapping
	vec3 v = radiance * shadow;
	v = v / (1.0 + v);

	// Gamma correction
	finalColor = pow(v, vec3(1.0 / 2.2));
}
