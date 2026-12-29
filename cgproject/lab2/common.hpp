#ifndef CGPROJECT_LAB2_COMMON_HPP
#define CGPROJECT_LAB2_COMMON_HPP

#include <glad/gl.h>
#include <GLFW/glfw3.h>
#include <glm/glm.hpp>
#include <glm/gtc/type_ptr.hpp>
#include <glm/gtc/matrix_transform.hpp>
#include <glm/gtc/quaternion.hpp>

#include <render/shader.h>

#define STB_IMAGE_IMPLEMENTATION
#include <stb_image.h>
#define TINYGLTF_NO_INCLUDE_STB_IMAGE
#define TINYGLTF_NO_STB_IMAGE_WRITE
#define TINYGLTF_IMPLEMENTATION
#include <tiny_gltf.h>
#include "animated_character.h"
#include <OpenEXR/ImfArray.h>
#include <OpenEXR/ImfRgbaFile.h>

#include <vector>
#include <map>
#include <set>
#include <cstdint>
#include <iostream>
#include <string>
#include <iomanip>
#include <sstream>
#include <exception>
#include <atomic>
#include <cstring>
#include <algorithm>
#include <cmath>
#include <random>
#include <system_error>
#include <thread>
#define _USE_MATH_DEFINES
#include <math.h>

static GLFWwindow *window;
static void key_callback(GLFWwindow *window, int key, int scancode, int action, int mode);
static void mouse_callback(GLFWwindow *window, double xpos, double ypos);

static glm::vec3 cameraPosition(0.0f, 2.0f, 0.0f);
static glm::vec3 cameraFront(0.0f, 0.0f, -1.0f);
static const glm::vec3 worldUp(0.0f, 1.0f, 0.0f);
static float cameraYaw = -90.0f;
static float cameraPitch = 0.0f;
static bool softwarePondMode = true;
static bool characterChaseMode = false;
static bool firstMouse = true;
static double lastMouseX = 512.0;
static double lastMouseY = 384.0;
static const float mouseSensitivity = 0.1f;
static const float walkingSpeed = 60.0f;
static bool anisotropicFilteringAvailable = false;
static GLfloat maxTextureAnisotropy = 1.0f;

static void initializeAnisotropicFiltering() {
	GLint extensionCount = 0;
	glGetIntegerv(GL_NUM_EXTENSIONS, &extensionCount);
	for (GLint i = 0; i < extensionCount; ++i) {
		const char *extension =
			reinterpret_cast<const char *>(glGetStringi(GL_EXTENSIONS, i));
		if (extension &&
			(std::strcmp(extension, "GL_EXT_texture_filter_anisotropic") == 0 ||
			 std::strcmp(extension, "GL_ARB_texture_filter_anisotropic") == 0)) {
			anisotropicFilteringAvailable = true;
			glGetFloatv(0x84FF, &maxTextureAnisotropy);
			maxTextureAnisotropy = std::min(maxTextureAnisotropy, 8.0f);
			return;
		}
	}
}

static void applyAnisotropicFiltering() {
	if (anisotropicFilteringAvailable)
		glTexParameterf(GL_TEXTURE_2D, 0x84FE, maxTextureAnisotropy);
}

static std::string assetPath(const char *relative_path) {
	return std::string(CGPROJECT_ASSET_DIR) + "/" + relative_path;
}

static GLuint LoadTextureSkybox(const char *texture_file_path) {
	stbi_set_flip_vertically_on_load(true);
	int w, h, channels;
	uint8_t* img = stbi_load(texture_file_path, &w, &h, &channels, 3);
	GLuint texture;
	glGenTextures(1, &texture);
	glBindTexture(GL_TEXTURE_2D, texture);

	glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
	glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
	glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
	glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);

	if (img) {
		glTexImage2D(GL_TEXTURE_2D, 0, GL_RGB, w, h, 0, GL_RGB, GL_UNSIGNED_BYTE, img);
	} else {
		std::cout << "Failed to load texture " << texture_file_path << std::endl;
	}

	stbi_image_free(img);
	stbi_set_flip_vertically_on_load(false);
	return texture;
}

