#ifndef CGPROJECT_ANIMATED_CHARACTER_H
#define CGPROJECT_ANIMATED_CHARACTER_H

#include <glad/gl.h>
#include <glm/glm.hpp>
#include <glm/gtc/matrix_transform.hpp>
#include <glm/gtc/type_ptr.hpp>
#include <glm/gtc/quaternion.hpp>
#ifndef TINY_GLTF_H_
#include <tiny_gltf.h>
#endif
#include <render/shader.h>

#include <algorithm>
#include <array>
#include <cassert>
#include <cmath>
#include <cstdint>
#include <cstring>
#include <iostream>
#include <map>
#include <string>
#include <utility>
#include <vector>

#ifndef BUFFER_OFFSET
#define BUFFER_OFFSET(i) ((char *)NULL + (i))
#endif

struct SoftwareRayTriangle {
	glm::vec3 vertices[3];
	glm::vec3 baseColor;
};

struct AnimatedCharacter {
	static const size_t maxJointCount = 52;

	// Shader variable IDs
	GLuint mvpMatrixID;
	GLuint modelMatrixID;
	GLuint jointMatricesID;
	GLuint depthProgramID = 0;
	GLint depthMvpMatrixID = -1;
	GLint depthJointMatricesID = -1;
	GLuint lightPositionID;
	GLuint lightIntensityID;
	GLuint baseColorTextureID = 0;
	GLint baseColorTextureLocationID = -1;
	GLint hasBaseColorTextureID = -1;
	GLint baseColorFactorID = -1;
	GLint nearLightSpaceMatrixID = -1;
	GLint farLightSpaceMatrixID = -1;
	GLint nearShadowMapID = -1;
	GLint farShadowMapID = -1;
	GLint cameraPositionID = -1;
	GLint cameraForwardID = -1;
	GLint hasShadowMapsID = -1;
	GLuint programID = 0;
	glm::vec4 baseColorFactor = glm::vec4(1.0f);
	glm::vec3 rayBaseColor = glm::vec3(1.0f);
	size_t animationIndex = 0;

	tinygltf::Model model;

	// Each VAO corresponds to each mesh primitive in the GLTF model
	struct PrimitiveObject {
		GLuint vao;
		std::map<int, GLuint> vbos;
	};
	std::vector<PrimitiveObject> primitiveObjects;

	// Skinning 
	struct SkinObject {
		// Transforms the geometry into the space of the respective joint
		std::vector<glm::mat4> inverseBindMatrices;  

		// Transforms the geometry following the movement of the joints
		std::vector<glm::mat4> globalJointTransforms;

		// Combined transforms
		std::vector<glm::mat4> jointMatrices;
	};
	std::vector<SkinObject> skinObjects;

	// Animation 
	struct SamplerObject {
		std::vector<float> input;
		std::vector<glm::vec4> output;
		std::string interpolation;
	};
	struct ChannelObject {
		int sampler;
		std::string targetPath;
		int targetNode;
	}; 
	struct AnimationObject {
		std::vector<SamplerObject> samplers;	// Animation data
	};
	AnimationObject animationObject;

	glm::mat4 getNodeTransform(const tinygltf::Node& node) {
		glm::mat4 transform(1.0f); 

		if (node.matrix.size() == 16) {
			transform = glm::make_mat4(node.matrix.data());
		} else {
			if (node.translation.size() == 3) {
				transform = glm::translate(transform, glm::vec3(node.translation[0], node.translation[1], node.translation[2]));
			}
			if (node.rotation.size() == 4) {
				glm::quat q(node.rotation[3], node.rotation[0], node.rotation[1], node.rotation[2]);
				transform *= glm::mat4_cast(q);
			}
			if (node.scale.size() == 3) {
				transform = glm::scale(transform, glm::vec3(node.scale[0], node.scale[1], node.scale[2]));
			}
		}
		return transform;
	}

	void computeLocalNodeTransform(const tinygltf::Model& model, 
		int nodeIndex, 
		std::vector<glm::mat4> &localTransforms)
	{
		localTransforms[nodeIndex] = getNodeTransform(model.nodes[nodeIndex]);
		for (int childIndex : model.nodes[nodeIndex].children)
			computeLocalNodeTransform(model, childIndex, localTransforms);
	}

	void computeGlobalNodeTransform(const tinygltf::Model& model, 
		const std::vector<glm::mat4> &localTransforms,
		int nodeIndex, const glm::mat4& parentTransform, 
		std::vector<glm::mat4> &globalTransforms)
	{
		globalTransforms[nodeIndex] = parentTransform * localTransforms[nodeIndex];
		for (int childIndex : model.nodes[nodeIndex].children)
			computeGlobalNodeTransform(model, localTransforms, childIndex,
				globalTransforms[nodeIndex], globalTransforms);
	}

	void computeSceneGlobalNodeTransforms(const tinygltf::Model& model,
		const std::vector<glm::mat4>& localTransforms,
		std::vector<glm::mat4>& globalTransforms) {
		if (model.defaultScene < 0 ||
			model.defaultScene >= static_cast<int>(model.scenes.size()))
			return;

		for (int rootNode : model.scenes[model.defaultScene].nodes) {
			computeGlobalNodeTransform(model, localTransforms, rootNode,
				glm::mat4(1.0f), globalTransforms);
		}
	}

