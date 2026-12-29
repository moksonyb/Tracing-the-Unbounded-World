#ifndef CGPROJECT_LAB2_SCENE_RENDERING_HPP
#define CGPROJECT_LAB2_SCENE_RENDERING_HPP

struct GroundPlane {
	GLuint vertexArrayID = 0;
	GLuint vertexBufferID = 0;
	GLuint colorBufferID = 0;
	GLuint uvBufferID = 0;
	GLuint indexBufferID = 0;
	GLuint diffuseTextureID = 0;
	GLuint normalTextureID = 0;
	GLuint roughnessTextureID = 0;
	GLuint displacementTextureID = 0;
	GLuint programID = 0;
	GLint mvpMatrixID = -1;
	GLint modelMatrixID = -1;
	GLint cameraPositionID = -1;
	GLint cameraForwardID = -1;
	GLint diffuseMapID = -1;
	GLint normalMapID = -1;
	GLint roughnessMapID = -1;
	GLint displacementMapID = -1;
	GLint skyboxMapID = -1;
	GLint textureTileSizeID = -1;
	GLint nearLightSpaceMatrixID = -1;
	GLint farLightSpaceMatrixID = -1;
	GLint nearShadowMapID = -1;
	GLint farShadowMapID = -1;
	GLint lightPositionID = -1;
	GLint lightIntensityID = -1;
	GLuint skyboxTextureID = 0;
	const float radius = 60000.0f;
	const float textureTileSize = 48.0f;

	bool initialize(const char *diffusePath, const char *normalPath,
		const char *roughnessPath, const char *displacementPath,
		GLuint skyboxTexture) {
		skyboxTextureID = skyboxTexture;
		const GLfloat vertices[] = {
			-1.0f, 0.0f,  1.0f,
			 1.0f, 0.0f,  1.0f,
			 1.0f, 0.0f, -1.0f,
			-1.0f, 0.0f, -1.0f
		};
		const GLfloat colors[] = {
			1.0f, 1.0f, 1.0f,
			1.0f, 1.0f, 1.0f,
			1.0f, 1.0f, 1.0f,
			1.0f, 1.0f, 1.0f
		};
		const GLuint indices[] = { 0, 1, 2, 0, 2, 3 };

		glGenVertexArrays(1, &vertexArrayID);
		glBindVertexArray(vertexArrayID);

		glGenBuffers(1, &vertexBufferID);
		glBindBuffer(GL_ARRAY_BUFFER, vertexBufferID);
		glBufferData(GL_ARRAY_BUFFER, sizeof(vertices), vertices, GL_STATIC_DRAW);

		glGenBuffers(1, &colorBufferID);
		glBindBuffer(GL_ARRAY_BUFFER, colorBufferID);
		glBufferData(GL_ARRAY_BUFFER, sizeof(colors), colors, GL_STATIC_DRAW);

		glGenBuffers(1, &uvBufferID);
		glBindBuffer(GL_ARRAY_BUFFER, uvBufferID);
		glBufferData(GL_ARRAY_BUFFER, 8 * sizeof(GLfloat), nullptr, GL_DYNAMIC_DRAW);

		glGenBuffers(1, &indexBufferID);
		glBindBuffer(GL_ELEMENT_ARRAY_BUFFER, indexBufferID);
		glBufferData(GL_ELEMENT_ARRAY_BUFFER, sizeof(indices), indices, GL_STATIC_DRAW);
		glBindVertexArray(0);

		const std::string vertexShader = assetPath("shader/ground.vert");
		const std::string fragmentShader = assetPath("shader/ground.frag");
		programID = LoadShadersFromFile(vertexShader.c_str(), fragmentShader.c_str());
		if (programID == 0) {
			std::cerr << "Failed to load ground shaders." << std::endl;
			cleanup();
			return false;
		}

		mvpMatrixID = glGetUniformLocation(programID, "MVP");
		modelMatrixID = glGetUniformLocation(programID, "Model");
		cameraPositionID = glGetUniformLocation(programID, "cameraPosition");
		cameraForwardID = glGetUniformLocation(programID, "cameraForward");
		diffuseMapID = glGetUniformLocation(programID, "diffuseMap");
		normalMapID = glGetUniformLocation(programID, "normalMap");
		roughnessMapID = glGetUniformLocation(programID, "roughnessMap");
		displacementMapID = glGetUniformLocation(programID, "displacementMap");
		skyboxMapID = glGetUniformLocation(programID, "skyboxMap");
		textureTileSizeID = glGetUniformLocation(programID, "textureTileSize");
		nearLightSpaceMatrixID =
			glGetUniformLocation(programID, "nearLightSpaceMatrix");
		farLightSpaceMatrixID =
			glGetUniformLocation(programID, "farLightSpaceMatrix");
		nearShadowMapID = glGetUniformLocation(programID, "nearShadowMap");
		farShadowMapID = glGetUniformLocation(programID, "farShadowMap");
		lightPositionID = glGetUniformLocation(programID, "lightPosition");
		lightIntensityID = glGetUniformLocation(programID, "lightIntensity");
		diffuseTextureID = LoadTextureDiffuse(diffusePath);
		normalTextureID = LoadTextureExr(normalPath, false);
		roughnessTextureID = LoadTextureExr(roughnessPath, true);
		displacementTextureID = LoadTextureDisplacement(displacementPath);
		if (!diffuseTextureID || !normalTextureID || !roughnessTextureID ||
			!displacementTextureID) {
			cleanup();
			return false;
		}
		return true;
	}

