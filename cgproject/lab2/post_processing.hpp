#ifndef CGPROJECT_LAB2_POST_PROCESSING_HPP
#define CGPROJECT_LAB2_POST_PROCESSING_HPP

struct PostProcessing {
	int width = 0;
	int height = 0;
	int effectWidth = 0;
	int effectHeight = 0;
	GLuint sceneFramebufferID = 0;
	GLuint sceneColorTextureID = 0;
	GLuint sceneDepthTextureID = 0;
	GLuint ambientOcclusionFramebufferID = 0;
	GLuint ambientOcclusionTextureID = 0;
	GLuint ambientOcclusionBlurFramebufferID = 0;
	GLuint ambientOcclusionBlurTextureID = 0;
	GLuint ambientOcclusionNoiseTextureID = 0;
	GLuint bloomFramebufferIDs[2] = { 0, 0 };
	GLuint bloomTextureIDs[2] = { 0, 0 };
	GLuint fullscreenVertexArrayID = 0;
	GLuint ambientOcclusionProgramID = 0;
	GLuint ambientOcclusionBlurProgramID = 0;
	GLuint bloomProgramID = 0;
	GLuint compositeProgramID = 0;
	GLint inverseProjectionMatrixID = -1;
	GLint projectionMatrixID = -1;
	GLint depthTexelSizeID = -1;
	GLint ambientOcclusionKernelSamplesID = -1;
	GLint ambientOcclusionNoiseScaleID = -1;
	GLint aoBlurTexelSizeID = -1;
	GLint aoBlurDirectionID = -1;
	GLint bloomExtractBrightID = -1;
	GLint bloomHorizontalID = -1;
	GLint bloomTexelSizeID = -1;
	GLint bloomThresholdID = -1;
	GLint sceneTextureID = -1;
	GLint ambientOcclusionTextureUniformID = -1;
	GLint bloomTextureID = -1;
	GLint compositeDepthTextureID = -1;
	GLint raytracedShadowTextureUniformID = -1;
	GLint bloomStrengthID = -1;

	bool createColorTarget(GLuint& framebufferID, GLuint& textureID,
		int targetWidth, int targetHeight, GLint internalFormat,
		GLenum format) {
		glGenFramebuffers(1, &framebufferID);
		glBindFramebuffer(GL_FRAMEBUFFER, framebufferID);
		glGenTextures(1, &textureID);
		glBindTexture(GL_TEXTURE_2D, textureID);
		glTexImage2D(GL_TEXTURE_2D, 0, internalFormat,
			targetWidth, targetHeight, 0, format, GL_FLOAT, nullptr);
		glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
		glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
		glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
		glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
		glFramebufferTexture2D(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0,
			GL_TEXTURE_2D, textureID, 0);
		glDrawBuffer(GL_COLOR_ATTACHMENT0);
		if (glCheckFramebufferStatus(GL_FRAMEBUFFER) !=
			GL_FRAMEBUFFER_COMPLETE) {
			return false;
		}
		return true;
	}

