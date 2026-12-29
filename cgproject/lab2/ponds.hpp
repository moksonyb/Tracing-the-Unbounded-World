#ifndef CGPROJECT_LAB2_PONDS_HPP
#define CGPROJECT_LAB2_PONDS_HPP

struct PondWorld {
	struct Pond {
		glm::vec3 position;
		glm::vec2 radius;
	};
	struct RayInstance {
		const GLTFModel* model;
		glm::mat4 inverseTransform;
		size_t modelIndex;
	};

	static const int reflectionWidth = 128;
	static const int reflectionHeight = 96;
	static const int sectorCount = 48;
	static constexpr float waterHeight = -9.97f;
	std::vector<Pond> ponds;
	std::vector<uint8_t> skyboxPixels;
	int skyboxWidth = 0;
	int skyboxHeight = 0;
	GLuint reflectionTextureID = 0;
	GLuint vertexArrayID = 0;
	GLuint vertexBufferID = 0;
	GLuint programID = 0;
	GLint mvpMatrixID = -1;
	GLint modelMatrixID = -1;
	GLint reflectionMatrixID = -1;
	GLint reflectionTextureUniformID = -1;
	unsigned int reflectionFrame = 0;
	bool reflectionReady = false;

	bool initialize(const Skybox& skybox) {
		ponds.push_back({
			glm::vec3(0.0f, waterHeight, -80.0f),
			glm::vec2(24.0f, 18.0f)
		});

		glBindTexture(GL_TEXTURE_2D, skybox.textureID);
		glGetTexLevelParameteriv(GL_TEXTURE_2D, 0, GL_TEXTURE_WIDTH,
			&skyboxWidth);
		glGetTexLevelParameteriv(GL_TEXTURE_2D, 0, GL_TEXTURE_HEIGHT,
			&skyboxHeight);
		if (skyboxWidth <= 0 || skyboxHeight <= 0) {
			std::cerr << "Could not read skybox texture dimensions for reflections."
				<< std::endl;
			return false;
		}
		skyboxPixels.resize(static_cast<size_t>(skyboxWidth) *
			skyboxHeight * 3);
		glGetTexImage(GL_TEXTURE_2D, 0, GL_RGB, GL_UNSIGNED_BYTE,
			skyboxPixels.data());

		glGenTextures(1, &reflectionTextureID);
		glBindTexture(GL_TEXTURE_2D, reflectionTextureID);
		glTexImage2D(GL_TEXTURE_2D, 0, GL_RGB8, reflectionWidth,
			reflectionHeight, 0, GL_RGB, GL_UNSIGNED_BYTE, nullptr);
		glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
		glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
		glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
		glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);

		std::vector<float> vertices;
		vertices.reserve(sectorCount * 15);
		const auto shorelineScale = [](float angle) {
			return 1.0f + 0.14f * std::sin(2.0f * angle + 0.7f) +
				0.09f * std::sin(3.0f * angle - 1.1f) +
				0.045f * std::cos(5.0f * angle + 0.4f);
		};
		for (int sector = 0; sector < sectorCount; ++sector) {
			const float angle0 = sector * 6.2831853f / sectorCount;
			const float angle1 = (sector + 1) * 6.2831853f / sectorCount;
			const float scale0 = shorelineScale(angle0);
			const float scale1 = shorelineScale(angle1);
			const glm::vec2 point0(
				std::cos(angle0) * scale0, std::sin(angle0) * scale0);
			const glm::vec2 point1(
				std::cos(angle1) * scale1, std::sin(angle1) * scale1);
			const glm::vec2 points[] = {
				glm::vec2(0.0f), point1, point0
			};
			for (const glm::vec2& point : points) {
				vertices.push_back(point.x);
				vertices.push_back(0.0f);
				vertices.push_back(point.y);
				vertices.push_back(point.x * 0.5f + 0.5f);
				vertices.push_back(point.y * 0.5f + 0.5f);
			}
		}
		glGenVertexArrays(1, &vertexArrayID);
		glBindVertexArray(vertexArrayID);
		glGenBuffers(1, &vertexBufferID);
		glBindBuffer(GL_ARRAY_BUFFER, vertexBufferID);
		glBufferData(GL_ARRAY_BUFFER,
			vertices.size() * sizeof(float), vertices.data(),
			GL_STATIC_DRAW);
		glEnableVertexAttribArray(0);
		glVertexAttribPointer(0, 3, GL_FLOAT, GL_FALSE,
			sizeof(float) * 5, nullptr);
		glEnableVertexAttribArray(1);
		glVertexAttribPointer(1, 2, GL_FLOAT, GL_FALSE,
			sizeof(float) * 5, reinterpret_cast<void*>(sizeof(float) * 3));
		glBindVertexArray(0);