	void render(const glm::mat4& viewProjection, const glm::vec3& camera,
		const glm::vec3& cameraForward,
		const glm::mat4& nearLightSpaceMatrix,
		const glm::mat4& farLightSpaceMatrix,
		GLuint nearShadowTexture, GLuint farShadowTexture,
		const glm::vec3& lightPosition,
		const glm::vec3& lightIntensity) const {
		const float left = (camera.x - radius) / textureTileSize;
		const float right = (camera.x + radius) / textureTileSize;
		const float nearV = (camera.z - radius) / textureTileSize;
		const float farV = (camera.z + radius) / textureTileSize;
		const GLfloat uvs[] = {
			left, farV,
			right, farV,
			right, nearV,
			left, nearV
		};
		glBindBuffer(GL_ARRAY_BUFFER, uvBufferID);
		glBufferSubData(GL_ARRAY_BUFFER, 0, sizeof(uvs), uvs);

		glm::mat4 modelMatrix(1.0f);
		modelMatrix = glm::translate(modelMatrix, glm::vec3(camera.x, -10.0f, camera.z));
		modelMatrix = glm::scale(modelMatrix, glm::vec3(radius, 1.0f, radius));
		const glm::mat4 mvp = viewProjection * modelMatrix;

		glUseProgram(programID);
		glUniformMatrix4fv(mvpMatrixID, 1, GL_FALSE, &mvp[0][0]);
		glUniformMatrix4fv(modelMatrixID, 1, GL_FALSE, &modelMatrix[0][0]);
		glUniformMatrix4fv(nearLightSpaceMatrixID, 1, GL_FALSE,
			&nearLightSpaceMatrix[0][0]);
		glUniformMatrix4fv(farLightSpaceMatrixID, 1, GL_FALSE,
			&farLightSpaceMatrix[0][0]);
		glUniform3fv(cameraPositionID, 1, &camera[0]);
		glUniform3fv(cameraForwardID, 1, &cameraForward[0]);
		glUniform3fv(lightPositionID, 1, &lightPosition[0]);
		glUniform3fv(lightIntensityID, 1, &lightIntensity[0]);
		glUniform1i(diffuseMapID, 0);
		glUniform1i(normalMapID, 1);
		glUniform1i(roughnessMapID, 2);
		glUniform1i(displacementMapID, 3);
		glUniform1i(skyboxMapID, 4);
		glUniform1i(nearShadowMapID, 5);
		glUniform1i(farShadowMapID, 6);
		glUniform1f(textureTileSizeID, textureTileSize);

		glBindVertexArray(vertexArrayID);
		glEnableVertexAttribArray(0);
		glBindBuffer(GL_ARRAY_BUFFER, vertexBufferID);
		glVertexAttribPointer(0, 3, GL_FLOAT, GL_FALSE, 0, nullptr);
		glEnableVertexAttribArray(1);
		glBindBuffer(GL_ARRAY_BUFFER, colorBufferID);
		glVertexAttribPointer(1, 3, GL_FLOAT, GL_FALSE, 0, nullptr);
		glEnableVertexAttribArray(2);
		glBindBuffer(GL_ARRAY_BUFFER, uvBufferID);
		glVertexAttribPointer(2, 2, GL_FLOAT, GL_FALSE, 0, nullptr);

		glActiveTexture(GL_TEXTURE0);
		glBindTexture(GL_TEXTURE_2D, diffuseTextureID);
		glActiveTexture(GL_TEXTURE1);
		glBindTexture(GL_TEXTURE_2D, normalTextureID);
		glActiveTexture(GL_TEXTURE2);
		glBindTexture(GL_TEXTURE_2D, roughnessTextureID);
		glActiveTexture(GL_TEXTURE3);
		glBindTexture(GL_TEXTURE_2D, displacementTextureID);
		glActiveTexture(GL_TEXTURE4);
		glBindTexture(GL_TEXTURE_2D, skyboxTextureID);
		glActiveTexture(GL_TEXTURE5);
		glBindTexture(GL_TEXTURE_2D, nearShadowTexture);
		glActiveTexture(GL_TEXTURE6);
		glBindTexture(GL_TEXTURE_2D, farShadowTexture);
		glBindBuffer(GL_ELEMENT_ARRAY_BUFFER, indexBufferID);
		glDrawElements(GL_TRIANGLES, 6, GL_UNSIGNED_INT, nullptr);
		glBindVertexArray(0);
	}