static GLuint LoadTextureExr(const char *texture_file_path, bool single_channel) {
	try {
		Imf::RgbaInputFile file(texture_file_path);
		const IMATH_NAMESPACE::Box2i dataWindow = file.header().dataWindow();
		if (dataWindow.min.x != 0 || dataWindow.min.y != 0) {
			std::cerr << "Unsupported EXR data window in " << texture_file_path << std::endl;
			return 0;
		}

		const int width = dataWindow.max.x + 1;
		const int height = dataWindow.max.y + 1;
		Imf::Array2D<Imf::Rgba> pixels;
		pixels.resizeErase(height, width);
		file.setFrameBuffer(&pixels[0][0], 1, width);
		file.readPixels(0, height - 1);

		std::vector<float> textureData;
		if (single_channel) {
			textureData.resize(static_cast<size_t>(width) * height);
			for (int y = 0; y < height; ++y) {
				for (int x = 0; x < width; ++x) {
					textureData[static_cast<size_t>(y) * width + x] =
						static_cast<float>(pixels[height - 1 - y][x].r);
				}
			}
		} else {
			textureData.resize(static_cast<size_t>(width) * height * 3);
			for (int y = 0; y < height; ++y) {
				for (int x = 0; x < width; ++x) {
					const Imf::Rgba& pixel = pixels[height - 1 - y][x];
					const size_t offset = (static_cast<size_t>(y) * width + x) * 3;
					textureData[offset] = static_cast<float>(pixel.r);
					textureData[offset + 1] = static_cast<float>(pixel.g);
					textureData[offset + 2] = static_cast<float>(pixel.b);
				}
			}
		}

		GLuint texture;
		glGenTextures(1, &texture);
		glBindTexture(GL_TEXTURE_2D, texture);
		glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_REPEAT);
		glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_REPEAT);
		glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR_MIPMAP_LINEAR);
		glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
		applyAnisotropicFiltering();
		if (single_channel) {
			glTexImage2D(GL_TEXTURE_2D, 0, GL_R16F, width, height, 0,
				GL_RED, GL_FLOAT, textureData.data());
		} else {
			glTexImage2D(GL_TEXTURE_2D, 0, GL_RGB16F, width, height, 0,
				GL_RGB, GL_FLOAT, textureData.data());
		}
		glGenerateMipmap(GL_TEXTURE_2D);
		return texture;
	} catch (const std::exception& error) {
		std::cerr << "Failed to load EXR texture " << texture_file_path
			<< ": " << error.what() << std::endl;
		return 0;
	}
}

static GLuint LoadTextureDisplacement(const char *texture_file_path) {
	int width, height, channels;
	unsigned short *image = stbi_load_16(texture_file_path, &width, &height, &channels, 1);
	if (!image) {
		std::cerr << "Failed to load displacement texture " << texture_file_path
			<< ": " << stbi_failure_reason() << std::endl;
		return 0;
	}

	GLuint texture;
	glGenTextures(1, &texture);
	glBindTexture(GL_TEXTURE_2D, texture);
	glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_REPEAT);
	glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_REPEAT);
	glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR_MIPMAP_LINEAR);
	glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
	applyAnisotropicFiltering();
	glTexImage2D(GL_TEXTURE_2D, 0, GL_R16, width, height, 0,
		GL_RED, GL_UNSIGNED_SHORT, image);
	glGenerateMipmap(GL_TEXTURE_2D);
	stbi_image_free(image);
	return texture;
}

