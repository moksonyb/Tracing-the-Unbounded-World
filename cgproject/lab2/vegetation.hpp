#ifndef CGPROJECT_LAB2_VEGETATION_HPP
#define CGPROJECT_LAB2_VEGETATION_HPP

struct VegetationWorld {
	struct Instance {
		size_t modelIndex;
		glm::vec3 position;
		float yaw;
		float scale;
	};
	struct Chunk {
		std::vector<Instance> instances;
	};

	static const int renderRadius = 11;
	static const size_t maxChunkCount = 500;
	static constexpr float chunkSize = 100.0f;
	static constexpr float renderDistance = chunkSize * 11.25f;
	std::vector<GLTFModel> models;
	std::map<std::pair<int, int>, Chunk> chunks;
	GLuint programID = 0;
	GLint mvpMatrixID = -1;
	GLint modelMatrixID = -1;
	GLint baseColorID = -1;
	GLint textureEnabledID = -1;
	GLint nearLightSpaceMatrixID = -1;
	GLint farLightSpaceMatrixID = -1;
	GLint nearShadowMapID = -1;
	GLint farShadowMapID = -1;
	GLint cameraPositionID = -1;
	GLint cameraForwardID = -1;
	GLint lightPositionID = -1;
	GLint lightIntensityID = -1;

	bool initialize() {
		const std::string vertexShader = assetPath("shader/vegetation.vert");
		const std::string fragmentShader = assetPath("shader/vegetation.frag");
		programID = LoadShadersFromFile(vertexShader.c_str(),
			fragmentShader.c_str());
		if (programID == 0) {
			std::cerr << "Failed to load vegetation shaders." << std::endl;
			return false;
		}
		mvpMatrixID = glGetUniformLocation(programID, "MVP");
		modelMatrixID = glGetUniformLocation(programID, "Model");
		baseColorID = glGetUniformLocation(programID, "baseColorFactor");
		textureEnabledID =
			glGetUniformLocation(programID, "hasBaseColorTexture");
		nearLightSpaceMatrixID =
			glGetUniformLocation(programID, "nearLightSpaceMatrix");
		farLightSpaceMatrixID =
			glGetUniformLocation(programID, "farLightSpaceMatrix");
		nearShadowMapID = glGetUniformLocation(programID, "nearShadowMap");
		farShadowMapID = glGetUniformLocation(programID, "farShadowMap");
		cameraPositionID = glGetUniformLocation(programID, "cameraPosition");
		cameraForwardID = glGetUniformLocation(programID, "cameraForward");
		lightPositionID = glGetUniformLocation(programID, "lightPosition");
		lightIntensityID = glGetUniformLocation(programID, "lightIntensity");
		glUseProgram(programID);
		glUniform1i(glGetUniformLocation(programID, "baseColorTexture"), 0);
		glUniform1i(nearShadowMapID, 5);
		glUniform1i(farShadowMapID, 6);

		const char* modelPaths[] = {
			"model/cactus/cactus1.glb",
			"model/cactus/cactus2.glb",
			"model/desert_rocks/Cube_001_small_rock_0.glb",
			"model/desert_rocks/Cube_008_Midle_rock_2_0.glb",
			"model/desert_rocks/Cube_009_Big_rock_2_0.glb"
		};
		models.resize(sizeof(modelPaths) / sizeof(modelPaths[0]));
		for (size_t i = 0; i < models.size(); ++i) {
			if (!models[i].load(assetPath(modelPaths[i]))) {
				cleanup();
				return false;
			}
		}
		return true;
	}

	Chunk generateChunk(int chunkX, int chunkZ) const {
		Chunk chunk;
		const int cellsPerSide = 4;
		const float cellSize = chunkSize / cellsPerSide;
		for (int cellZ = 0; cellZ < cellsPerSide; ++cellZ) {
			for (int cellX = 0; cellX < cellsPerSide; ++cellX) {
				const int seedX = chunkX * cellsPerSide + cellX;
				const int seedZ = chunkZ * cellsPerSide + cellZ;
				const float x = chunkX * chunkSize + (cellX + 0.5f) * cellSize +
					(randomGrid(seedX, seedZ, 0x9e3779b9u) - 0.5f) * 14.0f;
				const float z = chunkZ * chunkSize + (cellZ + 0.5f) * cellSize +
					(randomGrid(seedX, seedZ, 0x243f6a88u) - 0.5f) * 14.0f;
				const float density = valueNoise(x * 0.014f, z * 0.014f,
					0xb7e15162u) * 0.75f +
					valueNoise(x * 0.047f, z * 0.047f, 0xdeadbeefu) * 0.25f;
				if (density < -0.20f ||
					randomGrid(seedX, seedZ, 0x85ebca6bu) > 0.11f ||
					(x * x + z * z) < 24.0f * 24.0f)
					continue;

				const float kind = randomGrid(seedX, seedZ, 0xc2b2ae35u);
				const bool cactus = kind < 0.55f;
				const size_t modelIndex = cactus
					? static_cast<size_t>(randomGrid(seedX, seedZ, 0x27d4eb2fu) < 0.5f)
					: 2 + static_cast<size_t>(
						randomGrid(seedX, seedZ, 0x165667b1u) * 3.0f);
				const float scaleRandom =
					randomGrid(seedX, seedZ, 0xd3a2646cu);
				float scale = 1.0f + scaleRandom * 1.8f;
				if (cactus)
					scale = 3.5f + scaleRandom * 3.0f;
				else if (modelIndex == 3)
					scale = 0.8f + scaleRandom * 0.8f;
				else if (modelIndex == 4)
					scale = 0.32f + scaleRandom * 0.28f;

				const float y = -10.0f + 0.03f -
					models[modelIndex].minimumY * scale;
				chunk.instances.push_back({
					modelIndex,
					glm::vec3(x, y, z),
					randomGrid(seedX, seedZ, 0x94d049bbu) * 6.2831853f,
					scale
				});
			}
		}
		return chunk;
	}

