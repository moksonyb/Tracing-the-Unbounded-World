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
#include <cstring>
#include <algorithm>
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
static bool firstMouse = true;
static double lastMouseX = 512.0;
static double lastMouseY = 384.0;
static const float mouseSensitivity = 0.1f;
static const float walkingSpeed = 35.0f;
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

static GLuint LoadTextureTileBox(const char *texture_file_path) {
	stbi_set_flip_vertically_on_load(false);
    int w, h, channels;
    uint8_t* img = stbi_load(texture_file_path, &w, &h, &channels, 3);
    GLuint texture;
    glGenTextures(1, &texture);  
    glBindTexture(GL_TEXTURE_2D, texture);  

    // To tile textures on a box, we set wrapping to repeat
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_REPEAT);	
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_REPEAT);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR_MIPMAP_LINEAR);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);

    if (img) {
        glTexImage2D(GL_TEXTURE_2D, 0, GL_RGB, w, h, 0, GL_RGB, GL_UNSIGNED_BYTE, img);
        glGenerateMipmap(GL_TEXTURE_2D);
    } else {
        std::cout << "Failed to load texture " << texture_file_path << std::endl;
    }
    stbi_image_free(img);

    return texture;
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

struct Building {
	glm::vec3 position;		// Position of the box 
	glm::vec3 scale;		// Size of the box in each axis
	
