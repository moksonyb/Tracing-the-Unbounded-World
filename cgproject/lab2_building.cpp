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

struct RayBounds {
	glm::vec3 minimum;
	glm::vec3 maximum;
};

static bool intersectRayBounds(const glm::vec3& origin,
	const glm::vec3& direction, const RayBounds& bounds,
	float maxDistance, float& nearDistance) {
	float tMin = 0.0f;
	float tMax = maxDistance;
	for (int axis = 0; axis < 3; ++axis) {
		if (std::abs(direction[axis]) < 0.000001f) {
			if (origin[axis] < bounds.minimum[axis] ||
				origin[axis] > bounds.maximum[axis])
				return false;
			continue;
		}
		const float inverseDirection = 1.0f / direction[axis];
		float first = (bounds.minimum[axis] - origin[axis]) *
			inverseDirection;
		float second = (bounds.maximum[axis] - origin[axis]) *
			inverseDirection;
		if (first > second)
			std::swap(first, second);
		tMin = std::max(tMin, first);
		tMax = std::min(tMax, second);
		if (tMax < tMin)
			return false;
	}
	nearDistance = tMin;
	return tMax >= 0.0f;
}

class RayBoundsBVH {
	struct Node {
		RayBounds bounds;
		size_t first = 0;
		size_t count = 0;
		int left = -1;
		int right = -1;
	};

	std::vector<RayBounds> primitiveBounds;
	std::vector<size_t> primitiveIndices;
	std::vector<Node> nodes;

	int buildNode(size_t first, size_t end) {
		const int nodeIndex = static_cast<int>(nodes.size());
		nodes.push_back(Node());
		RayBounds bounds = primitiveBounds[primitiveIndices[first]];
		glm::vec3 centroidMinimum =
			(bounds.minimum + bounds.maximum) * 0.5f;
		glm::vec3 centroidMaximum = centroidMinimum;
		for (size_t i = first + 1; i < end; ++i) {
			const RayBounds& item = primitiveBounds[primitiveIndices[i]];
			bounds.minimum = glm::min(bounds.minimum, item.minimum);
			bounds.maximum = glm::max(bounds.maximum, item.maximum);
			const glm::vec3 centroid = (item.minimum + item.maximum) * 0.5f;
			centroidMinimum = glm::min(centroidMinimum, centroid);
			centroidMaximum = glm::max(centroidMaximum, centroid);
		}
		nodes[nodeIndex].bounds = bounds;
		const size_t count = end - first;
		if (count <= 4) {
			nodes[nodeIndex].first = first;
			nodes[nodeIndex].count = count;
			return nodeIndex;
		}

		const glm::vec3 centroidExtent = centroidMaximum - centroidMinimum;
		int axis = 0;
		if (centroidExtent.y > centroidExtent.x)
			axis = 1;
		if (centroidExtent.z > centroidExtent[axis])
			axis = 2;
		const size_t middle = first + count / 2;
		std::nth_element(primitiveIndices.begin() + first,
			primitiveIndices.begin() + middle,
			primitiveIndices.begin() + end,
			[this, axis](size_t leftIndex, size_t rightIndex) {
				const RayBounds& left = primitiveBounds[leftIndex];
				const RayBounds& right = primitiveBounds[rightIndex];
				const float leftCenter =
					(left.minimum[axis] + left.maximum[axis]) * 0.5f;
				const float rightCenter =
					(right.minimum[axis] + right.maximum[axis]) * 0.5f;
				return leftCenter < rightCenter;
			});
		nodes[nodeIndex].left = buildNode(first, middle);
		nodes[nodeIndex].right = buildNode(middle, end);
		return nodeIndex;
	}

public:
	void build(const std::vector<RayBounds>& bounds) {
		primitiveBounds = bounds;
		primitiveIndices.resize(bounds.size());
		for (size_t i = 0; i < primitiveIndices.size(); ++i)
			primitiveIndices[i] = i;
		nodes.clear();
		nodes.reserve(bounds.size() * 2);
		if (!bounds.empty())
			buildNode(0, bounds.size());
	}

	template <typename Visitor>
	void visitRay(const glm::vec3& origin, const glm::vec3& direction,
		float& maxDistance, Visitor visitor) const {
		if (nodes.empty())
			return;
		int stack[128];
		size_t stackSize = 0;
		stack[stackSize++] = 0;
		while (stackSize > 0) {
			const Node& node = nodes[stack[--stackSize]];
			float nearDistance = 0.0f;
			if (!intersectRayBounds(origin, direction, node.bounds,
				maxDistance, nearDistance))
				continue;
			if (node.count > 0) {
				for (size_t i = node.first; i < node.first + node.count; ++i) {
					const size_t primitiveIndex = primitiveIndices[i];
					if (intersectRayBounds(origin, direction,
						primitiveBounds[primitiveIndex], maxDistance,
						nearDistance))
						visitor(primitiveIndex);
				}
			} else {
				stack[stackSize++] = node.left;
				stack[stackSize++] = node.right;
			}
		}
	}
};