static GLuint LoadTextureDiffuse(const char *texture_file_path) {
	stbi_set_flip_vertically_on_load(false);
	int width, height, channels;
	unsigned char *image = stbi_load(texture_file_path, &width, &height, &channels, 3);
	if (!image) {
		std::cerr << "Failed to load diffuse texture " << texture_file_path
			<< ": " << stbi_failure_reason() << std::endl;
		return 0;
	}

	GLuint texture;
	glGenTextures(1, &texture);
	glBindTexture(GL_TEXTURE_2D, texture);
	glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_REPEAT);
	glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_REPEAT);
	glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR_MIPMAP_LINEAR);
	glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
	applyAnisotropicFiltering();
	glTexImage2D(GL_TEXTURE_2D, 0, GL_SRGB8, width, height, 0,
		GL_RGB, GL_UNSIGNED_BYTE, image);
	glGenerateMipmap(GL_TEXTURE_2D);
	stbi_image_free(image);
	return texture;
}

struct Skybox {
	glm::vec3 position;		// Position of the box 
	glm::vec3 scale;		// Size of the box in each axis
	
	GLfloat vertex_buffer_data[72] = {	// Vertex definition for a cube
		// Front face
		-1.0f, -1.0f, 1.0f, 
		1.0f, -1.0f, 1.0f, 
		1.0f, 1.0f, 1.0f, 
		-1.0f, 1.0f, 1.0f, 
		
		// Back face 
		1.0f, -1.0f, -1.0f, 
		-1.0f, -1.0f, -1.0f, 
		-1.0f, 1.0f, -1.0f, 
		1.0f, 1.0f, -1.0f,
		
		// Left face
		-1.0f, -1.0f, -1.0f, 
		-1.0f, -1.0f, 1.0f, 
		-1.0f, 1.0f, 1.0f, 
		-1.0f, 1.0f, -1.0f, 

		// Right face 
		1.0f, -1.0f, 1.0f, 
		1.0f, -1.0f, -1.0f, 
		1.0f, 1.0f, -1.0f, 
		1.0f, 1.0f, 1.0f,

		// Top face
		-1.0f, 1.0f, 1.0f, 
		1.0f, 1.0f, 1.0f, 
		1.0f, 1.0f, -1.0f, 
		-1.0f, 1.0f, -1.0f, 

		// Bottom face
		-1.0f, -1.0f, -1.0f, 
		1.0f, -1.0f, -1.0f, 
		1.0f, -1.0f, 1.0f, 
		-1.0f, -1.0f, 1.0f, 
	};

	GLfloat color_buffer_data[72] = {
		// Front, red
		1.0f, 0.0f, 0.0f,
		1.0f, 0.0f, 0.0f,
		1.0f, 0.0f, 0.0f,
		1.0f, 0.0f, 0.0f,

		// Back, yellow
		1.0f, 1.0f, 0.0f,
		1.0f, 1.0f, 0.0f,
		1.0f, 1.0f, 0.0f,
		1.0f, 1.0f, 0.0f,

		// Left, green
		0.0f, 1.0f, 0.0f, 
		0.0f, 1.0f, 0.0f,
		0.0f, 1.0f, 0.0f,
		0.0f, 1.0f, 0.0f,

		// Right, cyan
		0.0f, 1.0f, 1.0f, 
		0.0f, 1.0f, 1.0f, 
		0.0f, 1.0f, 1.0f, 
		0.0f, 1.0f, 1.0f, 

		// Top, blue
		0.0f, 0.0f, 1.0f, 
		0.0f, 0.0f, 1.0f,
		0.0f, 0.0f, 1.0f,
		0.0f, 0.0f, 1.0f,

		// Bottom, magenta
		1.0f, 0.0f, 1.0f,
		1.0f, 0.0f, 1.0f, 
		1.0f, 0.0f, 1.0f, 
		1.0f, 0.0f, 1.0f,  
	};

	GLuint index_buffer_data[36] = {		// 12 triangle faces of the skybox cube
		0, 1, 2, 	
		0, 2, 3, 
		
		4, 5, 6, 
		4, 6, 7, 

		8, 9, 10, 
		8, 10, 11, 

		12, 13, 14, 
		12, 14, 15, 

		16, 17, 18, 
		16, 18, 19, 

		20, 21, 22, 
		20, 22, 23, 
	};