	void update(const glm::vec3& camera) {
		const int centerX = static_cast<int>(std::floor(camera.x / chunkSize));
		const int centerZ = static_cast<int>(std::floor(camera.z / chunkSize));
		std::vector<std::pair<int, std::pair<int, int>>> candidates;
		for (int z = centerZ - renderRadius; z <= centerZ + renderRadius; ++z) {
			for (int x = centerX - renderRadius; x <= centerX + renderRadius; ++x) {
				const int dx = x - centerX;
				const int dz = z - centerZ;
				candidates.push_back(std::make_pair(dx * dx + dz * dz,
					std::make_pair(x, z)));
			}

		}
		std::sort(candidates.begin(), candidates.end());
		if (candidates.size() > maxChunkCount)
			candidates.resize(maxChunkCount);

		std::set<std::pair<int, int>> desiredChunks;
		for (const auto& candidate : candidates)
			desiredChunks.insert(candidate.second);
		for (auto it = chunks.begin(); it != chunks.end();) {
			if (desiredChunks.find(it->first) == desiredChunks.end())
				it = chunks.erase(it);
			else
				++it;
		}

		for (const auto& key : desiredChunks) {
			if (chunks.find(key) == chunks.end())
				chunks.insert(std::make_pair(key,
					generateChunk(key.first, key.second)));
		}
	}

	void render(const glm::mat4& cameraMatrix, const glm::vec3& camera,
		const glm::vec3& cameraForward,
		const glm::mat4& nearLightSpaceMatrix,
		const glm::mat4& farLightSpaceMatrix,
		GLuint nearShadowTexture, GLuint farShadowTexture,
		const glm::vec3& lightPosition,
		const glm::vec3& lightIntensity) const {
		glUseProgram(programID);
		glUniformMatrix4fv(nearLightSpaceMatrixID, 1, GL_FALSE,
			&nearLightSpaceMatrix[0][0]);
		glUniformMatrix4fv(farLightSpaceMatrixID, 1, GL_FALSE,
			&farLightSpaceMatrix[0][0]);
		glUniform3fv(cameraPositionID, 1, &camera[0]);
		glUniform3fv(cameraForwardID, 1, &cameraForward[0]);
		glUniform3fv(lightPositionID, 1, &lightPosition[0]);
		glUniform3fv(lightIntensityID, 1, &lightIntensity[0]);
		glActiveTexture(GL_TEXTURE5);
		glBindTexture(GL_TEXTURE_2D, nearShadowTexture);
		glActiveTexture(GL_TEXTURE6);
		glBindTexture(GL_TEXTURE_2D, farShadowTexture);
		for (const auto& chunk : chunks) {
			for (const Instance& instance : chunk.second.instances) {
				if (glm::distance(camera, instance.position) > renderDistance)
					continue;
				glm::mat4 transform(1.0f);
				transform = glm::translate(transform, instance.position);
				transform = glm::rotate(transform, instance.yaw,
					glm::vec3(0.0f, 1.0f, 0.0f));
				transform = glm::scale(transform, glm::vec3(instance.scale));
				models[instance.modelIndex].render(cameraMatrix, transform,
					mvpMatrixID, modelMatrixID, baseColorID, textureEnabledID);
			}
		}
	}

	void renderDepth(const glm::mat4& lightSpaceMatrix,
		const glm::vec3& camera, GLuint depthProgramID,
		GLint depthMvpMatrixID) const {
		glUseProgram(depthProgramID);
		for (const auto& chunk : chunks) {
			for (const Instance& instance : chunk.second.instances) {
				if (glm::distance(camera, instance.position) > renderDistance)
					continue;
				glm::mat4 transform(1.0f);
				transform = glm::translate(transform, instance.position);
				transform = glm::rotate(transform, instance.yaw,
					glm::vec3(0.0f, 1.0f, 0.0f));
				transform = glm::scale(transform, glm::vec3(instance.scale));
				models[instance.modelIndex].renderDepth(lightSpaceMatrix,
					transform, depthMvpMatrixID);
			}
		}
		glBindVertexArray(0);
	}

	void cleanup() {
		for (GLTFModel& model : models)
			model.cleanup();
		models.clear();
		chunks.clear();
		if (programID != 0) {
			glDeleteProgram(programID);
			programID = 0;
		}
	}
};

#endif