	void renderDepth(const glm::mat4& lightSpaceMatrix,
		const glm::vec3& camera, GLuint depthProgramID,
		GLint depthMvpMatrixID) const {
		glm::mat4 modelMatrix(1.0f);
		modelMatrix = glm::translate(modelMatrix,
			glm::vec3(camera.x, -10.0f, camera.z));
		modelMatrix = glm::scale(modelMatrix, glm::vec3(radius, 1.0f, radius));
		const glm::mat4 mvp = lightSpaceMatrix * modelMatrix;

		glUseProgram(depthProgramID);
		glUniformMatrix4fv(depthMvpMatrixID, 1, GL_FALSE, &mvp[0][0]);
		glBindVertexArray(vertexArrayID);
		glEnableVertexAttribArray(0);
		glBindBuffer(GL_ARRAY_BUFFER, vertexBufferID);
		glVertexAttribPointer(0, 3, GL_FLOAT, GL_FALSE, 0, nullptr);
		glBindBuffer(GL_ELEMENT_ARRAY_BUFFER, indexBufferID);
		glDrawElements(GL_TRIANGLES, 6, GL_UNSIGNED_INT, nullptr);
		glBindVertexArray(0);
	}

	void cleanup() {
		glDeleteTextures(1, &diffuseTextureID);
		glDeleteTextures(1, &normalTextureID);
		glDeleteTextures(1, &roughnessTextureID);
		glDeleteTextures(1, &displacementTextureID);
		glDeleteBuffers(1, &vertexBufferID);
		glDeleteBuffers(1, &colorBufferID);
		glDeleteBuffers(1, &uvBufferID);
		glDeleteBuffers(1, &indexBufferID);
		glDeleteVertexArrays(1, &vertexArrayID);
		glDeleteProgram(programID);
	}
};

static const glm::vec3 sceneLightOffset(1169.416f, 860.365f, -377.147f);
static const glm::vec3 sceneLightIntensity(3000000.0f);

struct ShadowMap {
	static const int resolution = 4096;
	static constexpr float nearHalfExtent = 130.0f;
	static constexpr float farHalfExtent = 1300.0f;
	GLuint framebufferID = 0;
	GLuint nearDepthTextureID = 0;
	GLuint farDepthTextureID = 0;
	GLuint depthProgramID = 0;
	GLint depthMvpMatrixID = -1;

	glm::vec3 snappedTarget(const glm::vec3& camera, float halfExtent) const {
		const glm::vec3 target(camera.x, -10.0f, camera.z);
		const glm::vec3 lightPosition = target + sceneLightOffset;
		const glm::mat4 lightView =
			glm::lookAt(lightPosition, target, worldUp);
		const glm::mat3 lightRotation(lightView);
		const glm::vec3 targetInLight = lightRotation * target;
		const float texelWorldSize = 2.0f * halfExtent / resolution;
		const glm::vec3 snappedTargetInLight(
			static_cast<float>(std::round(targetInLight.x / texelWorldSize))
				* texelWorldSize,
			static_cast<float>(std::round(targetInLight.y / texelWorldSize))
				* texelWorldSize,
			targetInLight.z);
		const glm::vec3 offsetInLight = snappedTargetInLight - targetInLight;
		return target + glm::transpose(lightRotation) * offsetInLight;
	}