		const std::string vertexShader = assetPath("shader/pond.vert");
		const std::string fragmentShader = assetPath("shader/pond.frag");
		programID = LoadShadersFromFile(
			vertexShader.c_str(), fragmentShader.c_str());
		if (programID == 0) {
			std::cerr << "Failed to load pond shaders." << std::endl;
			return false;
		}
		mvpMatrixID = glGetUniformLocation(programID, "MVP");
		modelMatrixID = glGetUniformLocation(programID, "Model");
		reflectionMatrixID =
			glGetUniformLocation(programID, "reflectionViewProjection");
		reflectionTextureUniformID =
			glGetUniformLocation(programID, "reflectionTexture");
		glUseProgram(programID);
		glUniform1i(reflectionTextureUniformID, 0);
		glBindVertexArray(0);
		return true;
	}

	glm::vec3 sampleSkybox(const glm::vec3& direction) const {
		const glm::vec3 absolute = glm::abs(direction);
		glm::vec2 face;
		glm::vec2 faceUV;
		if (absolute.x >= absolute.y && absolute.x >= absolute.z) {
			if (direction.x > 0.0f) {
				face = glm::vec2(0.0f, 1.0f);
				faceUV = glm::vec2(direction.z / absolute.x,
					direction.y / absolute.x) * 0.5f + 0.5f;
			} else {
				face = glm::vec2(2.0f, 1.0f);
				faceUV = glm::vec2(-direction.z / absolute.x,
					direction.y / absolute.x) * 0.5f + 0.5f;
			}
		} else if (absolute.y >= absolute.x && absolute.y >= absolute.z) {
			if (direction.y > 0.0f) {
				face = glm::vec2(1.0f, 2.0f);
				faceUV = glm::vec2(-direction.x / absolute.y,
					-direction.z / absolute.y) * 0.5f + 0.5f;
			} else {
				face = glm::vec2(1.0f, 0.0f);
				faceUV = glm::vec2(-direction.x / absolute.y,
					direction.z / absolute.y) * 0.5f + 0.5f;
			}
		} else if (direction.z > 0.0f) {
			face = glm::vec2(1.0f, 1.0f);
			faceUV = glm::vec2(-direction.x / absolute.z,
				direction.y / absolute.z) * 0.5f + 0.5f;
		} else {
			face = glm::vec2(3.0f, 1.0f);
			faceUV = glm::vec2(direction.x / absolute.z,
				direction.y / absolute.z) * 0.5f + 0.5f;
		}
		const glm::vec2 faceResolution(
			static_cast<float>(skyboxWidth) / 4.0f,
			static_cast<float>(skyboxHeight) / 3.0f);
		const glm::vec2 inset = 0.5f / faceResolution;
		faceUV = glm::clamp(faceUV, inset, glm::vec2(1.0f) - inset);
		const float u = (face.x + faceUV.x) / 4.0f;
		const float v = (face.y + faceUV.y) / 3.0f;
		const int x = std::min(skyboxWidth - 1,
			std::max(0, static_cast<int>(u * skyboxWidth)));
		const int y = std::min(skyboxHeight - 1,
			std::max(0, static_cast<int>(v * skyboxHeight)));
		const size_t offset =
			(static_cast<size_t>(y) * skyboxWidth + x) * 3;
		return glm::vec3(skyboxPixels[offset], skyboxPixels[offset + 1],
			skyboxPixels[offset + 2]) / 255.0f;
	}

	bool updateReflection(const glm::vec3& camera,
		const glm::vec3& cameraFront, float aspect,
		const VegetationWorld& vegetation,
		const AnimatedCharacter& character,
		const glm::mat4& characterTransform) {
		std::vector<SoftwareRayTriangle> characterTriangles;
		if (!character.collectRayTriangles(
			characterTransform, characterTriangles)) {
			std::cerr << "Failed to collect animated character ray geometry."
				<< std::endl;
			return false;
		}
		SoftwareTriangleBVH characterBVH;
		characterBVH.build(characterTriangles);

		std::vector<RayInstance> rayInstances;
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

		const glm::vec3 right =
			glm::normalize(glm::cross(cameraFront, worldUp));
		const glm::vec3 originalUp =
			glm::normalize(glm::cross(right, cameraFront));
		const glm::vec3 reflectedPosition(
			camera.x, 2.0f * waterHeight - camera.y, camera.z);
		const glm::vec3 reflectedFront(
			cameraFront.x, -cameraFront.y, cameraFront.z);
		const glm::vec3 reflectedUp(
			originalUp.x, -originalUp.y, originalUp.z);
		const float tangent = std::tan(glm::radians(60.0f) * 0.5f);
		std::vector<uint8_t> pixels(
			static_cast<size_t>(reflectionWidth) * reflectionHeight * 3);
		parallelForRows(reflectionHeight, [&](int y) {
			for (int x = 0; x < reflectionWidth; ++x) {
					const float screenX =
						(2.0f * (x + 0.5f) / reflectionWidth - 1.0f) *
						aspect * tangent;
					const float screenY =
						(2.0f * (y + 0.5f) / reflectionHeight - 1.0f) *
						tangent;
					const glm::vec3 direction = glm::normalize(
						glm::vec3(reflectedFront +
							right * screenX + reflectedUp * screenY));
					glm::vec3 color(0.0f);
					float nearest = 100000.0f;
					bool hit = false;
					vegetationBVH.visitRay(reflectedPosition, direction,
						nearest, [&](size_t instanceIndex) {
							const RayInstance& rayInstance =
								rayInstances[instanceIndex];
							const glm::vec3 localOrigin = glm::vec3(
								rayInstance.inverseTransform *
								glm::vec4(reflectedPosition, 1.0f));
							const glm::vec3 localDirection = glm::vec3(
								rayInstance.inverseTransform *
								glm::vec4(direction, 0.0f));
							if (rayInstance.model->traceRay(localOrigin,
								localDirection, nearest, nearest, color)) {
								if (color.r > 0.95f && color.g > 0.95f &&
									color.b > 0.95f) {
									color = rayInstance.modelIndex < 2
										? glm::vec3(0.10f, 0.29f, 0.08f)
										: glm::vec3(0.39f, 0.32f, 0.23f);
								}
								hit = true;
							}
						});
					if (characterBVH.trace(characterTriangles,
						reflectedPosition, direction, 100000.0f, nearest,
						color))
						hit = true;
					if (hit) {
						color = glm::clamp(color * 0.65f, glm::vec3(0.0f),
							glm::vec3(1.0f));
						color = glm::pow(color, glm::vec3(1.0f / 2.2f));
					} else {
						color = sampleSkybox(direction);
					}
					const size_t offset =
						(static_cast<size_t>(y) * reflectionWidth + x) * 3;
					for (int channel = 0; channel < 3; ++channel) {
						pixels[offset + channel] = static_cast<uint8_t>(
							glm::clamp(color[channel], 0.0f, 1.0f) * 255.0f);
					}
			}
		});
		glBindTexture(GL_TEXTURE_2D, reflectionTextureID);
		glTexSubImage2D(GL_TEXTURE_2D, 0, 0, 0,
			reflectionWidth, reflectionHeight, GL_RGB, GL_UNSIGNED_BYTE,
			pixels.data());
		return true;
	}

	void render(bool enabled, const glm::mat4& viewProjection,
		const glm::mat4& projection, const glm::mat4& view,
		const glm::vec3& camera, const glm::vec3& cameraFront,
		const VegetationWorld& vegetation,
		const AnimatedCharacter& character,
		const glm::mat4& characterTransform) {
		if (!enabled) {
			reflectionReady = false;
			return;
		}
		bool pondInRange = false;
		for (const Pond& pond : ponds) {
			if (glm::distance(camera, pond.position) <= 1100.0f) {
				pondInRange = true;
				break;
			}
		}
		if (!pondInRange) {
			reflectionReady = false;
			return;
		}
		++reflectionFrame;
		if (!reflectionReady || reflectionFrame % 3 == 0) {
			const float aspect = projection[1][1] / projection[0][0];
			reflectionReady = updateReflection(camera, cameraFront, aspect,
				vegetation, character, characterTransform);
		}
		if (!reflectionReady)
			return;

		const glm::mat4 reflectionMatrix = glm::translate(glm::mat4(1.0f),
			glm::vec3(0.0f, 2.0f * waterHeight, 0.0f)) *
			glm::scale(glm::mat4(1.0f), glm::vec3(1.0f, -1.0f, 1.0f));
		const glm::mat4 reflectionViewProjection =
			projection * view * reflectionMatrix;
		glUseProgram(programID);
		glBindVertexArray(vertexArrayID);
		glActiveTexture(GL_TEXTURE0);
		glBindTexture(GL_TEXTURE_2D, reflectionTextureID);
		glUniformMatrix4fv(reflectionMatrixID, 1, GL_FALSE,
			&reflectionViewProjection[0][0]);
		glEnable(GL_BLEND);
		glBlendFunc(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA);
		glDepthMask(GL_FALSE);
		for (const Pond& pond : ponds) {
			if (glm::distance(camera, pond.position) > 1100.0f)
				continue;
			glm::mat4 model(1.0f);
			model = glm::translate(model, pond.position);
			model = glm::scale(model,
				glm::vec3(pond.radius.x, 1.0f, pond.radius.y));
			const glm::mat4 mvp = viewProjection * model;
			glUniformMatrix4fv(mvpMatrixID, 1, GL_FALSE, &mvp[0][0]);
			glUniformMatrix4fv(modelMatrixID, 1, GL_FALSE, &model[0][0]);
			glDrawArrays(GL_TRIANGLES, 0, sectorCount * 3);
		}
		glDepthMask(GL_TRUE);
		glDisable(GL_BLEND);
		glBindVertexArray(0);
	}

	void cleanup() {
		if (reflectionTextureID != 0)
			glDeleteTextures(1, &reflectionTextureID);
		if (vertexArrayID != 0)
			glDeleteVertexArrays(1, &vertexArrayID);
		if (vertexBufferID != 0)
			glDeleteBuffers(1, &vertexBufferID);
		if (programID != 0)
			glDeleteProgram(programID);
		reflectionTextureID = 0;
		vertexArrayID = 0;
		vertexBufferID = 0;
		programID = 0;
		ponds.clear();
		skyboxPixels.clear();
	}
};

#endif