	std::vector<SkinObject> prepareSkinning(const tinygltf::Model &model) {
		std::vector<SkinObject> skinObjects;

		// In our Blender exporter, the default number of joints that may influence a vertex is set to 4, just for convenient implementation in shaders.

		for (size_t i = 0; i < model.skins.size(); i++) {
			SkinObject skinObject;

			const tinygltf::Skin &skin = model.skins[i];
			if (skin.joints.size() > maxJointCount) {
				std::cerr << "Character skin exceeds the shader joint limit."
					<< std::endl;
				return {};
			}

			// Read inverseBindMatrices
			const tinygltf::Accessor &accessor = model.accessors[skin.inverseBindMatrices];
			assert(accessor.type == TINYGLTF_TYPE_MAT4);
			const tinygltf::BufferView &bufferView = model.bufferViews[accessor.bufferView];
			const tinygltf::Buffer &buffer = model.buffers[bufferView.buffer];
			const float *ptr = reinterpret_cast<const float *>(
            	buffer.data.data() + accessor.byteOffset + bufferView.byteOffset);
			
			skinObject.inverseBindMatrices.resize(accessor.count);
			for (size_t j = 0; j < accessor.count; j++) {
				float m[16];
				memcpy(m, ptr + j * 16, 16 * sizeof(float));
				skinObject.inverseBindMatrices[j] = glm::make_mat4(m);
			}

			assert(skin.joints.size() == accessor.count);

			skinObject.globalJointTransforms.resize(skin.joints.size());
			skinObject.jointMatrices.resize(skin.joints.size());
			std::vector<glm::mat4> localTransforms(model.nodes.size());
			std::vector<glm::mat4> globalTransforms(model.nodes.size());
			for (size_t nodeIndex = 0; nodeIndex < model.nodes.size(); ++nodeIndex)
				localTransforms[nodeIndex] = getNodeTransform(model.nodes[nodeIndex]);
			computeSceneGlobalNodeTransforms(model, localTransforms,
				globalTransforms);

			for (size_t j = 0; j < skin.joints.size(); ++j) {
				int jointNodeIndex = skin.joints[j];
				skinObject.globalJointTransforms[j] = globalTransforms[jointNodeIndex];
				skinObject.jointMatrices[j] =
					globalTransforms[jointNodeIndex] * skinObject.inverseBindMatrices[j];
			}

			skinObjects.push_back(skinObject);
		}
		return skinObjects;
	}

	int findKeyframeIndex(const std::vector<float>& times, float animationTime) 
	{
		int left = 0;
		int right = times.size() - 1;

		while (left <= right) {
			int mid = (left + right) / 2;

			if (mid + 1 < times.size() && times[mid] <= animationTime && animationTime < times[mid + 1]) {
				return mid;
			}
			else if (times[mid] > animationTime) {
				right = mid - 1;
			}
			else { // animationTime >= times[mid + 1]
				left = mid + 1;
			}
		}

		// Target not found
		return times.size() - 2;
	}

	bool readAnimationComponent(int componentType, bool normalized,
		const unsigned char* data, float& value) const {
		switch (componentType) {
		case TINYGLTF_COMPONENT_TYPE_FLOAT:
			std::memcpy(&value, data, sizeof(float));
			return true;
		case TINYGLTF_COMPONENT_TYPE_BYTE: {
			int8_t component;
			std::memcpy(&component, data, sizeof(component));
			value = normalized
				? std::max(static_cast<float>(component) / 127.0f, -1.0f)
				: static_cast<float>(component);
			return true;
		}
		case TINYGLTF_COMPONENT_TYPE_UNSIGNED_BYTE: {
			uint8_t component;
			std::memcpy(&component, data, sizeof(component));
			value = normalized
				? static_cast<float>(component) / 255.0f
				: static_cast<float>(component);
			return true;
		}
		case TINYGLTF_COMPONENT_TYPE_SHORT: {
			int16_t component;
			std::memcpy(&component, data, sizeof(component));
			value = normalized
				? std::max(static_cast<float>(component) / 32767.0f, -1.0f)
				: static_cast<float>(component);
			return true;
		}
		case TINYGLTF_COMPONENT_TYPE_UNSIGNED_SHORT: {
			uint16_t component;
			std::memcpy(&component, data, sizeof(component));
			value = normalized
				? static_cast<float>(component) / 65535.0f
				: static_cast<float>(component);
			return true;
		}
		case TINYGLTF_COMPONENT_TYPE_UNSIGNED_INT: {
			uint32_t component;
			std::memcpy(&component, data, sizeof(component));
			value = normalized
				? static_cast<float>(
					static_cast<double>(component) / 4294967295.0)
				: static_cast<float>(component);
			return true;
		}
		default:
			return false;
		}
	}