	GLfloat skybox_uv_buffer_data[48] = {};
    
	// OpenGL buffers
	GLuint vertexArrayID; 
	GLuint vertexBufferID; 
	GLuint indexBufferID; 
	GLuint colorBufferID;
	GLuint uvBufferID;
	GLuint textureID;

	// Shader variable IDs
	GLuint mvpMatrixID;
	GLuint textureSamplerID;
	GLuint programID;
	void setSkyboxFaceUV(int face, int column, int row) {
		const float texelU = 0.5f / 1024.0f;
		const float texelV = 0.5f / 768.0f;
		const float tileWidth = 256.0f / 1024.0f;
		const float tileHeight = 256.0f / 768.0f;
		float u0 = column * tileWidth + texelU;
		float u1 = (column + 1) * tileWidth - texelU;
		float v0 = row * tileHeight + texelV;
		float v1 = (row + 1) * tileHeight - texelV;
		int offset = face * 8;
		skybox_uv_buffer_data[offset] = u1;
		skybox_uv_buffer_data[offset + 1] = v0;
		skybox_uv_buffer_data[offset + 2] = u0;
		skybox_uv_buffer_data[offset + 3] = v0;
		skybox_uv_buffer_data[offset + 4] = u0;
		skybox_uv_buffer_data[offset + 5] = v1;
		skybox_uv_buffer_data[offset + 6] = u1;
		skybox_uv_buffer_data[offset + 7] = v1;
	}

	void initializeSkybox(const char *texture_file_path) {
		position = glm::vec3(0.0f);
		scale = glm::vec3(400.0f);
		for (int i = 0; i < 72; ++i) color_buffer_data[i] = 1.0f;

		// Atlas: +Y / (+X, +Z, -X, -Z) / -Y.
		setSkyboxFaceUV(0, 1, 1); // +Z
		setSkyboxFaceUV(1, 3, 1); // -Z
		setSkyboxFaceUV(2, 2, 1); // -X
		setSkyboxFaceUV(3, 0, 1); // +X
		setSkyboxFaceUV(4, 1, 2); // +Y
		setSkyboxFaceUV(5, 1, 0); // -Y

		glGenVertexArrays(1, &vertexArrayID);
		glBindVertexArray(vertexArrayID);
		glGenBuffers(1, &vertexBufferID);
		glBindBuffer(GL_ARRAY_BUFFER, vertexBufferID);
		glBufferData(GL_ARRAY_BUFFER, sizeof(vertex_buffer_data), vertex_buffer_data, GL_STATIC_DRAW);
		glGenBuffers(1, &colorBufferID);
		glBindBuffer(GL_ARRAY_BUFFER, colorBufferID);
		glBufferData(GL_ARRAY_BUFFER, sizeof(color_buffer_data), color_buffer_data, GL_STATIC_DRAW);
		glGenBuffers(1, &uvBufferID);
		glBindBuffer(GL_ARRAY_BUFFER, uvBufferID);
		glBufferData(GL_ARRAY_BUFFER, sizeof(skybox_uv_buffer_data), skybox_uv_buffer_data, GL_STATIC_DRAW);
		glGenBuffers(1, &indexBufferID);
		glBindBuffer(GL_ELEMENT_ARRAY_BUFFER, indexBufferID);
		glBufferData(GL_ELEMENT_ARRAY_BUFFER, sizeof(index_buffer_data), index_buffer_data, GL_STATIC_DRAW);

		const std::string vertexShader = assetPath("shader/skybox.vert");
		const std::string fragmentShader = assetPath("shader/skybox.frag");
		programID = LoadShadersFromFile(vertexShader.c_str(), fragmentShader.c_str());
		mvpMatrixID = glGetUniformLocation(programID, "MVP");
		textureID = LoadTextureSkybox(texture_file_path);
		textureSamplerID = glGetUniformLocation(programID, "textureSampler");
	}