static bool intersectRayTriangle(const glm::vec3& origin,
	const glm::vec3& direction, const SoftwareRayTriangle& triangle,
	float& distance) {
	const glm::vec3 edge1 = triangle.vertices[1] - triangle.vertices[0];
	const glm::vec3 edge2 = triangle.vertices[2] - triangle.vertices[0];
	const glm::vec3 p = glm::cross(direction, edge2);
	const float determinant = glm::dot(edge1, p);
	if (std::abs(determinant) < 0.000001f)
		return false;
	const float inverseDeterminant = 1.0f / determinant;
	const glm::vec3 offset = origin - triangle.vertices[0];
	const float u = glm::dot(offset, p) * inverseDeterminant;
	if (u < 0.0f || u > 1.0f)
		return false;
	const glm::vec3 q = glm::cross(offset, edge1);
	const float v = glm::dot(direction, q) * inverseDeterminant;
	if (v < 0.0f || u + v > 1.0f)
		return false;
	distance = glm::dot(edge2, q) * inverseDeterminant;
	return distance > 0.001f;
}

class SoftwareTriangleBVH {
	RayBoundsBVH boundsBVH;

public:
	void build(const std::vector<SoftwareRayTriangle>& triangles) {
		std::vector<RayBounds> bounds;
		bounds.reserve(triangles.size());
		for (const SoftwareRayTriangle& triangle : triangles) {
			RayBounds triangleBounds;
			triangleBounds.minimum = glm::min(triangle.vertices[0],
				glm::min(triangle.vertices[1], triangle.vertices[2]));
			triangleBounds.maximum = glm::max(triangle.vertices[0],
				glm::max(triangle.vertices[1], triangle.vertices[2]));
			bounds.push_back(triangleBounds);
		}
		boundsBVH.build(bounds);
	}

	bool trace(const std::vector<SoftwareRayTriangle>& triangles,
		const glm::vec3& origin, const glm::vec3& direction,
		float maxDistance, float& hitDistance, glm::vec3& hitColor,
		float minDistance = 0.001f) const {
		bool hit = false;
		float closestDistance = std::min(maxDistance, hitDistance);
		boundsBVH.visitRay(origin, direction, closestDistance,
			[&](size_t triangleIndex) {
				float distance = 0.0f;
				const SoftwareRayTriangle& triangle = triangles[triangleIndex];
				if (intersectRayTriangle(origin, direction, triangle, distance) &&
					distance > minDistance && distance < hitDistance &&
					distance < maxDistance) {
					hitDistance = distance;
					closestDistance = distance;
					hitColor = triangle.baseColor;
					hit = true;
				}
			});
		return hit;
	}
};

template <typename RowFunction>
static void parallelForRows(int rowCount, const RowFunction& processRow) {
	if (rowCount <= 0)
		return;
	std::atomic<int> nextRow(0);
	const auto workerFunction = [&]() {
		int row = nextRow.fetch_add(1, std::memory_order_relaxed);
		while (row < rowCount) {
			processRow(row);
			row = nextRow.fetch_add(1, std::memory_order_relaxed);
		}
	};
	const unsigned int availableThreads =
		std::thread::hardware_concurrency();
	const unsigned int workerCount = std::max(1u,
		std::min(8u, availableThreads == 0 ? 1u : availableThreads));
	std::vector<std::thread> workers;
	workers.reserve(workerCount - 1);
	try {
		for (unsigned int worker = 1; worker < workerCount; ++worker)
			workers.push_back(std::thread(workerFunction));
	} catch (const std::system_error& error) {
		for (std::thread& worker : workers)
			if (worker.joinable())
				worker.join();
		nextRow.store(0, std::memory_order_relaxed);
		std::cerr << "Could not start worker threads: " << error.what()
			<< ". Processing rows serially." << std::endl;
		workerFunction();
		return;
	}
	workerFunction();
	for (std::thread& worker : workers)
		worker.join();
}

struct GLTFModel {
	struct Primitive {
		GLuint vertexArray = 0;
		GLuint texture = 0;
		GLsizei indexCount = 0;
		GLenum indexType = GL_UNSIGNED_INT;
		GLenum mode = GL_TRIANGLES;
		size_t indexOffset = 0;
		glm::mat4 nodeTransform = glm::mat4(1.0f);
		glm::vec4 baseColor = glm::vec4(1.0f);
		glm::vec3 rayBaseColor = glm::vec3(1.0f);
		bool hasTexture = false;
	};

	std::vector<Primitive> primitives;
	std::vector<SoftwareRayTriangle> rayTriangles;
	SoftwareTriangleBVH rayBVH;
	std::vector<GLuint> buffers;
	std::vector<GLuint> vertexArrays;
	std::vector<GLuint> textures;
	std::vector<GLuint> texturesByImage;
	std::vector<glm::vec3> textureAverages;
	float minimumY = 0.0f;
	bool hasPositionBounds = false;
	float rayBoundingRadius = 0.0f;

	bool traceRay(const glm::vec3& origin, const glm::vec3& direction,
		float maxDistance, float& hitDistance, glm::vec3& hitColor,
		float minDistance = 0.001f) const {
		return rayBVH.trace(rayTriangles, origin, direction,
			maxDistance, hitDistance, hitColor, minDistance);
	}