	AnimationObject prepareAnimation(const tinygltf::Model& model,
		size_t selectedAnimationIndex) {
		AnimationObject animationObject;
		const tinygltf::Animation& animation =
			model.animations[selectedAnimationIndex];
		for (const tinygltf::AnimationSampler& sampler : animation.samplers) {
			SamplerObject samplerObject;
			samplerObject.interpolation = sampler.interpolation.empty()
				? "LINEAR" : sampler.interpolation;
			const tinygltf::Accessor& inputAccessor =
				model.accessors[sampler.input];
			const tinygltf::BufferView& inputBufferView =
				model.bufferViews[inputAccessor.bufferView];
			const tinygltf::Buffer& inputBuffer =
				model.buffers[inputBufferView.buffer];

			if (inputAccessor.componentType != TINYGLTF_COMPONENT_TYPE_FLOAT ||
				inputAccessor.type != TINYGLTF_TYPE_SCALAR) {
				std::cerr << "Unsupported animation time accessor." << std::endl;
				return {};
			}
			if (samplerObject.interpolation != "LINEAR" &&
				samplerObject.interpolation != "STEP") {
				std::cerr << "Unsupported animation interpolation: "
					<< samplerObject.interpolation << std::endl;
				return {};
			}

			samplerObject.input.resize(inputAccessor.count);
			const unsigned char* input = inputBuffer.data.data() +
				inputBufferView.byteOffset + inputAccessor.byteOffset;
			const int stride = inputAccessor.ByteStride(inputBufferView);
			for (size_t i = 0; i < inputAccessor.count; ++i)
				std::memcpy(&samplerObject.input[i], input + i * stride,
					sizeof(float));

			const tinygltf::Accessor& outputAccessor =
				model.accessors[sampler.output];
			const tinygltf::BufferView& outputBufferView =
				model.bufferViews[outputAccessor.bufferView];
			const tinygltf::Buffer& outputBuffer =
				model.buffers[outputBufferView.buffer];
			const size_t componentCount =
				outputAccessor.type == TINYGLTF_TYPE_VEC3 ? 3 :
				outputAccessor.type == TINYGLTF_TYPE_VEC4 ? 4 : 0;
			size_t componentSize = 0;
			switch (outputAccessor.componentType) {
			case TINYGLTF_COMPONENT_TYPE_BYTE:
			case TINYGLTF_COMPONENT_TYPE_UNSIGNED_BYTE:
				componentSize = sizeof(uint8_t);
				break;
			case TINYGLTF_COMPONENT_TYPE_SHORT:
			case TINYGLTF_COMPONENT_TYPE_UNSIGNED_SHORT:
				componentSize = sizeof(uint16_t);
				break;
			case TINYGLTF_COMPONENT_TYPE_UNSIGNED_INT:
				componentSize = sizeof(uint32_t);
				break;
			case TINYGLTF_COMPONENT_TYPE_FLOAT:
				componentSize = sizeof(float);
				break;
			default:
				break;
			}
			const int outputStride = outputAccessor.ByteStride(outputBufferView);
			if (componentCount == 0 || componentSize == 0 ||
				outputStride < 0 ||
				static_cast<size_t>(outputStride) <
					componentCount * componentSize ||
				outputAccessor.count != inputAccessor.count) {
				std::cerr << "Unsupported animation output accessor."
					<< std::endl;
				return {};
			}

			samplerObject.output.resize(outputAccessor.count,
				glm::vec4(0.0f));
			const unsigned char* output = outputBuffer.data.data() +
				outputBufferView.byteOffset + outputAccessor.byteOffset;
			for (size_t i = 0; i < outputAccessor.count; ++i) {
				for (size_t component = 0;
					component < componentCount; ++component) {
					if (!readAnimationComponent(outputAccessor.componentType,
						outputAccessor.normalized,
						output + i * outputStride + component * componentSize,
						samplerObject.output[i][component])) {
						std::cerr << "Unsupported animation output component."
							<< std::endl;
						return {};
					}
				}
			}

			animationObject.samplers.push_back(std::move(samplerObject));
		}
		return animationObject;
	}

	void updateAnimation(
		const tinygltf::Model &model, 
		const tinygltf::Animation &anim, 
		const AnimationObject &animationObject, 
		float time,
		std::vector<glm::mat4> &nodeTransforms) 
	{
		std::vector<glm::vec3> translations(model.nodes.size());
		std::vector<glm::quat> rotations(model.nodes.size());
		std::vector<glm::vec3> scales(model.nodes.size(), glm::vec3(1.0f));
		std::vector<bool> animated(model.nodes.size(), false);

		for (size_t i = 0; i < model.nodes.size(); ++i) {
			const tinygltf::Node &node = model.nodes[i];
			if (node.translation.size() == 3)
				translations[i] = glm::vec3(node.translation[0], node.translation[1], node.translation[2]);
			if (node.rotation.size() == 4)
				rotations[i] = glm::normalize(glm::quat(node.rotation[3], node.rotation[0],
					node.rotation[1], node.rotation[2]));
			if (node.scale.size() == 3)
				scales[i] = glm::vec3(node.scale[0], node.scale[1], node.scale[2]);
		}

		for (const auto &channel : anim.channels) {
			int targetNodeIndex = channel.target_node;
			const SamplerObject& samplerObject =
				animationObject.samplers[channel.sampler];
			const std::vector<float>& times = samplerObject.input;
			if (times.size() < 2 || samplerObject.output.size() != times.size())
				continue;
			const float duration = times.back() - times.front();
			if (duration <= 0.0f)
				continue;
			float animationTime = times.front() + fmod(time, duration);
			int keyframeIndex = findKeyframeIndex(times, animationTime);
			int nextKeyframeIndex = (keyframeIndex + 1 < (int)times.size()) ? keyframeIndex + 1 : keyframeIndex;

			const float amount = samplerObject.interpolation == "STEP" ||
				times[nextKeyframeIndex] == times[keyframeIndex] ? 0.0f :
				(animationTime - times[keyframeIndex]) / (times[nextKeyframeIndex] - times[keyframeIndex]);
			const glm::vec4& output0 =
				samplerObject.output[keyframeIndex];
			const glm::vec4& output1 =
				samplerObject.output[nextKeyframeIndex];

			if (channel.target_path == "translation") {
				const glm::vec3 translation0(output0);
				const glm::vec3 translation1(output1);
				translations[targetNodeIndex] = glm::mix(translation0, translation1, amount);
			} else if (channel.target_path == "rotation") {
				const glm::quat rotation0(output0.w, output0.x,
					output0.y, output0.z);
				const glm::quat rotation1(output1.w, output1.x,
					output1.y, output1.z);
				rotations[targetNodeIndex] = glm::normalize(glm::slerp(
					glm::normalize(rotation0), glm::normalize(rotation1), amount));
			} else if (channel.target_path == "scale") {
				const glm::vec3 scale0(output0);
				const glm::vec3 scale1(output1);
				scales[targetNodeIndex] = glm::mix(scale0, scale1, amount);
			}
			animated[targetNodeIndex] = true;
		}

		for (size_t i = 0; i < model.nodes.size(); ++i) {
			if (!animated[i]) continue;
			glm::mat4 transform = glm::translate(glm::mat4(1.0f), translations[i]);
			transform *= glm::mat4_cast(rotations[i]);
			transform = glm::scale(transform, scales[i]);
			nodeTransforms[i] = transform;
		}
	}