	GLfloat vertex_buffer_data[72] = {	// Vertex definition for a canonical box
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

	GLuint index_buffer_data[36] = {		// 12 triangle faces of a box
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

    //Define UV buffer data
    GLfloat uv_buffer_data[48] = { 
        // Front 
        0.0f, 1.0f, 
        1.0f, 1.0f, 
        1.0f, 0.0f,  
        0.0f, 0.0f, 
 
        // Back 
        0.0f, 1.0f, 
        1.0f, 1.0f, 
		1.0f, 0.0f,  
        0.0f, 0.0f, 
 
        // Left 
        0.0f, 1.0f, 
        1.0f, 1.0f, 
        1.0f, 0.0f,  
        0.0f, 0.0f, 
 
        // Right 
        0.0f, 1.0f, 
        1.0f, 1.0f, 
        1.0f, 0.0f,  
        0.0f, 0.0f, 
 
        // Top - we do not want texture the top 
        0.0f, 0.0f, 
        0.0f, 0.0f, 
        0.0f, 0.0f, 
        0.0f, 0.0f, 
 
        // Bottom - we do not want texture the bottom 
        0.0f, 0.0f, 
        0.0f, 0.0f, 
        0.0f, 0.0f, 
        0.0f, 0.0f, 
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
	bool skybox = false;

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
		skybox = true;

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

		const std::string vertexShader = assetPath("shader/box.vert");
		const std::string fragmentShader = assetPath("shader/box.frag");
		programID = LoadShadersFromFile(vertexShader.c_str(), fragmentShader.c_str());
		mvpMatrixID = glGetUniformLocation(programID, "MVP");
		textureID = LoadTextureSkybox(texture_file_path);
		textureSamplerID = glGetUniformLocation(programID, "textureSampler");
	}

	void initialize(glm::vec3 position, glm::vec3 scale, const char *texture_file_path) {
		// Define scale of the building geometry
		this->position = position;
		this->scale = scale;


		//TEMP
		for (int i = 0; i < 72; ++i) color_buffer_data[i] = 1.0f;

		// Scale UVs according to each building's dimensions.
		for (int vertex = 0; vertex < 16; ++vertex) {
			int face = vertex / 4;
			float horizontal_scale = (face == 2 || face == 3) ? scale.z : scale.x;
			uv_buffer_data[2 * vertex] *= horizontal_scale / 16.0f;
			uv_buffer_data[2 * vertex + 1] *= scale.y / horizontal_scale;
		}

		// Create a vertex array object
		glGenVertexArrays(1, &vertexArrayID);
		glBindVertexArray(vertexArrayID);

		// Create a vertex buffer object to store the vertex data		
		glGenBuffers(1, &vertexBufferID);
		glBindBuffer(GL_ARRAY_BUFFER, vertexBufferID);
		glBufferData(GL_ARRAY_BUFFER, sizeof(vertex_buffer_data), vertex_buffer_data, GL_STATIC_DRAW);

		// Create a vertex buffer object to store the color data
        // TODO: 
		glGenBuffers(1, &colorBufferID);
		glBindBuffer(GL_ARRAY_BUFFER, colorBufferID);
		glBufferData(GL_ARRAY_BUFFER, sizeof(color_buffer_data), color_buffer_data, GL_STATIC_DRAW);

		// Create a vertex buffer object to store the UV data 
        glGenBuffers(1, &uvBufferID); 
        glBindBuffer(GL_ARRAY_BUFFER, uvBufferID); 
        glBufferData(GL_ARRAY_BUFFER, sizeof(uv_buffer_data), uv_buffer_data, GL_STATIC_DRAW); 

		// Create an index buffer object to store the index data that defines triangle faces
		glGenBuffers(1, &indexBufferID);
		glBindBuffer(GL_ELEMENT_ARRAY_BUFFER, indexBufferID);
		glBufferData(GL_ELEMENT_ARRAY_BUFFER, sizeof(index_buffer_data), index_buffer_data, GL_STATIC_DRAW);

		// Create and compile our GLSL program from the shaders
		const std::string vertexShader = assetPath("shader/box.vert");
		const std::string fragmentShader = assetPath("shader/box.frag");
		programID = LoadShadersFromFile(vertexShader.c_str(), fragmentShader.c_str());
		if (programID == 0)
		{
			std::cerr << "Failed to load shaders." << std::endl;
		}

		// Get a handle for our "MVP" uniform
		mvpMatrixID = glGetUniformLocation(programID, "MVP");

        // Load a texture 
		textureID = LoadTextureTileBox(texture_file_path); 

        // Get a handle for our "textureSampler" uniform 
		textureSamplerID  = glGetUniformLocation(programID,"textureSampler"); 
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
        // Scale the box along each axis to make it look like a building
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

		// Draw the box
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
		bool hasTexture = false;
	};

	std::vector<Primitive> primitives;
	std::vector<GLuint> buffers;
	std::vector<GLuint> vertexArrays;
	std::vector<GLuint> textures;
	std::vector<GLuint> texturesByImage;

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

	void cleanup() {
		if (!vertexArrays.empty())
			glDeleteVertexArrays(static_cast<GLsizei>(vertexArrays.size()),
				vertexArrays.data());
		if (!buffers.empty())
			glDeleteBuffers(static_cast<GLsizei>(buffers.size()), buffers.data());
		if (!textures.empty())
			glDeleteTextures(static_cast<GLsizei>(textures.size()), textures.data());
		primitives.clear();
		vertexArrays.clear();
		buffers.clear();
		textures.clear();
		texturesByImage.clear();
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
	GLint diffuseMapID = -1;
	GLint normalMapID = -1;
	GLint roughnessMapID = -1;
	GLint displacementMapID = -1;
	GLint skyboxMapID = -1;
	GLint textureTileSizeID = -1;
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
		diffuseMapID = glGetUniformLocation(programID, "diffuseMap");
		normalMapID = glGetUniformLocation(programID, "normalMap");
		roughnessMapID = glGetUniformLocation(programID, "roughnessMap");
		displacementMapID = glGetUniformLocation(programID, "displacementMap");
		skyboxMapID = glGetUniformLocation(programID, "skyboxMap");
		textureTileSizeID = glGetUniformLocation(programID, "textureTileSize");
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

	void render(const glm::mat4& viewProjection, const glm::vec3& camera) const {
		const float left = (camera.x - radius) / textureTileSize;
		const float right = (camera.x + radius) / textureTileSize;
		const float nearV = (camera.z - radius) / textureTileSize;
		const float farV = (camera.z + radius) / textureTileSize;
		const GLfloat uvs[] = {
			left, nearV,
			right, nearV,
			right, farV,
			left, farV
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
		glUniform3fv(cameraPositionID, 1, &camera[0]);
		glUniform1i(diffuseMapID, 0);
		glUniform1i(normalMapID, 1);
		glUniform1i(roughnessMapID, 2);
		glUniform1i(displacementMapID, 3);
		glUniform1i(skyboxMapID, 4);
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

	// Background
	glClearColor(0.2f, 0.2f, 0.25f, 0.0f);

	glEnable(GL_DEPTH_TEST);
	glEnable(GL_CULL_FACE);

	Building skybox;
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

	glm::mat4 projectionMatrix = glm::perspective(
		glm::radians(45.0f), 1024.0f / 768.0f, 0.1f, 50000.0f);
	double previousTime = glfwGetTime();
	double fpsElapsed = 0.0;
	unsigned long frames = 0;

	while (!glfwWindowShouldClose(window)) {
		const double currentTime = glfwGetTime();
		const float deltaTime = static_cast<float>(currentTime - previousTime);
		previousTime = currentTime;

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

		const glm::mat4 viewMatrix = glm::lookAt(
			cameraPosition, cameraPosition + cameraFront, worldUp);
		const glm::mat4 viewProjection = projectionMatrix * viewMatrix;

		glClear(GL_COLOR_BUFFER_BIT | GL_DEPTH_BUFFER_BIT);
		skybox.position = cameraPosition;
		glDepthMask(GL_FALSE);
		glDisable(GL_CULL_FACE);
		skybox.render(viewProjection);
		glEnable(GL_CULL_FACE);
		glDepthMask(GL_TRUE);
		ground.render(viewProjection, cameraPosition);

		++frames;
		fpsElapsed += deltaTime;
		if (fpsElapsed >= 1.0) {
			std::ostringstream title;
			title << "Lab 2 | FPS: " << std::fixed << std::setprecision(1)
				<< frames / fpsElapsed;
			glfwSetWindowTitle(window, title.str().c_str());
			frames = 0;
			fpsElapsed = 0.0;
		}

		glfwSwapBuffers(window);
		glfwPollEvents();
	}

	ground.cleanup();
	skybox.cleanup();

	// Close OpenGL window and terminate GLFW
	glfwTerminate();

	return 0;
}

// Is called whenever a key is pressed/released via GLFW
void key_callback(GLFWwindow *window, int key, int scancode, int action, int mode)
{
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