	bool readIndex(const tinygltf::Model& model,
		const tinygltf::Accessor& accessor, size_t index,
		uint32_t& value) const {
		if (accessor.bufferView < 0 ||
			static_cast<size_t>(accessor.bufferView) >= model.bufferViews.size())
			return false;
		const tinygltf::BufferView& view =
			model.bufferViews[accessor.bufferView];
		if (view.buffer < 0 ||
			static_cast<size_t>(view.buffer) >= model.buffers.size())
			return false;
		const tinygltf::Buffer& buffer = model.buffers[view.buffer];
		const int stride = accessor.ByteStride(view);
		size_t componentSize = 0;
		switch (accessor.componentType) {
		case TINYGLTF_COMPONENT_TYPE_UNSIGNED_BYTE:
			componentSize = sizeof(uint8_t);
			break;
		case TINYGLTF_COMPONENT_TYPE_UNSIGNED_SHORT:
			componentSize = sizeof(uint16_t);
			break;
		case TINYGLTF_COMPONENT_TYPE_UNSIGNED_INT:
			componentSize = sizeof(uint32_t);
			break;
		default:
			return false;
		}
		if (stride < 0 || static_cast<size_t>(stride) < componentSize ||
			view.byteOffset + accessor.byteOffset +
				index * static_cast<size_t>(stride) + componentSize >
				buffer.data.size())
			return false;
		const unsigned char* data = buffer.data.data() + view.byteOffset +
			accessor.byteOffset + index * static_cast<size_t>(stride);
		switch (accessor.componentType) {
		case TINYGLTF_COMPONENT_TYPE_UNSIGNED_BYTE:
			value = *data;
			break;
		case TINYGLTF_COMPONENT_TYPE_UNSIGNED_SHORT: {
			uint16_t shortValue;
			std::memcpy(&shortValue, data, sizeof(shortValue));
			value = shortValue;
			break;
		}
		case TINYGLTF_COMPONENT_TYPE_UNSIGNED_INT:
			std::memcpy(&value, data, sizeof(value));
			break;
		default:
			return false;
		}
		return true;
	}

	bool captureRayTriangles(const tinygltf::Model& model,
		const tinygltf::Primitive& source, const glm::mat4& nodeTransform,
		const glm::vec3& color, std::vector<SoftwareRayTriangle>& triangles) {
		const auto positionIt = source.attributes.find("POSITION");
		if (positionIt == source.attributes.end() || source.indices < 0 ||
			static_cast<size_t>(source.indices) >= model.accessors.size() ||
			(source.mode >= 0 && source.mode != TINYGLTF_MODE_TRIANGLES))
			return true;
		const int positionIndex = positionIt->second;
		if (positionIndex < 0 ||
			static_cast<size_t>(positionIndex) >= model.accessors.size())
			return false;
		const tinygltf::Accessor& positions = model.accessors[positionIndex];
		const tinygltf::Accessor& indices = model.accessors[source.indices];
		if (positions.count == 0)
			return true;
		if (positions.type != TINYGLTF_TYPE_VEC3 ||
			positions.componentType != TINYGLTF_COMPONENT_TYPE_FLOAT ||
			positions.bufferView < 0 ||
			static_cast<size_t>(positions.bufferView) >= model.bufferViews.size())
			return true;
		const tinygltf::BufferView& positionView =
			model.bufferViews[positions.bufferView];
		if (positionView.buffer < 0 ||
			static_cast<size_t>(positionView.buffer) >= model.buffers.size())
			return false;
		const tinygltf::Buffer& positionBuffer =
			model.buffers[positionView.buffer];
		const int positionStride = positions.ByteStride(positionView);
		if (positionStride < static_cast<int>(sizeof(float) * 3))
			return false;
		const size_t positionStart =
			positionView.byteOffset + positions.byteOffset;
		if (positionStart + (positions.count - 1) *
			static_cast<size_t>(positionStride) + sizeof(float) * 3 >
			positionBuffer.data.size())
			return false;

		std::vector<glm::vec3> vertices(positions.count);
		for (size_t i = 0; i < positions.count; ++i) {
			float components[3];
			std::memcpy(components, positionBuffer.data.data() + positionStart +
				i * static_cast<size_t>(positionStride), sizeof(components));
			const glm::vec4 transformed = nodeTransform *
				glm::vec4(components[0], components[1], components[2], 1.0f);
			vertices[i] = glm::vec3(transformed);
			rayBoundingRadius = std::max(rayBoundingRadius,
				glm::length(vertices[i]));
		}

		if (indices.count % 3 != 0)
			return true;
		for (size_t i = 0; i < indices.count; i += 3) {
			uint32_t triangleIndices[3];
			if (!readIndex(model, indices, i, triangleIndices[0]) ||
				!readIndex(model, indices, i + 1, triangleIndices[1]) ||
				!readIndex(model, indices, i + 2, triangleIndices[2]))
				return false;
			if (triangleIndices[0] >= vertices.size() ||
				triangleIndices[1] >= vertices.size() ||
				triangleIndices[2] >= vertices.size())
				return false;
			SoftwareRayTriangle triangle;
			triangle.vertices[0] = vertices[triangleIndices[0]];
			triangle.vertices[1] = vertices[triangleIndices[1]];
			triangle.vertices[2] = vertices[triangleIndices[2]];
			triangle.baseColor = color;
			triangles.push_back(triangle);
		}
		return true;
	}

