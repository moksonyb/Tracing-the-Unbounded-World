#ifndef CGPROJECT_LAB2_RAYTRACED_SHADOWS_HPP
#define CGPROJECT_LAB2_RAYTRACED_SHADOWS_HPP

struct RaytracedShadowPass {
	static const int sampleCount = 4;
	int sceneWidth = 0;
	int sceneHeight = 0;
	int shadowWidth = 0;
	int shadowHeight = 0;
	bool ready = false;
	GLuint shadowTextureID = 0;
	std::vector<float> depthPixels;
	std::vector<float> surfaceDepth;
	std::vector<uint8_t> shadowPixels;
	std::vector<uint8_t> filteredShadowPixels;

	bool initialize(int width, int height) {
		if (width <= 0 || height <= 0) {
			std::cerr << "Invalid resolution for ray-traced shadows."
				<< std::endl;
			return false;
		}
		sceneWidth = width;
		sceneHeight = height;
		shadowWidth = std::max(1, (width + 2) / 3);
		shadowHeight = std::max(1, (height + 2) / 3);
		depthPixels.resize(static_cast<size_t>(sceneWidth) * sceneHeight);
		const size_t shadowPixelCount =
			static_cast<size_t>(shadowWidth) * shadowHeight;
		surfaceDepth.resize(shadowPixelCount, 0.0f);
		shadowPixels.resize(shadowPixelCount, 255);
		filteredShadowPixels.resize(shadowPixelCount, 255);

		glGenTextures(1, &shadowTextureID);
		glBindTexture(GL_TEXTURE_2D, shadowTextureID);
		glTexImage2D(GL_TEXTURE_2D, 0, GL_R8, shadowWidth, shadowHeight, 0,
			GL_RED, GL_UNSIGNED_BYTE, shadowPixels.data());
		glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
		glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
		glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
		glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
		if (shadowTextureID == 0) {
			std::cerr << "Failed to allocate ray-traced shadow texture."
				<< std::endl;
			return false;
		}
		return true;
	}