	void updateSkinning(const std::vector<glm::mat4> &nodeTransforms) {
		for (size_t skinIndex = 0; skinIndex < skinObjects.size(); ++skinIndex) {
			SkinObject &skinObject = skinObjects[skinIndex];
			const tinygltf::Skin &skin = model.skins[skinIndex];
			std::vector<glm::mat4> globalTransforms(model.nodes.size());
			computeSceneGlobalNodeTransforms(model, nodeTransforms,
				globalTransforms);

			for (size_t j = 0; j < skin.joints.size(); ++j) {
				int jointNodeIndex = skin.joints[j];
				skinObject.globalJointTransforms[j] = globalTransforms[jointNodeIndex];
				skinObject.jointMatrices[j] =
					globalTransforms[jointNodeIndex] * skinObject.inverseBindMatrices[j];
			}
		}
	}

	void update(float time) {
		if (animationIndex >= model.animations.size() ||
			animationObject.samplers.empty())
			return;

		std::vector<glm::mat4> nodeTransforms(model.nodes.size());
		for (size_t i = 0; i < model.nodes.size(); ++i)
			nodeTransforms[i] = getNodeTransform(model.nodes[i]);

		updateAnimation(model, model.animations[animationIndex], animationObject,
			time, nodeTransforms);
		updateSkinning(nodeTransforms);
	}

	bool loadModel(tinygltf::Model& model, const char* filename) {
		tinygltf::TinyGLTF loader;
		std::string err;
		std::string warn;

		const std::string path(filename);
		const bool isBinary = path.size() >= 4 &&
			path.compare(path.size() - 4, 4, ".glb") == 0;
		const bool res = isBinary
			? loader.LoadBinaryFromFile(&model, &err, &warn, filename)
			: loader.LoadASCIIFromFile(&model, &err, &warn, filename);
		if (!warn.empty()) {
			std::cout << "WARN: " << warn << std::endl;
		}

		if (!err.empty()) {
			std::cout << "ERR: " << err << std::endl;
		}

		if (!res)
			std::cout << "Failed to load glTF: " << filename << std::endl;
		else
			std::cout << "Loaded glTF: " << filename << std::endl;

		return res;
	}