	GLuint loadBaseColorTexture(const tinygltf::Model& model, int materialIndex) {
		if (materialIndex < 0 ||
			static_cast<size_t>(materialIndex) >= model.materials.size())
			return 0;
		const tinygltf::Material& material = model.materials[materialIndex];
		const int textureIndex =
			material.pbrMetallicRoughness.baseColorTexture.index;
		if (textureIndex < 0 ||
			static_cast<size_t>(textureIndex) >= model.textures.size())
			return 0;

		const int imageIndex = model.textures[textureIndex].source;
		if (imageIndex < 0 || static_cast<size_t>(imageIndex) >= model.images.size())
			return 0;
		if (texturesByImage[imageIndex] != 0)
			return texturesByImage[imageIndex];

		const tinygltf::Image& image = model.images[imageIndex];
		if (image.image.empty() || image.bits != 8 ||
			image.width <= 0 || image.height <= 0)
			return 0;
		glm::vec3 average(0.0f);
		const size_t pixelCount =
			static_cast<size_t>(image.width) * image.height;
		for (size_t pixel = 0; pixel < pixelCount; ++pixel) {
			const size_t offset = pixel * image.component;
			const float red = image.image[offset] / 255.0f;
			const float green = image.component >= 3
				? image.image[offset + 1] / 255.0f : red;
			const float blue = image.component >= 3
				? image.image[offset + 2] / 255.0f : red;
			average += glm::vec3(std::pow(red, 2.2f),
				std::pow(green, 2.2f), std::pow(blue, 2.2f));
		}
		textureAverages[imageIndex] = average /
			static_cast<float>(pixelCount);

		GLenum format = 0;
		GLenum internalFormat = 0;
		switch (image.component) {
		case 1: format = GL_RED; internalFormat = GL_R8; break;
		case 2: format = GL_RG; internalFormat = GL_RG8; break;
		case 3: format = GL_RGB; internalFormat = GL_SRGB8; break;
		case 4: format = GL_RGBA; internalFormat = GL_SRGB8_ALPHA8; break;
		default: return 0;
		}

		GLuint texture = 0;
		glGenTextures(1, &texture);
		glBindTexture(GL_TEXTURE_2D, texture);
		glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_REPEAT);
		glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_REPEAT);
		glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER,
			GL_LINEAR_MIPMAP_LINEAR);
		glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
		glTexImage2D(GL_TEXTURE_2D, 0, internalFormat, image.width, image.height,
			0, format, GL_UNSIGNED_BYTE, image.image.data());
		glGenerateMipmap(GL_TEXTURE_2D);
		textures.push_back(texture);
		texturesByImage[imageIndex] = texture;
		return texture;
	}

	glm::mat4 getNodeTransform(const tinygltf::Node& node) const {
		if (node.matrix.size() == 16)
			return glm::make_mat4(node.matrix.data());

		glm::mat4 transform(1.0f);
		if (node.translation.size() == 3)
			transform = glm::translate(transform, glm::vec3(
				node.translation[0], node.translation[1], node.translation[2]));
		if (node.rotation.size() == 4) {
			const glm::quat rotation(node.rotation[3], node.rotation[0],
				node.rotation[1], node.rotation[2]);
			transform *= glm::mat4_cast(rotation);
		}
		if (node.scale.size() == 3)
			transform = glm::scale(transform, glm::vec3(
				node.scale[0], node.scale[1], node.scale[2]));
		return transform;
	}

	bool addNode(tinygltf::Model& model, int nodeIndex,
		const glm::mat4& parentTransform) {
		if (nodeIndex < 0 || static_cast<size_t>(nodeIndex) >= model.nodes.size())
			return false;
		const tinygltf::Node& node = model.nodes[nodeIndex];
		const glm::mat4 nodeTransform = parentTransform * getNodeTransform(node);
		if (node.mesh >= 0) {
			if (static_cast<size_t>(node.mesh) >= model.meshes.size())
				return false;
			const tinygltf::Mesh& mesh = model.meshes[node.mesh];
			for (const tinygltf::Primitive& source : mesh.primitives) {
				const auto positionIt = source.attributes.find("POSITION");
				const tinygltf::Accessor* indices = source.indices >= 0 &&
					static_cast<size_t>(source.indices) < model.accessors.size()
					? &model.accessors[source.indices] : nullptr;
				if (positionIt == source.attributes.end() || !indices ||
					indices->bufferView < 0 ||
					static_cast<size_t>(indices->bufferView) >= buffers.size()) {
					std::cerr << "Skipping unsupported primitive in GLB model."
						<< std::endl;
					continue;
				}
				const int positionAccessorIndex = positionIt->second;
				if (positionAccessorIndex >= 0 &&
					static_cast<size_t>(positionAccessorIndex) <
						model.accessors.size()) {
					const tinygltf::Accessor& positionAccessor =
						model.accessors[positionAccessorIndex];
					if (positionAccessor.minValues.size() >= 3 &&
						positionAccessor.maxValues.size() >= 3) {
						for (int corner = 0; corner < 8; ++corner) {
							const glm::vec3 position(
								static_cast<float>((corner & 1)
									? positionAccessor.maxValues[0]
									: positionAccessor.minValues[0]),
								static_cast<float>((corner & 2)
									? positionAccessor.maxValues[1]
									: positionAccessor.minValues[1]),
								static_cast<float>((corner & 4)
									? positionAccessor.maxValues[2]
									: positionAccessor.minValues[2]));
							const float transformedY =
								(nodeTransform * glm::vec4(position, 1.0f)).y;
							if (!hasPositionBounds || transformedY < minimumY)
								minimumY = transformedY;
							hasPositionBounds = true;
						}
					}
				}

				GLuint vertexArray = 0;
				glGenVertexArrays(1, &vertexArray);
				glBindVertexArray(vertexArray);
				for (const auto& attribute : source.attributes) {
					int location = -1;
					if (attribute.first == "POSITION") location = 0;
					else if (attribute.first == "NORMAL") location = 1;
					else if (attribute.first == "TEXCOORD_0") location = 2;
					if (location < 0 || attribute.second < 0 ||
						static_cast<size_t>(attribute.second) >= model.accessors.size())
						continue;

					const tinygltf::Accessor& accessor =
						model.accessors[attribute.second];
					if (accessor.bufferView < 0 ||
						static_cast<size_t>(accessor.bufferView) >= buffers.size())
						continue;
					const tinygltf::BufferView& view =
						model.bufferViews[accessor.bufferView];
					const int stride = accessor.ByteStride(view);
					if (stride < 0)
						continue;

					glBindBuffer(GL_ARRAY_BUFFER, buffers[accessor.bufferView]);
					glEnableVertexAttribArray(location);
					glVertexAttribPointer(location, accessor.type,
						accessor.componentType,
						accessor.normalized ? GL_TRUE : GL_FALSE, stride,
						reinterpret_cast<const void*>(
							static_cast<uintptr_t>(accessor.byteOffset)));
				}

				glBindBuffer(GL_ELEMENT_ARRAY_BUFFER, buffers[indices->bufferView]);
				Primitive primitive;
				primitive.vertexArray = vertexArray;
				primitive.indexCount = static_cast<GLsizei>(indices->count);
				primitive.indexType = indices->componentType;
				primitive.indexOffset = indices->byteOffset;
				primitive.mode = source.mode < 0 ? GL_TRIANGLES : source.mode;
				primitive.nodeTransform = nodeTransform;
				if (source.material >= 0 &&
					static_cast<size_t>(source.material) < model.materials.size()) {
					const tinygltf::Material& material =
						model.materials[source.material];
					const std::vector<double>& color =
						material.pbrMetallicRoughness.baseColorFactor;
					if (color.size() == 4)
						primitive.baseColor = glm::vec4(
							color[0], color[1], color[2], color[3]);
					primitive.texture = loadBaseColorTexture(model, source.material);
					primitive.hasTexture = primitive.texture != 0;
					primitive.rayBaseColor = glm::vec3(primitive.baseColor);
					const int textureIndex = model.materials[source.material]
						.pbrMetallicRoughness.baseColorTexture.index;
					if (textureIndex >= 0 &&
						static_cast<size_t>(textureIndex) < model.textures.size()) {
						const int imageIndex = model.textures[textureIndex].source;
						if (imageIndex >= 0 &&
							static_cast<size_t>(imageIndex) <
								textureAverages.size())
							primitive.rayBaseColor *=
								textureAverages[imageIndex];
					}
				}
				if (!captureRayTriangles(model, source, nodeTransform,
					primitive.rayBaseColor, rayTriangles)) {
					std::cerr << "Failed to capture software ray geometry."
						<< std::endl;
					glDeleteVertexArrays(1, &vertexArray);
					return false;
				}
				primitives.push_back(primitive);
				vertexArrays.push_back(vertexArray);
			}
		}

		for (int child : node.children) {
			if (!addNode(model, child, nodeTransform))
				return false;
		}
		return true;
	}

	bool load(const std::string& path) {
		tinygltf::TinyGLTF loader;
		tinygltf::Model model;
		std::string error;
		std::string warning;
		if (!loader.LoadBinaryFromFile(&model, &error, &warning, path)) {
			std::cerr << "Failed to load GLB " << path << ": "
				<< (error.empty() ? warning : error) << std::endl;
			return false;
		}
		if (!warning.empty())
			std::cerr << "GLB warning for " << path << ": " << warning << std::endl;

		texturesByImage.resize(model.images.size(), 0);
		textureAverages.resize(model.images.size(), glm::vec3(1.0f));
		buffers.resize(model.bufferViews.size(), 0);
		for (size_t i = 0; i < model.bufferViews.size(); ++i) {
			const tinygltf::BufferView& view = model.bufferViews[i];
			if (view.buffer < 0 ||
				static_cast<size_t>(view.buffer) >= model.buffers.size())
				continue;
			const tinygltf::Buffer& buffer = model.buffers[view.buffer];
			if (view.byteOffset + view.byteLength > buffer.data.size())
				continue;
			glGenBuffers(1, &buffers[i]);
			glBindBuffer(GL_ARRAY_BUFFER, buffers[i]);
			glBufferData(GL_ARRAY_BUFFER, view.byteLength,
				buffer.data.data() + view.byteOffset, GL_STATIC_DRAW);
		}

		if (model.defaultScene < 0 ||
			static_cast<size_t>(model.defaultScene) >= model.scenes.size()) {
			std::cerr << "GLB model has no default scene: " << path << std::endl;
			cleanup();
			return false;
		}
		const tinygltf::Scene& scene = model.scenes[model.defaultScene];
		for (int root : scene.nodes) {
			if (!addNode(model, root, glm::mat4(1.0f))) {
				std::cerr << "Invalid node hierarchy in GLB model: " << path
					<< std::endl;
				cleanup();
				return false;
			}
		}
		if (primitives.empty()) {
			std::cerr << "GLB model contains no drawable primitives: " << path
				<< std::endl;
			cleanup();
			return false;
		}
		rayBVH.build(rayTriangles);
		glBindVertexArray(0);
		return true;
	}

	void render(const glm::mat4& cameraMatrix, const glm::mat4& instanceTransform,
		GLuint mvpMatrixID, GLuint modelMatrixID, GLuint baseColorID,
		GLuint textureEnabledID) const {
		for (const Primitive& primitive : primitives) {
			const glm::mat4 modelMatrix =
				instanceTransform * primitive.nodeTransform;
			const glm::mat4 mvp = cameraMatrix * modelMatrix;
			glUniformMatrix4fv(mvpMatrixID, 1, GL_FALSE, &mvp[0][0]);
			glUniformMatrix4fv(modelMatrixID, 1, GL_FALSE, &modelMatrix[0][0]);
			glUniform4fv(baseColorID, 1, &primitive.baseColor[0]);
			glUniform1i(textureEnabledID, primitive.hasTexture ? 1 : 0);
			glActiveTexture(GL_TEXTURE0);
			glBindTexture(GL_TEXTURE_2D, primitive.texture);
			glBindVertexArray(primitive.vertexArray);
			glDrawElements(primitive.mode, primitive.indexCount,
				primitive.indexType, reinterpret_cast<const void*>(
					static_cast<uintptr_t>(primitive.indexOffset)));
		}
		glBindVertexArray(0);
	}

	void renderDepth(const glm::mat4& lightSpaceMatrix,
		const glm::mat4& instanceTransform, GLint depthMvpMatrixID) const {
		for (const Primitive& primitive : primitives) {
			const glm::mat4 modelMatrix =
				instanceTransform * primitive.nodeTransform;
			const glm::mat4 mvp = lightSpaceMatrix * modelMatrix;
			glUniformMatrix4fv(depthMvpMatrixID, 1, GL_FALSE, &mvp[0][0]);
			glBindVertexArray(primitive.vertexArray);
			glDrawElements(primitive.mode, primitive.indexCount,
				primitive.indexType, reinterpret_cast<const void*>(
					static_cast<uintptr_t>(primitive.indexOffset)));
		}
	}

	void cleanup() {
		if (!vertexArrays.empty())
			glDeleteVertexArrays(static_cast<GLsizei>(vertexArrays.size()),
				vertexArrays.data());
		if (!buffers.empty())
			glDeleteBuffers(static_cast<GLsizei>(buffers.size()), buffers.data());
		if (!textures.empty())
			glDeleteTextures(static_cast<GLsizei>(textures.size()), textures.data());
		primitives.clear();
		rayTriangles.clear();
		rayBVH = SoftwareTriangleBVH();
		vertexArrays.clear();
		buffers.clear();
		textures.clear();
		texturesByImage.clear();
		textureAverages.clear();
		minimumY = 0.0f;
		hasPositionBounds = false;
		rayBoundingRadius = 0.0f;
	}
};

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