	glm::vec3 lightPosition(const glm::vec3& camera) const {
		const glm::vec3 target(camera.x, -10.0f, camera.z);
		return target + sceneLightOffset;
	}

	glm::mat4 lightSpaceMatrix(
		const glm::vec3& camera, float halfExtent) const {
		const glm::vec3 target = snappedTarget(camera, halfExtent);
		const glm::mat4 lightView = glm::lookAt(
			target + sceneLightOffset, target, worldUp);
		const glm::mat4 lightProjection = glm::ortho(
			-halfExtent, halfExtent, -halfExtent, halfExtent, 1.0f, 3200.0f);
		return lightProjection * lightView;
	}

	bool initialize() {
		GLuint* textureIDs[] = {
			&nearDepthTextureID, &farDepthTextureID
		};
		for (GLuint* textureID : textureIDs) {
			glGenTextures(1, textureID);
			glBindTexture(GL_TEXTURE_2D, *textureID);
			glTexImage2D(GL_TEXTURE_2D, 0, GL_DEPTH_COMPONENT24,
				resolution, resolution, 0, GL_DEPTH_COMPONENT,
				GL_UNSIGNED_INT, nullptr);
			glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_NEAREST);
			glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_NEAREST);
			glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_BORDER);
			glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_BORDER);
			const GLfloat borderColor[] = { 1.0f, 1.0f, 1.0f, 1.0f };
			glTexParameterfv(GL_TEXTURE_2D, GL_TEXTURE_BORDER_COLOR, borderColor);
		}

		glGenFramebuffers(1, &framebufferID);
		glBindFramebuffer(GL_FRAMEBUFFER, framebufferID);
		glFramebufferTexture2D(GL_FRAMEBUFFER, GL_DEPTH_ATTACHMENT,
			GL_TEXTURE_2D, nearDepthTextureID, 0);
		glDrawBuffer(GL_NONE);
		glReadBuffer(GL_NONE);
		const bool framebufferComplete =
			glCheckFramebufferStatus(GL_FRAMEBUFFER) == GL_FRAMEBUFFER_COMPLETE;
		glBindFramebuffer(GL_FRAMEBUFFER, 0);
		if (!framebufferComplete) {
			std::cerr << "Failed to create shadow-map framebuffer." << std::endl;
			cleanup();
			return false;
		}

		const std::string vertexShader = assetPath("shader/shadow_depth.vert");
		const std::string fragmentShader = assetPath("shader/shadow_depth.frag");
		depthProgramID = LoadShadersFromFile(
			vertexShader.c_str(), fragmentShader.c_str());
		if (depthProgramID == 0) {
			std::cerr << "Failed to load shadow depth shaders." << std::endl;
			cleanup();
			return false;
		}
		depthMvpMatrixID = glGetUniformLocation(depthProgramID, "MVP");
		return true;
	}

	void begin(GLuint depthTextureID) const {
		glBindFramebuffer(GL_FRAMEBUFFER, framebufferID);
		glFramebufferTexture2D(GL_FRAMEBUFFER, GL_DEPTH_ATTACHMENT,
			GL_TEXTURE_2D, depthTextureID, 0);
		glViewport(0, 0, resolution, resolution);
		glClear(GL_DEPTH_BUFFER_BIT);
		glEnable(GL_POLYGON_OFFSET_FILL);
		glPolygonOffset(2.0f, 4.0f);
	}

	void end(int viewportWidth, int viewportHeight) const {
		glDisable(GL_POLYGON_OFFSET_FILL);
		glBindFramebuffer(GL_FRAMEBUFFER, 0);
		glViewport(0, 0, viewportWidth, viewportHeight);
	}

	void cleanup() {
		if (framebufferID != 0)
			glDeleteFramebuffers(1, &framebufferID);
		const GLuint depthTextures[] = {
			nearDepthTextureID, farDepthTextureID
		};
		glDeleteTextures(2, depthTextures);
		if (depthProgramID != 0)
			glDeleteProgram(depthProgramID);
		framebufferID = 0;
		nearDepthTextureID = 0;
		farDepthTextureID = 0;
		depthProgramID = 0;
	}
};

#endif