	bool update(bool enabled, GLuint sceneDepthTextureID,
		const glm::mat4& projection, const glm::mat4& view,
		const glm::vec3& lightPosition,
		const VegetationWorld& vegetation,
		const AnimatedCharacter& character,
		const glm::mat4& characterTransform) {
		if (!enabled) {
			if (ready) {
				std::fill(shadowPixels.begin(), shadowPixels.end(), 255);
				glActiveTexture(GL_TEXTURE0);
				glBindTexture(GL_TEXTURE_2D, shadowTextureID);
				glPixelStorei(GL_UNPACK_ALIGNMENT, 1);
				glTexSubImage2D(GL_TEXTURE_2D, 0, 0, 0,
					shadowWidth, shadowHeight, GL_RED, GL_UNSIGNED_BYTE,
					shadowPixels.data());
				glPixelStorei(GL_UNPACK_ALIGNMENT, 4);
				ready = false;
			}
			return true;
		}

		glActiveTexture(GL_TEXTURE0);
		glBindTexture(GL_TEXTURE_2D, sceneDepthTextureID);
		glGetTexImage(GL_TEXTURE_2D, 0, GL_DEPTH_COMPONENT, GL_FLOAT,
			depthPixels.data());

		std::vector<SoftwareRayTriangle> characterTriangles;
		if (!character.collectRayTriangles(
			characterTransform, characterTriangles)) {
			std::cerr << "Failed to collect character geometry for "
				"ray-traced shadows." << std::endl;
			return false;
		}
		SoftwareTriangleBVH characterBVH;
		characterBVH.build(characterTriangles);

		std::vector<PondWorld::RayInstance> rayInstances;
		std::vector<RayBounds> instanceBounds;
		for (const auto& chunk : vegetation.chunks) {
			for (const VegetationWorld::Instance& instance :
				chunk.second.instances) {
				if (instance.modelIndex >= vegetation.models.size())
					continue;
				const GLTFModel& model = vegetation.models[instance.modelIndex];
				glm::mat4 transform(1.0f);
				transform = glm::translate(transform, instance.position);
				transform = glm::rotate(transform, instance.yaw,
					glm::vec3(0.0f, 1.0f, 0.0f));
				transform = glm::scale(transform, glm::vec3(instance.scale));
				rayInstances.push_back({
					&model, glm::inverse(transform), instance.modelIndex
				});
				const float radius = model.rayBoundingRadius * instance.scale;
				instanceBounds.push_back({
					instance.position - glm::vec3(radius),
					instance.position + glm::vec3(radius)
				});
			}
		}
		RayBoundsBVH vegetationBVH;
		vegetationBVH.build(instanceBounds);

		const glm::mat4 inverseViewProjection =
			glm::inverse(projection * view);
		const glm::vec2 offsets[sampleCount] = {
			glm::vec2(-0.45f, -0.15f), glm::vec2(0.2f, -0.5f),
			glm::vec2(0.5f, 0.2f), glm::vec2(-0.15f, 0.45f)
		};
		std::fill(surfaceDepth.begin(), surfaceDepth.end(), 0.0f);
		std::fill(shadowPixels.begin(), shadowPixels.end(), 255);
		parallelForRows(shadowHeight, [&](int y) {
			const int sceneY = std::min(sceneHeight - 1,
				(y * sceneHeight + sceneHeight / 2) / shadowHeight);
			for (int x = 0; x < shadowWidth; ++x) {
				const int sceneX = std::min(sceneWidth - 1,
					(x * sceneWidth + sceneWidth / 2) / shadowWidth);
				const float depth = depthPixels[
					static_cast<size_t>(sceneY) * sceneWidth + sceneX];
				if (depth >= 0.99999f)
					continue;

				const float ndcX =
					(2.0f * (sceneX + 0.5f) / sceneWidth) - 1.0f;
				const float ndcY =
					(2.0f * (sceneY + 0.5f) / sceneHeight) - 1.0f;
				glm::vec4 worldPosition = inverseViewProjection *
					glm::vec4(ndcX, ndcY, depth * 2.0f - 1.0f, 1.0f);
				if (std::abs(worldPosition.w) < 0.000001f)
					continue;
				worldPosition /= worldPosition.w;
				const size_t pixelIndex =
					static_cast<size_t>(y) * shadowWidth + x;
				surfaceDepth[pixelIndex] =
					- (view * worldPosition).z;
				const glm::vec3 lightOffset =
					lightPosition - glm::vec3(worldPosition);
				const float lightDistance = glm::length(lightOffset);
				if (lightDistance <= 0.5f)
					continue;
				const glm::vec3 lightDirection =
					lightOffset / lightDistance;
				glm::vec3 tangent =
					glm::cross(lightDirection, worldUp);
				if (glm::length(tangent) < 0.0001f)
					tangent = glm::cross(lightDirection,
						glm::vec3(1.0f, 0.0f, 0.0f));
				tangent = glm::normalize(tangent);
				const glm::vec3 bitangent =
					glm::normalize(glm::cross(lightDirection, tangent));
				const float rotation = randomGrid(sceneX, sceneY,
					0x6a09e667u) * 6.2831853f;
				const float cosRotation = std::cos(rotation);
				const float sinRotation = std::sin(rotation);
				int occludedSamples = 0;
				for (int sample = 0; sample < sampleCount; ++sample) {
					const glm::vec2 offset = offsets[sample];
					const glm::vec2 rotatedOffset(
						offset.x * cosRotation - offset.y * sinRotation,
						offset.x * sinRotation + offset.y * cosRotation);
					const glm::vec3 rayDirection = glm::normalize(
						lightDirection + 0.025f *
							(tangent * rotatedOffset.x +
								bitangent * rotatedOffset.y));
					const glm::vec3 rayOrigin =
						glm::vec3(worldPosition) + rayDirection * 0.15f;
					float nearest = lightDistance - 0.15f;
					glm::vec3 hitColor(0.0f);
					bool occluded = false;
					vegetationBVH.visitRay(rayOrigin, rayDirection, nearest,
						[&](size_t instanceIndex) {
							if (occluded)
								return;
							const PondWorld::RayInstance& rayInstance =
								rayInstances[instanceIndex];
							const glm::vec3 localOrigin = glm::vec3(
								rayInstance.inverseTransform *
								glm::vec4(rayOrigin, 1.0f));
							const glm::vec3 localDirection = glm::vec3(
								rayInstance.inverseTransform *
								glm::vec4(rayDirection, 0.0f));
							occluded = rayInstance.model->traceRay(
								localOrigin, localDirection, nearest, nearest,
								hitColor, 0.35f);
						});
					if (!occluded)
						occluded = characterBVH.trace(characterTriangles,
							rayOrigin, rayDirection, lightDistance - 0.15f,
							nearest, hitColor, 0.35f);
					if (occluded)
						++occludedSamples;
				}
				const float shadowFactor =
					1.0f - 0.58f * occludedSamples / sampleCount;
				shadowPixels[static_cast<size_t>(y) * shadowWidth + x] =
					static_cast<uint8_t>(shadowFactor * 255.0f);
			}
		});

		parallelForRows(shadowHeight, [&](int y) {
			for (int x = 0; x < shadowWidth; ++x) {
				const size_t pixelIndex =
					static_cast<size_t>(y) * shadowWidth + x;
				const float centerDepth = surfaceDepth[pixelIndex];
				if (centerDepth <= 0.0f) {
					filteredShadowPixels[pixelIndex] = 255;
					continue;
				}
				const float depthSigma = std::max(0.5f, centerDepth * 0.015f);
				const int spatialWeights[] = { 1, 2, 1 };
				float weightedShadow = 0.0f;
				float totalWeight = 0.0f;
				for (int offsetY = -1; offsetY <= 1; ++offsetY) {
					const int sampleY = y + offsetY;
					if (sampleY < 0 || sampleY >= shadowHeight)
						continue;
					for (int offsetX = -1; offsetX <= 1; ++offsetX) {
						const int sampleX = x + offsetX;
						if (sampleX < 0 || sampleX >= shadowWidth)
							continue;
						const size_t sampleIndex =
							static_cast<size_t>(sampleY) * shadowWidth + sampleX;
						const float sampleDepth = surfaceDepth[sampleIndex];
						if (sampleDepth <= 0.0f)
							continue;
						const float depthWeight = std::exp(
							-std::abs(sampleDepth - centerDepth) / depthSigma);
						const float weight = static_cast<float>(
							spatialWeights[offsetX + 1] *
							spatialWeights[offsetY + 1]) * depthWeight;
						weightedShadow += shadowPixels[sampleIndex] * weight;
						totalWeight += weight;
					}
				}
				filteredShadowPixels[pixelIndex] = static_cast<uint8_t>(
					weightedShadow / std::max(totalWeight, 0.0001f));
			}
		});
		shadowPixels.swap(filteredShadowPixels);
		glBindTexture(GL_TEXTURE_2D, shadowTextureID);
		glPixelStorei(GL_UNPACK_ALIGNMENT, 1);
		glTexSubImage2D(GL_TEXTURE_2D, 0, 0, 0,
			shadowWidth, shadowHeight, GL_RED, GL_UNSIGNED_BYTE,
			shadowPixels.data());
		glPixelStorei(GL_UNPACK_ALIGNMENT, 4);
		ready = true;
		return true;
	}

	void cleanup() {
		if (shadowTextureID != 0)
			glDeleteTextures(1, &shadowTextureID);
		shadowTextureID = 0;
		depthPixels.clear();
		surfaceDepth.clear();
		shadowPixels.clear();
		filteredShadowPixels.clear();
		ready = false;
	}
};

#endif