	bool loadBaseColorTexture() {
		int materialIndex = -1;
		for (const tinygltf::Mesh& mesh : model.meshes) {
			for (const tinygltf::Primitive& primitive : mesh.primitives) {
				if (primitive.material >= 0) {
					materialIndex = primitive.material;
					break;
				}
			}
			if (materialIndex >= 0)
				break;
		}
		if (materialIndex < 0)
			return true;
		if (materialIndex >= static_cast<int>(model.materials.size())) {
			std::cerr << "Character references an invalid material." << std::endl;
			return false;
		}

		const tinygltf::PbrMetallicRoughness& pbr =
			model.materials[materialIndex].pbrMetallicRoughness;
		if (pbr.baseColorFactor.size() == 4) {
			baseColorFactor = glm::vec4(
				static_cast<float>(pbr.baseColorFactor[0]),
				static_cast<float>(pbr.baseColorFactor[1]),
				static_cast<float>(pbr.baseColorFactor[2]),
				static_cast<float>(pbr.baseColorFactor[3]));
		}
		rayBaseColor = glm::vec3(baseColorFactor);
		const int textureIndex = pbr.baseColorTexture.index;
		if (textureIndex < 0)
			return true;
		if (textureIndex >= static_cast<int>(model.textures.size())) {
			std::cerr << "Character references an invalid base-color texture."
				<< std::endl;
			return false;
		}

		const int imageIndex = model.textures[textureIndex].source;
		if (imageIndex < 0 || imageIndex >= static_cast<int>(model.images.size())) {
			std::cerr << "Character references an invalid base-color image."
				<< std::endl;
			return false;
		}
		const tinygltf::Image& image = model.images[imageIndex];
		if (image.pixel_type != TINYGLTF_COMPONENT_TYPE_UNSIGNED_BYTE ||
			image.width <= 0 || image.height <= 0 ||
			(image.component != 1 && image.component != 2 &&
			 image.component != 3 && image.component != 4)) {
			std::cerr << "Unsupported character base-color image format."
				<< std::endl;
			return false;
		}
		glm::vec3 textureAverage(0.0f);
		const size_t pixelCount =
			static_cast<size_t>(image.width) * image.height;
		for (size_t pixel = 0; pixel < pixelCount; ++pixel) {
			const size_t offset =
				pixel * static_cast<size_t>(image.component);
			const float red = image.image[offset] / 255.0f;
			const float green = image.component >= 3
				? image.image[offset + 1] / 255.0f : red;
			const float blue = image.component >= 3
				? image.image[offset + 2] / 255.0f : red;
			textureAverage += glm::vec3(std::pow(red, 2.2f),
				std::pow(green, 2.2f), std::pow(blue, 2.2f));
		}
		rayBaseColor = glm::vec3(baseColorFactor) *
			(textureAverage / static_cast<float>(pixelCount));

		const GLenum formats[] = { GL_RED, GL_RG, GL_RGB, GL_RGBA };
		const GLint internalFormats[] = {
			GL_R8, GL_RG8, GL_SRGB8, GL_SRGB8_ALPHA8
		};
		const GLenum format = formats[image.component - 1];
		const GLint internalFormat = internalFormats[image.component - 1];
		glGenTextures(1, &baseColorTextureID);
		glBindTexture(GL_TEXTURE_2D, baseColorTextureID);
		glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_REPEAT);
		glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_REPEAT);
		glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER,
			GL_LINEAR_MIPMAP_LINEAR);
		glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
		glTexImage2D(GL_TEXTURE_2D, 0, internalFormat, image.width,
			image.height, 0, format, GL_UNSIGNED_BYTE, image.image.data());
		glGenerateMipmap(GL_TEXTURE_2D);
		return true;
	}

	bool initialize(const std::string& modelPath,
		const std::string& animationName = "") {
		const std::string assetDir = CGPROJECT_ASSET_DIR;
		if (!loadModel(model, modelPath.c_str())) {
			return false;
		}

		animationIndex = model.animations.size();
		if (!animationName.empty()) {
			for (size_t i = 0; i < model.animations.size(); ++i) {
				if (model.animations[i].name == animationName) {
					animationIndex = i;
					break;
				}
			}
			if (animationIndex >= model.animations.size()) {
				std::cerr << "Character animation not found: "
					<< animationName << std::endl;
				return false;
			}
		}

		skinObjects = prepareSkinning(model);
		if (!model.skins.empty() && skinObjects.size() != model.skins.size())
			return false;
		if (animationIndex < model.animations.size()) {
			animationObject = prepareAnimation(model, animationIndex);
			if (animationObject.samplers.empty()) {
				std::cerr << "Character animation has no usable samplers."
					<< std::endl;
				return false;
			}
		}
		if (!loadBaseColorTexture())
			return false;

		// Prepare buffers for rendering 
		primitiveObjects = bindModel(model);

		const std::string depthVertexShader =
			assetDir + "/shader/character_depth.vert";
		const std::string depthFragmentShader =
			assetDir + "/shader/shadow_depth.frag";
		depthProgramID = LoadShadersFromFile(
			depthVertexShader.c_str(), depthFragmentShader.c_str());
		if (depthProgramID == 0) {
			std::cerr << "Failed to load character shadow shaders."
				<< std::endl;
			return false;
		}
		depthMvpMatrixID = glGetUniformLocation(depthProgramID, "MVP");
		depthJointMatricesID =
			glGetUniformLocation(depthProgramID, "jointMatrices");

		// Create and compile our GLSL program from the shaders
		programID = LoadShadersFromFile(
			(assetDir + "/shader/bot.vert").c_str(),
			(assetDir + "/shader/bot.frag").c_str());
		if (programID == 0)
		{
			std::cerr << "Failed to load shaders." << std::endl;
			return false;
		}

		// Get a handle for GLSL variables
		mvpMatrixID = glGetUniformLocation(programID, "MVP");
		modelMatrixID = glGetUniformLocation(programID, "Model");
		jointMatricesID = glGetUniformLocation(programID, "jointMatrices");
		lightPositionID = glGetUniformLocation(programID, "lightPosition");
		lightIntensityID = glGetUniformLocation(programID, "lightIntensity");
		baseColorTextureLocationID =
			glGetUniformLocation(programID, "baseColorTexture");
		hasBaseColorTextureID =
			glGetUniformLocation(programID, "hasBaseColorTexture");
		baseColorFactorID =
			glGetUniformLocation(programID, "baseColorFactor");
		nearLightSpaceMatrixID =
			glGetUniformLocation(programID, "nearLightSpaceMatrix");
		farLightSpaceMatrixID =
			glGetUniformLocation(programID, "farLightSpaceMatrix");
		nearShadowMapID = glGetUniformLocation(programID, "nearShadowMap");
		farShadowMapID = glGetUniformLocation(programID, "farShadowMap");
		cameraPositionID = glGetUniformLocation(programID, "cameraPosition");
		cameraForwardID = glGetUniformLocation(programID, "cameraForward");
		hasShadowMapsID = glGetUniformLocation(programID, "hasShadowMaps");
		glUseProgram(programID);
		glUniform1i(baseColorTextureLocationID, 0);
		glUniform1i(nearShadowMapID, 5);
		glUniform1i(farShadowMapID, 6);
		glUniform1i(hasShadowMapsID, 1);
		return true;
	}

	void bindMesh(std::vector<PrimitiveObject> &primitiveObjects,
				tinygltf::Model &model, tinygltf::Mesh &mesh) {

		std::map<int, GLuint> vbos;
		for (size_t i = 0; i < model.bufferViews.size(); ++i) {
			const tinygltf::BufferView &bufferView = model.bufferViews[i];

			int target = bufferView.target;
			
			if (bufferView.target == 0) { 
				// The bufferView with target == 0 in our model refers to 
				// the skinning weights, for 25 joints, each 4x4 matrix (16 floats), totaling to 400 floats or 1600 bytes. 
				// So it is considered safe to skip the warning.
				//std::cout << "WARN: bufferView.target is zero" << std::endl;
				continue;
			}

			const tinygltf::Buffer &buffer = model.buffers[bufferView.buffer];
			GLuint vbo;
			glGenBuffers(1, &vbo);
			glBindBuffer(target, vbo);
			glBufferData(target, bufferView.byteLength,
						&buffer.data.at(0) + bufferView.byteOffset, GL_STATIC_DRAW);
			
			vbos[i] = vbo;
		}

		// Each mesh can contain several primitives (or parts), each we need to 
		// bind to an OpenGL vertex array object
		for (size_t i = 0; i < mesh.primitives.size(); ++i) {

			tinygltf::Primitive primitive = mesh.primitives[i];
			tinygltf::Accessor indexAccessor = model.accessors[primitive.indices];

			GLuint vao;
			glGenVertexArrays(1, &vao);
			glBindVertexArray(vao);

			for (auto &attrib : primitive.attributes) {
				tinygltf::Accessor accessor = model.accessors[attrib.second];
				int byteStride =
					accessor.ByteStride(model.bufferViews[accessor.bufferView]);
				glBindBuffer(GL_ARRAY_BUFFER, vbos[accessor.bufferView]);

				int size = 1;
				if (accessor.type != TINYGLTF_TYPE_SCALAR) {
					size = accessor.type;
				}

				int vaa = -1;
				if (attrib.first.compare("POSITION") == 0) vaa = 0;
				if (attrib.first.compare("NORMAL") == 0) vaa = 1;
				if (attrib.first.compare("TEXCOORD_0") == 0) vaa = 2;
				if (attrib.first.compare("JOINTS_0") == 0) vaa = 3;
				if (attrib.first.compare("WEIGHTS_0") == 0) vaa = 4;
				if (vaa > -1) {
					glEnableVertexAttribArray(vaa);
					if (attrib.first.compare("JOINTS_0") == 0) {
						glVertexAttribIPointer(vaa, size, accessor.componentType,
							byteStride, BUFFER_OFFSET(accessor.byteOffset));
					} else {
						glVertexAttribPointer(vaa, size, accessor.componentType,
							accessor.normalized ? GL_TRUE : GL_FALSE,
							byteStride, BUFFER_OFFSET(accessor.byteOffset));
					}
				} else {
					std::cout << "vaa missing: " << attrib.first << std::endl;
				}
			}

			// Record VAO for later use
			PrimitiveObject primitiveObject;
			primitiveObject.vao = vao;
			primitiveObject.vbos = vbos;
			primitiveObjects.push_back(primitiveObject);

			glBindVertexArray(0);
		}
	}

	void bindModelNodes(std::vector<PrimitiveObject> &primitiveObjects, 
						tinygltf::Model &model,
						tinygltf::Node &node) {
		// Bind buffers for the current mesh at the node
		if ((node.mesh >= 0) && (node.mesh < model.meshes.size())) {
			bindMesh(primitiveObjects, model, model.meshes[node.mesh]);
		}

		// Recursive into children nodes
		for (size_t i = 0; i < node.children.size(); i++) {
			assert((node.children[i] >= 0) && (node.children[i] < model.nodes.size()));
			bindModelNodes(primitiveObjects, model, model.nodes[node.children[i]]);
		}
	}

	std::vector<PrimitiveObject> bindModel(tinygltf::Model &model) {
		std::vector<PrimitiveObject> primitiveObjects;

		const tinygltf::Scene &scene = model.scenes[model.defaultScene];
		for (size_t i = 0; i < scene.nodes.size(); ++i) {
			assert((scene.nodes[i] >= 0) && (scene.nodes[i] < model.nodes.size()));
			bindModelNodes(primitiveObjects, model, model.nodes[scene.nodes[i]]);
		}

		return primitiveObjects;
	}

	void drawMesh(const std::vector<PrimitiveObject> &primitiveObjects,
				tinygltf::Model &model, tinygltf::Mesh &mesh) {
		
		for (size_t i = 0; i < mesh.primitives.size(); ++i) 
		{
			GLuint vao = primitiveObjects[i].vao;
			std::map<int, GLuint> vbos = primitiveObjects[i].vbos;

			glBindVertexArray(vao);

			tinygltf::Primitive primitive = mesh.primitives[i];
			tinygltf::Accessor indexAccessor = model.accessors[primitive.indices];

			glBindBuffer(GL_ELEMENT_ARRAY_BUFFER, vbos.at(indexAccessor.bufferView));

			glDrawElements(primitive.mode, indexAccessor.count,
						indexAccessor.componentType,
						BUFFER_OFFSET(indexAccessor.byteOffset));

			glBindVertexArray(0);
		}
	}

	void drawModelNodes(const std::vector<PrimitiveObject>& primitiveObjects,
						tinygltf::Model &model, tinygltf::Node &node) {
		// Draw the mesh at the node, and recursively do so for children nodes
		if ((node.mesh >= 0) && (node.mesh < model.meshes.size())) {
			drawMesh(primitiveObjects, model, model.meshes[node.mesh]);
		}
		for (size_t i = 0; i < node.children.size(); i++) {
			drawModelNodes(primitiveObjects, model, model.nodes[node.children[i]]);
		}
	}
	void drawModel(const std::vector<PrimitiveObject>& primitiveObjects,
				tinygltf::Model &model) {
		// Draw all nodes
		const tinygltf::Scene &scene = model.scenes[model.defaultScene];
		for (size_t i = 0; i < scene.nodes.size(); ++i) {
			drawModelNodes(primitiveObjects, model, model.nodes[scene.nodes[i]]);
		}
	}

	void renderDepth(const glm::mat4& lightSpaceMatrix,
		const glm::mat4& modelMatrix) {
		glUseProgram(depthProgramID);
		const glm::mat4 mvp = lightSpaceMatrix * modelMatrix;
		glUniformMatrix4fv(depthMvpMatrixID, 1, GL_FALSE, &mvp[0][0]);
		if (!skinObjects.empty()) {
			glUniformMatrix4fv(depthJointMatricesID,
				skinObjects[0].jointMatrices.size(), GL_FALSE,
				glm::value_ptr(skinObjects[0].jointMatrices[0]));
		}
		drawModel(primitiveObjects, model);
	}

	void render(const glm::mat4& cameraMatrix, const glm::mat4& modelMatrix,
		const glm::mat4& nearLightSpaceMatrix,
		const glm::mat4& farLightSpaceMatrix,
		const glm::vec3& cameraPosition,
		const glm::vec3& cameraForward,
		GLuint nearShadowTextureID, GLuint farShadowTextureID,
		const glm::vec3& lightPosition, const glm::vec3& lightIntensity) {
		glUseProgram(programID);
		
		// Set camera
		const glm::mat4 mvp = cameraMatrix * modelMatrix;
		glUniformMatrix4fv(mvpMatrixID, 1, GL_FALSE, &mvp[0][0]);
		glUniformMatrix4fv(modelMatrixID, 1, GL_FALSE, &modelMatrix[0][0]);
		glUniformMatrix4fv(nearLightSpaceMatrixID, 1, GL_FALSE,
			&nearLightSpaceMatrix[0][0]);
		glUniformMatrix4fv(farLightSpaceMatrixID, 1, GL_FALSE,
			&farLightSpaceMatrix[0][0]);
		glUniform3fv(cameraPositionID, 1, &cameraPosition[0]);
		glUniform3fv(cameraForwardID, 1, &cameraForward[0]);
		glUniform4fv(baseColorFactorID, 1, &baseColorFactor[0]);
		glUniform1i(hasBaseColorTextureID,
			baseColorTextureID != 0 ? 1 : 0);
		glUniform1i(baseColorTextureLocationID, 0);
		glActiveTexture(GL_TEXTURE0);
		glBindTexture(GL_TEXTURE_2D, baseColorTextureID);
		glActiveTexture(GL_TEXTURE5);
		glBindTexture(GL_TEXTURE_2D, nearShadowTextureID);
		glActiveTexture(GL_TEXTURE6);
		glBindTexture(GL_TEXTURE_2D, farShadowTextureID);

		if (!skinObjects.empty()) {
			glUniformMatrix4fv(jointMatricesID,
				skinObjects[0].jointMatrices.size(), GL_FALSE,
				glm::value_ptr(skinObjects[0].jointMatrices[0]));
		}

		// Set light data 
		glUniform3fv(lightPositionID, 1, &lightPosition[0]);
		glUniform3fv(lightIntensityID, 1, &lightIntensity[0]);

		glActiveTexture(GL_TEXTURE0);
		// Draw the GLTF model
		drawModel(primitiveObjects, model);
	}

	bool readRayIndex(const tinygltf::Accessor& accessor, size_t index,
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
		if (accessor.componentType == TINYGLTF_COMPONENT_TYPE_UNSIGNED_BYTE)
			value = *data;
		else if (accessor.componentType ==
			TINYGLTF_COMPONENT_TYPE_UNSIGNED_SHORT) {
			uint16_t shortValue;
			std::memcpy(&shortValue, data, sizeof(shortValue));
			value = shortValue;
		} else {
			std::memcpy(&value, data, sizeof(value));
		}
		return true;
	}

	bool readRayAttribute(const tinygltf::Accessor& accessor, size_t index,
		size_t component, float& value) const {
		if (accessor.bufferView < 0 ||
			static_cast<size_t>(accessor.bufferView) >= model.bufferViews.size())
			return false;
		const tinygltf::BufferView& view =
			model.bufferViews[accessor.bufferView];
		if (view.buffer < 0 ||
			static_cast<size_t>(view.buffer) >= model.buffers.size())
			return false;
		const tinygltf::Buffer& buffer = model.buffers[view.buffer];
		const size_t componentCount =
			accessor.type == TINYGLTF_TYPE_VEC4 ? 4 :
			accessor.type == TINYGLTF_TYPE_VEC3 ? 3 :
			accessor.type == TINYGLTF_TYPE_VEC2 ? 2 : 1;
		if (component >= componentCount)
			return false;
		size_t componentSize = 0;
		switch (accessor.componentType) {
		case TINYGLTF_COMPONENT_TYPE_BYTE:
		case TINYGLTF_COMPONENT_TYPE_UNSIGNED_BYTE:
			componentSize = sizeof(uint8_t);
			break;
		case TINYGLTF_COMPONENT_TYPE_SHORT:
		case TINYGLTF_COMPONENT_TYPE_UNSIGNED_SHORT:
			componentSize = sizeof(uint16_t);
			break;
		case TINYGLTF_COMPONENT_TYPE_UNSIGNED_INT:
			componentSize = sizeof(uint32_t);
			break;
		case TINYGLTF_COMPONENT_TYPE_FLOAT:
			componentSize = sizeof(float);
			break;
		default:
			return false;
		}
		const int stride = accessor.ByteStride(view);
		if (stride < 0 || static_cast<size_t>(stride) <
			componentCount * componentSize)
			return false;
		const size_t offset = view.byteOffset + accessor.byteOffset +
			index * static_cast<size_t>(stride) + component * componentSize;
		if (offset + componentSize > buffer.data.size())
			return false;
		return readAnimationComponent(accessor.componentType,
			accessor.normalized, buffer.data.data() + offset, value);
	}

	bool collectRayTriangles(const glm::mat4& modelMatrix,
		std::vector<SoftwareRayTriangle>& triangles) const {
		for (const tinygltf::Mesh& mesh : model.meshes) {
			for (const tinygltf::Primitive& primitive : mesh.primitives) {
				const auto positionIt = primitive.attributes.find("POSITION");
				if (positionIt == primitive.attributes.end() ||
					primitive.indices < 0 ||
					static_cast<size_t>(primitive.indices) >= model.accessors.size() ||
					(primitive.mode >= 0 &&
						primitive.mode != TINYGLTF_MODE_TRIANGLES))
					continue;
				const tinygltf::Accessor& positions =
					model.accessors[positionIt->second];
				const tinygltf::Accessor& indices =
					model.accessors[primitive.indices];
				if (positions.componentType != TINYGLTF_COMPONENT_TYPE_FLOAT ||
					positions.type != TINYGLTF_TYPE_VEC3 ||
					positions.bufferView < 0 ||
					static_cast<size_t>(positions.bufferView) >=
						model.bufferViews.size())
					continue;
				const tinygltf::BufferView& positionView =
					model.bufferViews[positions.bufferView];
				const tinygltf::Buffer& positionBuffer =
					model.buffers[positionView.buffer];
				const int positionStride = positions.ByteStride(positionView);
				if (positionStride < static_cast<int>(sizeof(float) * 3))
					return false;
				const size_t positionStart =
					positionView.byteOffset + positions.byteOffset;
				if (positions.count > 0 &&
					positionStart + (positions.count - 1) *
						static_cast<size_t>(positionStride) +
						sizeof(float) * 3 > positionBuffer.data.size())
					return false;

				const auto jointsIt = primitive.attributes.find("JOINTS_0");
				const auto weightsIt = primitive.attributes.find("WEIGHTS_0");
				if ((jointsIt != primitive.attributes.end() &&
					(jointsIt->second < 0 ||
						static_cast<size_t>(jointsIt->second) >=
							model.accessors.size())) ||
					(weightsIt != primitive.attributes.end() &&
						(weightsIt->second < 0 ||
							static_cast<size_t>(weightsIt->second) >=
								model.accessors.size())))
					return false;
				const tinygltf::Accessor* joints = jointsIt ==
					primitive.attributes.end() ? nullptr :
					&model.accessors[jointsIt->second];
				const tinygltf::Accessor* weights = weightsIt ==
					primitive.attributes.end() ? nullptr :
					&model.accessors[weightsIt->second];
				if ((joints == nullptr) != (weights == nullptr))
					return false;
				if (joints && (joints->type != TINYGLTF_TYPE_VEC4 ||
					weights->type != TINYGLTF_TYPE_VEC4 ||
					joints->count < positions.count ||
					weights->count < positions.count))
					return false;

				std::vector<glm::vec3> vertices(positions.count);
				for (size_t i = 0; i < positions.count; ++i) {
					float values[3];
					std::memcpy(values, positionBuffer.data.data() +
						positionStart + i * static_cast<size_t>(positionStride),
						sizeof(values));
					glm::vec4 position(values[0], values[1], values[2], 1.0f);
					if (joints && weights && !skinObjects.empty()) {
						glm::mat4 skinMatrix(0.0f);
						for (size_t component = 0; component < 4; ++component) {
							float jointValue = 0.0f;
							float weightValue = 0.0f;
							if (!readRayAttribute(
								*joints, i, component, jointValue) ||
								!readRayAttribute(
									*weights, i, component, weightValue))
								return false;
							const size_t jointIndex =
								static_cast<size_t>(jointValue);
							if (jointIndex >= skinObjects[0].jointMatrices.size())
								return false;
							skinMatrix += weightValue *
								skinObjects[0].jointMatrices[jointIndex];
						}
						position = skinMatrix * position;
					}
					vertices[i] = glm::vec3(modelMatrix * position);
				}

				if (indices.count % 3 != 0)
					continue;
				for (size_t i = 0; i < indices.count; i += 3) {
					uint32_t vertexIndices[3];
					if (!readRayIndex(indices, i, vertexIndices[0]) ||
						!readRayIndex(indices, i + 1, vertexIndices[1]) ||
						!readRayIndex(indices, i + 2, vertexIndices[2]))
						return false;
					if (vertexIndices[0] >= vertices.size() ||
						vertexIndices[1] >= vertices.size() ||
						vertexIndices[2] >= vertices.size())
						return false;
					SoftwareRayTriangle triangle;
					triangle.vertices[0] = vertices[vertexIndices[0]];
					triangle.vertices[1] = vertices[vertexIndices[1]];
					triangle.vertices[2] = vertices[vertexIndices[2]];
					triangle.baseColor = rayBaseColor;
					triangles.push_back(triangle);
				}
			}
		}
		return true;
	}

	void cleanup() {
		if (depthProgramID != 0)
			glDeleteProgram(depthProgramID);
		if (baseColorTextureID != 0)
			glDeleteTextures(1, &baseColorTextureID);
		if (programID != 0)
			glDeleteProgram(programID);
		baseColorTextureID = 0;
		depthProgramID = 0;
		programID = 0;
	}
}; 


#endif