static void updateCameraFront() {
	const float yaw = glm::radians(cameraYaw);
	const float pitch = glm::radians(cameraPitch);
	cameraFront = glm::normalize(glm::vec3(
		cos(yaw) * cos(pitch),
		sin(pitch),
		sin(yaw) * cos(pitch)));
}

int main(void)
{
	// Initialise GLFW
	if (!glfwInit())
	{
		std::cerr << "Failed to initialize GLFW." << std::endl;
		return -1;
	}

	glfwWindowHint(GLFW_CONTEXT_VERSION_MAJOR, 3);
	glfwWindowHint(GLFW_CONTEXT_VERSION_MINOR, 3);
	glfwWindowHint(GLFW_OPENGL_FORWARD_COMPAT, GL_TRUE); // For MacOS
	glfwWindowHint(GLFW_OPENGL_PROFILE, GLFW_OPENGL_CORE_PROFILE);

	// Open a window and create its OpenGL context
	window = glfwCreateWindow(1024, 768, "Lab 2", NULL, NULL);
	if (window == NULL)
	{
		std::cerr << "Failed to open a GLFW window." << std::endl;
		glfwTerminate();
		return -1;
	}
	glfwMakeContextCurrent(window);

	// Ensure we can capture the escape key being pressed below
	glfwSetInputMode(window, GLFW_STICKY_KEYS, GL_TRUE);
	glfwSetKeyCallback(window, key_callback);
	glfwSetCursorPosCallback(window, mouse_callback);
	glfwSetInputMode(window, GLFW_CURSOR, GLFW_CURSOR_DISABLED);

	// Load OpenGL functions, gladLoadGL returns the loaded version, 0 on error.
	int version = gladLoadGL(glfwGetProcAddress);
	if (version == 0)
	{
		std::cerr << "Failed to initialize OpenGL context." << std::endl;
		return -1;
	}
	initializeAnisotropicFiltering();
	int framebufferWidth = 0;
	int framebufferHeight = 0;
	glfwGetFramebufferSize(window, &framebufferWidth, &framebufferHeight);
	glViewport(0, 0, framebufferWidth, framebufferHeight);

	// Background
	glClearColor(0.2f, 0.2f, 0.25f, 0.0f);

	glEnable(GL_DEPTH_TEST);
	glEnable(GL_CULL_FACE);

	Skybox skybox;
	const std::string skyTexture = assetPath("texture/desert.png");
	skybox.initializeSkybox(skyTexture.c_str());

	const std::string sandDiffuse = assetPath("texture/sand_03_diff_4k.jpg");
	const std::string sandNormal = assetPath("texture/sand_03_nor_gl_4k.exr");
	const std::string sandRoughness = assetPath("texture/sand_03_rough_4k.exr");
	const std::string sandDisplacement = assetPath("texture/sand_03_disp_4k.png");
	GroundPlane ground;
	if (!ground.initialize(sandDiffuse.c_str(), sandNormal.c_str(),
		sandRoughness.c_str(), sandDisplacement.c_str(), skybox.textureID)) {
		skybox.cleanup();
		glfwTerminate();
		return -1;
	}
	VegetationWorld vegetation;
	if (!vegetation.initialize()) {
		ground.cleanup();
		skybox.cleanup();
		glfwTerminate();
		return -1;
	}
	ShadowMap shadowMap;
	if (!shadowMap.initialize()) {
		vegetation.cleanup();
		ground.cleanup();
		skybox.cleanup();
		glfwTerminate();
		return -1;
	}
	AnimatedCharacter character;
	if (!character.initialize(
		assetPath("model/westerncharacter/westerncharacter.glb"),
		"goofy_run")) {
		character.cleanup();
		shadowMap.cleanup();
		vegetation.cleanup();
		ground.cleanup();
		skybox.cleanup();
		glfwTerminate();
		return -1;
	}
	PostProcessing postProcessing;
	if (!postProcessing.initialize(framebufferWidth, framebufferHeight)) {
		postProcessing.cleanup();
		character.cleanup();
		shadowMap.cleanup();
		vegetation.cleanup();
		ground.cleanup();
		skybox.cleanup();
		glfwTerminate();
		return -1;
	}
	PondWorld ponds;
	if (!ponds.initialize(skybox)) {
		ponds.cleanup();
		postProcessing.cleanup();
		character.cleanup();
		shadowMap.cleanup();
		vegetation.cleanup();
		ground.cleanup();
		skybox.cleanup();
		glfwTerminate();
		return -1;
	}
	RaytracedShadowPass raytracedShadows;
	if (!raytracedShadows.initialize(framebufferWidth, framebufferHeight)) {
		raytracedShadows.cleanup();
		ponds.cleanup();
		postProcessing.cleanup();
		character.cleanup();
		shadowMap.cleanup();
		vegetation.cleanup();
		ground.cleanup();
		skybox.cleanup();
		glfwTerminate();
		return -1;
	}

	glm::mat4 projectionMatrix = glm::perspective(
		glm::radians(60.0f),
		static_cast<float>(framebufferWidth) / framebufferHeight,
		0.5f, 10000.0f);
	const glm::vec3 characterSpawnPosition(0.0f, -9.95f, -180.0f);
	const float characterPathRadius = 100.0f;
	const float characterPathAngularSpeed = 0.2f;
	const glm::vec2 characterPathCenter(-100.0f, -45.0f);
	float characterPathAngle = 0.0f;
	glm::vec3 characterPosition(0.0f, -9.95f, -45.0f);
	bool wasCharacterChasing = false;
	double previousTime = glfwGetTime();
	double characterAnimationTime = 0.0;
	double fpsElapsed = 0.0;
	unsigned long frames = 0;

	while (!glfwWindowShouldClose(window)) {
		const double currentTime = glfwGetTime();
		const float deltaTime = static_cast<float>(currentTime - previousTime);
		previousTime = currentTime;
		characterAnimationTime += deltaTime;
		character.update(static_cast<float>(characterAnimationTime));

		glm::vec3 forward(cameraFront.x, 0.0f, cameraFront.z);
		if (glm::length(forward) > 0.0f)
			forward = glm::normalize(forward);
		const glm::vec3 right = glm::normalize(glm::cross(forward, worldUp));
		glm::vec3 movement(0.0f);
		if (glfwGetKey(window, GLFW_KEY_W) == GLFW_PRESS) movement += forward;
		if (glfwGetKey(window, GLFW_KEY_S) == GLFW_PRESS) movement -= forward;
		if (glfwGetKey(window, GLFW_KEY_D) == GLFW_PRESS) movement += right;
		if (glfwGetKey(window, GLFW_KEY_A) == GLFW_PRESS) movement -= right;
		if (glm::length(movement) > 0.0f)
			cameraPosition += glm::normalize(movement) * walkingSpeed * deltaTime;

		if (characterChaseMode != wasCharacterChasing) {
			if (characterChaseMode)
				characterPosition = characterSpawnPosition;
			wasCharacterChasing = characterChaseMode;
		}

		characterPathAngle = std::fmod(
			characterPathAngle + characterPathAngularSpeed * deltaTime,
			6.28318530718f);
		float characterYaw = -characterPathAngle;
		if (characterChaseMode) {
			glm::vec3 toPlayer(
				cameraPosition.x - characterPosition.x,
				0.0f,
				cameraPosition.z - characterPosition.z);
			const float distanceToPlayer = glm::length(toPlayer);
			const float characterStopDistance = 2.0f;
			const float characterChaseSpeed = 45.0f;
			if (distanceToPlayer > characterStopDistance) {
				toPlayer = glm::normalize(toPlayer);
				const float chaseStep = std::min(
					characterChaseSpeed * deltaTime,
					distanceToPlayer - characterStopDistance);
				characterPosition += toPlayer * chaseStep;
			}
			characterYaw = std::atan2(toPlayer.x, toPlayer.z);
		} else {
			characterPosition = glm::vec3(
				characterPathCenter.x +
					characterPathRadius * std::cos(characterPathAngle),
				-9.95f,
				characterPathCenter.y +
					characterPathRadius * std::sin(characterPathAngle));
		}

		glm::mat4 characterTransform(1.0f);
		characterTransform = glm::translate(characterTransform, characterPosition);
		characterTransform = glm::rotate(characterTransform,
			characterYaw,
			glm::vec3(0.0f, 1.0f, 0.0f));
		characterTransform = glm::scale(characterTransform, glm::vec3(10.0f));

		const glm::mat4 viewMatrix = glm::lookAt(
			cameraPosition, cameraPosition + cameraFront, worldUp);
		const glm::mat4 viewProjection = projectionMatrix * viewMatrix;
		vegetation.update(cameraPosition);

		const glm::vec3 lightPosition = shadowMap.lightPosition(cameraPosition);
		const glm::mat4 nearLightSpaceMatrix =
			shadowMap.lightSpaceMatrix(
				cameraPosition, ShadowMap::nearHalfExtent);
		const glm::mat4 farLightSpaceMatrix =
			shadowMap.lightSpaceMatrix(
				cameraPosition, ShadowMap::farHalfExtent);

		shadowMap.begin(shadowMap.nearDepthTextureID);
		ground.renderDepth(nearLightSpaceMatrix, cameraPosition,
			shadowMap.depthProgramID, shadowMap.depthMvpMatrixID);
		vegetation.renderDepth(nearLightSpaceMatrix, cameraPosition,
			shadowMap.depthProgramID, shadowMap.depthMvpMatrixID);
		character.renderDepth(nearLightSpaceMatrix, characterTransform);
		shadowMap.begin(shadowMap.farDepthTextureID);
		ground.renderDepth(farLightSpaceMatrix, cameraPosition,
			shadowMap.depthProgramID, shadowMap.depthMvpMatrixID);
		vegetation.renderDepth(farLightSpaceMatrix, cameraPosition,
			shadowMap.depthProgramID, shadowMap.depthMvpMatrixID);
		character.renderDepth(farLightSpaceMatrix, characterTransform);
		shadowMap.end(framebufferWidth, framebufferHeight);

		postProcessing.beginScene();
		skybox.position = cameraPosition + glm::vec3(0.0f, 20.0f, 0.0f);
		glDepthMask(GL_FALSE);
		glDisable(GL_CULL_FACE);
		skybox.render(viewProjection);
		glEnable(GL_CULL_FACE);
		glDepthMask(GL_TRUE);
		ground.render(viewProjection, cameraPosition, cameraFront,
			nearLightSpaceMatrix,
			farLightSpaceMatrix, shadowMap.nearDepthTextureID,
			shadowMap.farDepthTextureID, lightPosition, sceneLightIntensity);
		vegetation.render(viewProjection, cameraPosition, cameraFront,
			nearLightSpaceMatrix,
			farLightSpaceMatrix, shadowMap.nearDepthTextureID,
			shadowMap.farDepthTextureID, lightPosition, sceneLightIntensity);
		character.render(viewProjection, characterTransform,
			nearLightSpaceMatrix, farLightSpaceMatrix, cameraPosition,
			cameraFront,
			shadowMap.nearDepthTextureID, shadowMap.farDepthTextureID,
			lightPosition, sceneLightIntensity);
		ponds.render(softwarePondMode, viewProjection, projectionMatrix,
			viewMatrix, cameraPosition, cameraFront, vegetation, character,
			characterTransform);
		if (!raytracedShadows.update(softwarePondMode,
			postProcessing.sceneDepthTextureID, projectionMatrix, viewMatrix,
			lightPosition, vegetation, character, characterTransform))
			glfwSetWindowShouldClose(window, GL_TRUE);
		postProcessing.render(projectionMatrix,
			raytracedShadows.shadowTextureID);

		++frames;
		fpsElapsed += deltaTime;
		if (fpsElapsed >= 1.0) {
			std::ostringstream title;
			title << "Lab 2 | FPS: " << std::fixed << std::setprecision(1)
				<< frames / fpsElapsed << " | Pond + soft shadows: "
				<< (softwarePondMode ? "ON" : "OFF") << " (P toggles)";
			title << " | Character: "
				<< (characterChaseMode ? "chasing" : "circular")
				<< " (C toggles)";
			glfwSetWindowTitle(window, title.str().c_str());
			frames = 0;
			fpsElapsed = 0.0;
		}

		glfwSwapBuffers(window);
		glfwPollEvents();
	}

	ponds.cleanup();
	raytracedShadows.cleanup();
	postProcessing.cleanup();
	shadowMap.cleanup();
	character.cleanup();
	vegetation.cleanup();
	ground.cleanup();
	skybox.cleanup();

	// Close OpenGL window and terminate GLFW
	glfwTerminate();

	return 0;
}