	void render(glm::mat4 cameraMatrix) {
		glUseProgram(programID);
		glBindVertexArray(vertexArrayID);

		glEnableVertexAttribArray(0);
		glBindBuffer(GL_ARRAY_BUFFER, vertexBufferID);
		glVertexAttribPointer(0, 3, GL_FLOAT, GL_FALSE, 0, 0);

		glEnableVertexAttribArray(1);
		glBindBuffer(GL_ARRAY_BUFFER, colorBufferID);
		glVertexAttribPointer(1, 3, GL_FLOAT, GL_FALSE, 0, 0);

		glBindBuffer(GL_ELEMENT_ARRAY_BUFFER, indexBufferID);

		// TODO: Model transform 
		// -----------------------
		glm::mat4 modelMatrix = glm::mat4(1.0f);
		modelMatrix = glm::translate(modelMatrix, position);
        modelMatrix = glm::scale(modelMatrix, scale);
        // -----------------------

		// Set model-view-projection matrix
		glm::mat4 mvp = cameraMatrix * modelMatrix;
		glUniformMatrix4fv(mvpMatrixID, 1, GL_FALSE, &mvp[0][0]);

		// Enable UV buffer and texture sampler
		glEnableVertexAttribArray(2); 
        glBindBuffer(GL_ARRAY_BUFFER, uvBufferID); 
        glVertexAttribPointer(2, 2, GL_FLOAT, GL_FALSE, 0, 0); 
 
        // Set textureSampler to use texture unit 0 
        glActiveTexture(GL_TEXTURE0); 
        glBindTexture(GL_TEXTURE_2D, textureID);
		glUniform1i(textureSamplerID, 0); 

		glDrawElements(
			GL_TRIANGLES,      // mode
			36,    			   // number of indices
			GL_UNSIGNED_INT,   // type
			(void*)0           // element array buffer offset
		);

		glDisableVertexAttribArray(0);
		glDisableVertexAttribArray(1);
        //glDisableVertexAttribArray(2);
		glBindVertexArray(0);
	}

	void cleanup() {
		glDeleteBuffers(1, &vertexBufferID);
		glDeleteBuffers(1, &colorBufferID);
		glDeleteBuffers(1, &indexBufferID);
		glDeleteBuffers(1, &uvBufferID);
		glDeleteTextures(1, &textureID);
		glDeleteVertexArrays(1, &vertexArrayID);
		glDeleteProgram(programID);
	}
};

static uint32_t hashGrid(int x, int z, uint32_t salt) {
	uint32_t value = static_cast<uint32_t>(x) * 0x8da6b343u ^
		static_cast<uint32_t>(z) * 0xd8163841u ^ salt;
	value ^= value >> 16;
	value *= 0x7feb352du;
	value ^= value >> 15;
	value *= 0x846ca68bu;
	return value ^ (value >> 16);
}

static float randomGrid(int x, int z, uint32_t salt) {
	return static_cast<float>(hashGrid(x, z, salt) >> 8) / 16777216.0f;
}

static float valueNoise(float x, float z, uint32_t salt) {
	const int x0 = static_cast<int>(std::floor(x));
	const int z0 = static_cast<int>(std::floor(z));
	const float tx = x - x0;
	const float tz = z - z0;
	const float sx = tx * tx * (3.0f - 2.0f * tx);
	const float sz = tz * tz * (3.0f - 2.0f * tz);
	const auto sample = [salt](int sampleX, int sampleZ) {
		return randomGrid(sampleX, sampleZ, salt) * 2.0f - 1.0f;
	};
	const float lower = glm::mix(sample(x0, z0), sample(x0 + 1, z0), sx);
	const float upper = glm::mix(sample(x0, z0 + 1), sample(x0 + 1, z0 + 1), sx);
	return glm::mix(lower, upper, sz);
}

#endif