	bool initialize(int framebufferWidth, int framebufferHeight) {
		if (framebufferWidth <= 0 || framebufferHeight <= 0) {
			std::cerr << "Invalid framebuffer size for post-processing."
				<< std::endl;
			return false;
		}
		width = framebufferWidth;
		height = framebufferHeight;
		effectWidth = std::max(1, (width + 1) / 2);
		effectHeight = std::max(1, (height + 1) / 2);

		glGenFramebuffers(1, &sceneFramebufferID);
		glBindFramebuffer(GL_FRAMEBUFFER, sceneFramebufferID);
		glGenTextures(1, &sceneColorTextureID);
		glBindTexture(GL_TEXTURE_2D, sceneColorTextureID);
		glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA16F, width, height, 0,
			GL_RGBA, GL_FLOAT, nullptr);
		glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
		glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
		glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
		glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
		glFramebufferTexture2D(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0,
			GL_TEXTURE_2D, sceneColorTextureID, 0);
		glGenTextures(1, &sceneDepthTextureID);
		glBindTexture(GL_TEXTURE_2D, sceneDepthTextureID);
		glTexImage2D(GL_TEXTURE_2D, 0, GL_DEPTH_COMPONENT24, width, height, 0,
			GL_DEPTH_COMPONENT, GL_UNSIGNED_INT, nullptr);
		glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_NEAREST);
		glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_NEAREST);
		glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
		glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
		glFramebufferTexture2D(GL_FRAMEBUFFER, GL_DEPTH_ATTACHMENT,
			GL_TEXTURE_2D, sceneDepthTextureID, 0);
		glDrawBuffer(GL_COLOR_ATTACHMENT0);
		if (glCheckFramebufferStatus(GL_FRAMEBUFFER) !=
			GL_FRAMEBUFFER_COMPLETE) {
			std::cerr << "Failed to create scene framebuffer for post-processing."
				<< std::endl;
			return false;
		}

		if (!createColorTarget(ambientOcclusionFramebufferID,
			ambientOcclusionTextureID, width, height,
			GL_R16F, GL_RED)) {
			std::cerr << "Failed to create ambient-occlusion framebuffer."
				<< std::endl;
			return false;
		}
		if (!createColorTarget(ambientOcclusionBlurFramebufferID,
			ambientOcclusionBlurTextureID, width, height,
			GL_R16F, GL_RED)) {
			std::cerr << "Failed to create ambient-occlusion blur framebuffer."
				<< std::endl;
			return false;
		}
		for (int i = 0; i < 2; ++i) {
			if (!createColorTarget(bloomFramebufferIDs[i], bloomTextureIDs[i],
				effectWidth, effectHeight, GL_RGBA16F, GL_RGBA)) {
				std::cerr << "Failed to create bloom framebuffer."
					<< std::endl;
				return false;
			}
		}

		const std::string vertexShader = assetPath("shader/postprocess.vert");
		const std::string ambientOcclusionFragment =
			assetPath("shader/ssao.frag");
		const std::string ambientOcclusionBlurFragment =
			assetPath("shader/ao_blur.frag");
		const std::string bloomFragment = assetPath("shader/bloom.frag");
		const std::string compositeFragment = assetPath("shader/composite.frag");
		ambientOcclusionProgramID = LoadShadersFromFile(
			vertexShader.c_str(), ambientOcclusionFragment.c_str());
		ambientOcclusionBlurProgramID = LoadShadersFromFile(
			vertexShader.c_str(), ambientOcclusionBlurFragment.c_str());
		bloomProgramID = LoadShadersFromFile(
			vertexShader.c_str(), bloomFragment.c_str());
		compositeProgramID = LoadShadersFromFile(
			vertexShader.c_str(), compositeFragment.c_str());
		if (ambientOcclusionProgramID == 0 ||
			ambientOcclusionBlurProgramID == 0 || bloomProgramID == 0 ||
			compositeProgramID == 0) {
			std::cerr << "Failed to load post-processing shaders." << std::endl;
			return false;
		}

		inverseProjectionMatrixID = glGetUniformLocation(
			ambientOcclusionProgramID, "inverseProjection");
		projectionMatrixID = glGetUniformLocation(
			ambientOcclusionProgramID, "projection");
		depthTexelSizeID = glGetUniformLocation(
			ambientOcclusionProgramID, "depthTexelSize");
		ambientOcclusionKernelSamplesID = glGetUniformLocation(
			ambientOcclusionProgramID, "samples[0]");
		ambientOcclusionNoiseScaleID = glGetUniformLocation(
			ambientOcclusionProgramID, "noiseScale");
		aoBlurTexelSizeID = glGetUniformLocation(
			ambientOcclusionBlurProgramID, "aoTexelSize");
		aoBlurDirectionID = glGetUniformLocation(
			ambientOcclusionBlurProgramID, "blurDirection");
		bloomExtractBrightID = glGetUniformLocation(
			bloomProgramID, "extractBright");
		bloomHorizontalID = glGetUniformLocation(
			bloomProgramID, "horizontal");
		bloomTexelSizeID = glGetUniformLocation(
			bloomProgramID, "texelSize");
		bloomThresholdID = glGetUniformLocation(
			bloomProgramID, "threshold");
		sceneTextureID = glGetUniformLocation(compositeProgramID, "sceneTexture");
		ambientOcclusionTextureUniformID = glGetUniformLocation(
			compositeProgramID, "ambientOcclusionTexture");
		bloomTextureID = glGetUniformLocation(compositeProgramID, "bloomTexture");
		compositeDepthTextureID = glGetUniformLocation(
			compositeProgramID, "depthTexture");
		raytracedShadowTextureUniformID = glGetUniformLocation(
			compositeProgramID, "raytracedShadowTexture");
		bloomStrengthID = glGetUniformLocation(
			compositeProgramID, "bloomStrength");

		glUseProgram(ambientOcclusionProgramID);
		glUniform1i(glGetUniformLocation(
			ambientOcclusionProgramID, "depthTexture"), 0);
		glUniform1i(glGetUniformLocation(
			ambientOcclusionProgramID, "noiseTexture"), 1);
		glUniform1f(glGetUniformLocation(
			ambientOcclusionProgramID, "sampleRadius"), 2.5f);
		glUniform1f(glGetUniformLocation(
			ambientOcclusionProgramID, "depthBias"), 0.12f);
		glUniform1f(glGetUniformLocation(
			ambientOcclusionProgramID, "strength"), 0.85f);
		std::mt19937 generator(0x5eedu);
		std::uniform_real_distribution<float> randomFloat(0.0f, 1.0f);
		std::vector<float> sampleKernel;
		sampleKernel.reserve(64 * 3);
		for (int i = 0; i < 64; ++i) {
			glm::vec3 sample(
				randomFloat(generator) * 2.0f - 1.0f,
				randomFloat(generator) * 2.0f - 1.0f,
				randomFloat(generator));
			sample = glm::normalize(sample) * randomFloat(generator);
			const float fraction = static_cast<float>(i) / 64.0f;
			const float scale = 0.1f + 0.9f * fraction * fraction;
			sample *= scale;
			sampleKernel.push_back(sample.x);
			sampleKernel.push_back(sample.y);
			sampleKernel.push_back(sample.z);
		}
		glUniform3fv(ambientOcclusionKernelSamplesID, 64,
			sampleKernel.data());

		std::vector<float> noise;
		noise.reserve(4 * 4 * 3);
		for (int i = 0; i < 4 * 4; ++i) {
			noise.push_back(randomFloat(generator) * 2.0f - 1.0f);
			noise.push_back(randomFloat(generator) * 2.0f - 1.0f);
			noise.push_back(0.0f);
		}
		glGenTextures(1, &ambientOcclusionNoiseTextureID);
		glBindTexture(GL_TEXTURE_2D, ambientOcclusionNoiseTextureID);
		glTexImage2D(GL_TEXTURE_2D, 0, GL_RGB16F, 4, 4, 0,
			GL_RGB, GL_FLOAT, noise.data());
		glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_NEAREST);
		glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_NEAREST);
		glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_REPEAT);
		glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_REPEAT);
		glUseProgram(ambientOcclusionBlurProgramID);
		glUniform1i(glGetUniformLocation(
			ambientOcclusionBlurProgramID, "ambientOcclusionTexture"), 0);
		glUniform1i(glGetUniformLocation(
			ambientOcclusionBlurProgramID, "depthTexture"), 1);
		glUniform1f(glGetUniformLocation(
			ambientOcclusionBlurProgramID, "nearPlane"), 0.5f);
		glUniform1f(glGetUniformLocation(
			ambientOcclusionBlurProgramID, "farPlane"), 10000.0f);
		glUseProgram(bloomProgramID);
		glUniform1i(glGetUniformLocation(bloomProgramID, "sourceTexture"), 0);
		glUniform1f(bloomThresholdID, 0.78f);
		glUseProgram(compositeProgramID);
		glUniform1i(sceneTextureID, 0);
		glUniform1i(ambientOcclusionTextureUniformID, 1);
		glUniform1i(bloomTextureID, 2);
		glUniform1i(compositeDepthTextureID, 3);
		glUniform1i(raytracedShadowTextureUniformID, 4);
		glUniform1f(bloomStrengthID, 0.25f);

		glGenVertexArrays(1, &fullscreenVertexArrayID);
		glBindVertexArray(0);
		glBindFramebuffer(GL_FRAMEBUFFER, 0);
		return true;
	}

	void beginScene() const {
		glBindFramebuffer(GL_FRAMEBUFFER, sceneFramebufferID);
		glViewport(0, 0, width, height);
		glClear(GL_COLOR_BUFFER_BIT | GL_DEPTH_BUFFER_BIT);
	}

	void render(const glm::mat4& projection,
		GLuint raytracedShadowTexture) const {
		glDisable(GL_DEPTH_TEST);
		glDisable(GL_CULL_FACE);
		glDisable(GL_BLEND);
		glBindVertexArray(fullscreenVertexArrayID);

		glBindFramebuffer(GL_FRAMEBUFFER, ambientOcclusionFramebufferID);
		glViewport(0, 0, width, height);
		glUseProgram(ambientOcclusionProgramID);
		const glm::mat4 inverseProjection = glm::inverse(projection);
		glUniformMatrix4fv(inverseProjectionMatrixID, 1, GL_FALSE,
			&inverseProjection[0][0]);
		glUniformMatrix4fv(projectionMatrixID, 1, GL_FALSE,
			&projection[0][0]);
		glUniform2f(depthTexelSizeID, 1.0f / width, 1.0f / height);
		glUniform2f(ambientOcclusionNoiseScaleID,
			static_cast<float>(width) / 4.0f,
			static_cast<float>(height) / 4.0f);
		glActiveTexture(GL_TEXTURE0);
		glBindTexture(GL_TEXTURE_2D, sceneDepthTextureID);
		glActiveTexture(GL_TEXTURE1);
		glBindTexture(GL_TEXTURE_2D, ambientOcclusionNoiseTextureID);
		glDrawArrays(GL_TRIANGLES, 0, 3);

		glUseProgram(ambientOcclusionBlurProgramID);
		glUniform2f(aoBlurTexelSizeID,
			1.0f / width, 1.0f / height);
		glActiveTexture(GL_TEXTURE1);
		glBindTexture(GL_TEXTURE_2D, sceneDepthTextureID);
		glBindFramebuffer(GL_FRAMEBUFFER, ambientOcclusionBlurFramebufferID);
		glUniform2f(aoBlurDirectionID, 1.0f, 0.0f);
		glActiveTexture(GL_TEXTURE0);
		glBindTexture(GL_TEXTURE_2D, ambientOcclusionTextureID);
		glDrawArrays(GL_TRIANGLES, 0, 3);

		glBindFramebuffer(GL_FRAMEBUFFER, ambientOcclusionFramebufferID);
		glUniform2f(aoBlurDirectionID, 0.0f, 1.0f);
		glBindTexture(GL_TEXTURE_2D, ambientOcclusionBlurTextureID);
		glDrawArrays(GL_TRIANGLES, 0, 3);

		glBindFramebuffer(GL_FRAMEBUFFER, bloomFramebufferIDs[0]);
		glUseProgram(bloomProgramID);
		glViewport(0, 0, effectWidth, effectHeight);
		glUniform1i(bloomExtractBrightID, 1);
		glActiveTexture(GL_TEXTURE0);
		glBindTexture(GL_TEXTURE_2D, sceneColorTextureID);
		glDrawArrays(GL_TRIANGLES, 0, 3);

		glUniform1i(bloomExtractBrightID, 0);
		glUniform2f(bloomTexelSizeID,
			1.0f / effectWidth, 1.0f / effectHeight);
		int sourceIndex = 0;
		for (int pass = 0; pass < 3; ++pass) {
			int targetIndex = 1 - sourceIndex;
			glBindFramebuffer(GL_FRAMEBUFFER, bloomFramebufferIDs[targetIndex]);
			glUniform1i(bloomHorizontalID, 1);
			glBindTexture(GL_TEXTURE_2D, bloomTextureIDs[sourceIndex]);
			glDrawArrays(GL_TRIANGLES, 0, 3);

			sourceIndex = targetIndex;
			targetIndex = 1 - sourceIndex;
			glBindFramebuffer(GL_FRAMEBUFFER, bloomFramebufferIDs[targetIndex]);
			glUniform1i(bloomHorizontalID, 0);
			glBindTexture(GL_TEXTURE_2D, bloomTextureIDs[sourceIndex]);
			glDrawArrays(GL_TRIANGLES, 0, 3);
			sourceIndex = targetIndex;
		}

		glBindFramebuffer(GL_FRAMEBUFFER, 0);
		glViewport(0, 0, width, height);
		glUseProgram(compositeProgramID);
		glActiveTexture(GL_TEXTURE0);
		glBindTexture(GL_TEXTURE_2D, sceneColorTextureID);
		glActiveTexture(GL_TEXTURE1);
		glBindTexture(GL_TEXTURE_2D, ambientOcclusionTextureID);
		glActiveTexture(GL_TEXTURE2);
		glBindTexture(GL_TEXTURE_2D, bloomTextureIDs[sourceIndex]);
		glActiveTexture(GL_TEXTURE3);
		glBindTexture(GL_TEXTURE_2D, sceneDepthTextureID);
		glActiveTexture(GL_TEXTURE4);
		glBindTexture(GL_TEXTURE_2D, raytracedShadowTexture);
		glDrawArrays(GL_TRIANGLES, 0, 3);

		glBindVertexArray(0);
		glActiveTexture(GL_TEXTURE0);
		glEnable(GL_DEPTH_TEST);
		glEnable(GL_CULL_FACE);
	}

	void cleanup() {
		if (ambientOcclusionNoiseTextureID != 0)
			glDeleteTextures(1, &ambientOcclusionNoiseTextureID);
		if (sceneFramebufferID != 0)
			glDeleteFramebuffers(1, &sceneFramebufferID);
		if (ambientOcclusionFramebufferID != 0)
			glDeleteFramebuffers(1, &ambientOcclusionFramebufferID);
		if (ambientOcclusionBlurFramebufferID != 0)
			glDeleteFramebuffers(1, &ambientOcclusionBlurFramebufferID);
		glDeleteFramebuffers(2, bloomFramebufferIDs);
		const GLuint textures[] = {
			sceneColorTextureID, sceneDepthTextureID,
			ambientOcclusionTextureID, ambientOcclusionBlurTextureID,
			bloomTextureIDs[0], bloomTextureIDs[1]
		};
		glDeleteTextures(6, textures);
		if (fullscreenVertexArrayID != 0)
			glDeleteVertexArrays(1, &fullscreenVertexArrayID);
		if (ambientOcclusionProgramID != 0)
			glDeleteProgram(ambientOcclusionProgramID);
		if (ambientOcclusionBlurProgramID != 0)
			glDeleteProgram(ambientOcclusionBlurProgramID);
		if (bloomProgramID != 0)
			glDeleteProgram(bloomProgramID);
		if (compositeProgramID != 0)
			glDeleteProgram(compositeProgramID);
		sceneFramebufferID = 0;
		sceneColorTextureID = 0;
		sceneDepthTextureID = 0;
		ambientOcclusionFramebufferID = 0;
		ambientOcclusionTextureID = 0;
		ambientOcclusionBlurFramebufferID = 0;
		ambientOcclusionBlurTextureID = 0;
		ambientOcclusionNoiseTextureID = 0;
		bloomFramebufferIDs[0] = 0;
		bloomFramebufferIDs[1] = 0;
		bloomTextureIDs[0] = 0;
		bloomTextureIDs[1] = 0;
		fullscreenVertexArrayID = 0;
		ambientOcclusionProgramID = 0;
		ambientOcclusionBlurProgramID = 0;
		bloomProgramID = 0;
		compositeProgramID = 0;
	}
};

#endif