// Is called whenever a key is pressed/released via GLFW
void key_callback(GLFWwindow *window, int key, int scancode, int action, int mode)
{
	if (key == GLFW_KEY_C && action == GLFW_PRESS) {
		characterChaseMode = !characterChaseMode;
		std::cout << "Character "
			<< (characterChaseMode ? "chasing the player" : "following circular path")
			<< std::endl;
	}

	if (key == GLFW_KEY_P && action == GLFW_PRESS) {
		softwarePondMode = !softwarePondMode;
		std::cout << "Ray-traced ponds and soft shadows "
			<< (softwarePondMode ? "enabled" : "disabled") << std::endl;
	}

	if (key == GLFW_KEY_R && action == GLFW_PRESS) {
		cameraPosition = glm::vec3(0.0f, 2.0f, 0.0f);
		cameraYaw = -90.0f;
		cameraPitch = 0.0f;
		firstMouse = true;
		updateCameraFront();
	}

	if (key == GLFW_KEY_ESCAPE && action == GLFW_PRESS)
		glfwSetWindowShouldClose(window, GL_TRUE);
}

void mouse_callback(GLFWwindow *window, double xpos, double ypos)
{
	if (firstMouse) {
		lastMouseX = xpos;
		lastMouseY = ypos;
		firstMouse = false;
		return;
	}

	const float xOffset = static_cast<float>(xpos - lastMouseX);
	const float yOffset = static_cast<float>(lastMouseY - ypos);
	lastMouseX = xpos;
	lastMouseY = ypos;

	cameraYaw += xOffset * mouseSensitivity;
	cameraPitch += yOffset * mouseSensitivity;
	cameraPitch = glm::clamp(cameraPitch, -89.0f, 89.0f);
	updateCameraFront();
}
