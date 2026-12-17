#ifndef CGPROJECT_MY_BOT_H
#define CGPROJECT_MY_BOT_H

#include <glad/gl.h>
#include <glm/glm.hpp>
#include <glm/gtc/matrix_transform.hpp>
#include <glm/gtc/type_ptr.hpp>
#include <glm/gtc/quaternion.hpp>
#ifndef TINY_GLTF_H_
#include <tiny_gltf.h>
#endif
#include <render/shader.h>

#include <cassert>
#include <cstring>
#include <iostream>
#include <map>
#include <string>
#include <vector>

#ifndef BUFFER_OFFSET
#define BUFFER_OFFSET(i) ((char *)NULL + (i))
#endif

struct MyBot {
	// Shader variable IDs
	GLuint mvpMatrixID;
	GLuint modelMatrixID;
	GLuint jointMatricesID;
	GLuint lightPositionID;
	GLuint lightIntensityID;
	GLuint programID;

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
		int interpolation;
	};
	struct ChannelObject {
		int sampler;
		std::string targetPath;
		int targetNode;
	}; 
	struct AnimationObject {
		std::vector<SamplerObject> samplers;	// Animation data
	};
	std::vector<AnimationObject> animationObjects;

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

	std::vector<SkinObject> prepareSkinning(const tinygltf::Model &model) {
		std::vector<SkinObject> skinObjects;

		// In our Blender exporter, the default number of joints that may influence a vertex is set to 4, just for convenient implementation in shaders.

		for (size_t i = 0; i < model.skins.size(); i++) {
			SkinObject skinObject;

			const tinygltf::Skin &skin = model.skins[i];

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
			int rootNodeIndex = skin.skeleton >= 0 ? skin.skeleton : skin.joints[0];
			computeLocalNodeTransform(model, rootNodeIndex, localTransforms);
			computeGlobalNodeTransform(model, localTransforms, rootNodeIndex,
				glm::mat4(1.0f), globalTransforms);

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

	std::vector<AnimationObject> prepareAnimation(const tinygltf::Model &model) 
	{
		std::vector<AnimationObject> animationObjects;
		for (const auto &anim : model.animations) {
			AnimationObject animationObject;
			
			for (const auto &sampler : anim.samplers) {
				SamplerObject samplerObject;

				const tinygltf::Accessor &inputAccessor = model.accessors[sampler.input];
				const tinygltf::BufferView &inputBufferView = model.bufferViews[inputAccessor.bufferView];
				const tinygltf::Buffer &inputBuffer = model.buffers[inputBufferView.buffer];

				assert(inputAccessor.componentType == TINYGLTF_COMPONENT_TYPE_FLOAT);
				assert(inputAccessor.type == TINYGLTF_TYPE_SCALAR);

				// Input (time) values
				samplerObject.input.resize(inputAccessor.count);

				const unsigned char *inputPtr = &inputBuffer.data[inputBufferView.byteOffset + inputAccessor.byteOffset];
				const float *inputBuf = reinterpret_cast<const float*>(inputPtr);

				// Read input (time) values
				int stride = inputAccessor.ByteStride(inputBufferView);
				for (size_t i = 0; i < inputAccessor.count; ++i) {
					samplerObject.input[i] = *reinterpret_cast<const float*>(inputPtr + i * stride);
				}
				
				const tinygltf::Accessor &outputAccessor = model.accessors[sampler.output];
				const tinygltf::BufferView &outputBufferView = model.bufferViews[outputAccessor.bufferView];
				const tinygltf::Buffer &outputBuffer = model.buffers[outputBufferView.buffer];

				assert(outputAccessor.componentType == TINYGLTF_COMPONENT_TYPE_FLOAT);

				const unsigned char *outputPtr = &outputBuffer.data[outputBufferView.byteOffset + outputAccessor.byteOffset];
				const float *outputBuf = reinterpret_cast<const float*>(outputPtr);

				int outputStride = outputAccessor.ByteStride(outputBufferView);
				
				// Output values
				samplerObject.output.resize(outputAccessor.count);
				
				for (size_t i = 0; i < outputAccessor.count; ++i) {

					if (outputAccessor.type == TINYGLTF_TYPE_VEC3) {
						memcpy(&samplerObject.output[i], outputPtr + i * 3 * sizeof(float), 3 * sizeof(float));
					} else if (outputAccessor.type == TINYGLTF_TYPE_VEC4) {
						memcpy(&samplerObject.output[i], outputPtr + i * 4 * sizeof(float), 4 * sizeof(float));
					} else {
						std::cout << "Unsupport accessor type ..." << std::endl;
					}

				}

				animationObject.samplers.push_back(samplerObject);			
			}

			animationObjects.push_back(animationObject);
		}
		return animationObjects;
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
			const auto &sampler = anim.samplers[channel.sampler];
			const std::vector<float> &times = animationObject.samplers[channel.sampler].input;
			float animationTime = fmod(time, times.back());
			int keyframeIndex = findKeyframeIndex(times, animationTime);
			int nextKeyframeIndex = (keyframeIndex + 1 < (int)times.size()) ? keyframeIndex + 1 : keyframeIndex;

			const tinygltf::Accessor &outputAccessor = model.accessors[sampler.output];
			const tinygltf::BufferView &outputBufferView = model.bufferViews[outputAccessor.bufferView];
			const tinygltf::Buffer &outputBuffer = model.buffers[outputBufferView.buffer];
			const unsigned char *outputPtr = &outputBuffer.data[outputBufferView.byteOffset + outputAccessor.byteOffset];
			float amount = times[nextKeyframeIndex] == times[keyframeIndex] ? 0.0f :
				(animationTime - times[keyframeIndex]) / (times[nextKeyframeIndex] - times[keyframeIndex]);

			if (channel.target_path == "translation") {
				glm::vec3 translation0, translation1;
				memcpy(&translation0, outputPtr + keyframeIndex * 3 * sizeof(float), 3 * sizeof(float));
				memcpy(&translation1, outputPtr + nextKeyframeIndex * 3 * sizeof(float), 3 * sizeof(float));
				translations[targetNodeIndex] = glm::mix(translation0, translation1, amount);
			} else if (channel.target_path == "rotation") {
				glm::quat rotation0, rotation1;
				memcpy(&rotation0, outputPtr + keyframeIndex * 4 * sizeof(float), 4 * sizeof(float));
				memcpy(&rotation1, outputPtr + nextKeyframeIndex * 4 * sizeof(float), 4 * sizeof(float));
				rotations[targetNodeIndex] = glm::normalize(glm::slerp(
					glm::normalize(glm::quat(rotation0.w, rotation0.x, rotation0.y, rotation0.z)),
					glm::normalize(glm::quat(rotation1.w, rotation1.x, rotation1.y, rotation1.z)), amount));
			} else if (channel.target_path == "scale") {
				glm::vec3 scale0, scale1;
				memcpy(&scale0, outputPtr + keyframeIndex * 3 * sizeof(float), 3 * sizeof(float));
				memcpy(&scale1, outputPtr + nextKeyframeIndex * 3 * sizeof(float), 3 * sizeof(float));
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
			int rootNodeIndex = skin.skeleton >= 0 ? skin.skeleton : skin.joints[0];
			computeGlobalNodeTransform(model, nodeTransforms, rootNodeIndex,
				glm::mat4(1.0f), globalTransforms);

			for (size_t j = 0; j < skin.joints.size(); ++j) {
				int jointNodeIndex = skin.joints[j];
				skinObject.globalJointTransforms[j] = globalTransforms[jointNodeIndex];
				skinObject.jointMatrices[j] =
					globalTransforms[jointNodeIndex] * skinObject.inverseBindMatrices[j];
			}
		}
	}

	void update(float time) {
		if (model.animations.empty() || animationObjects.empty())
			return;

		std::vector<glm::mat4> nodeTransforms(model.nodes.size());
		for (size_t i = 0; i < model.nodes.size(); ++i)
			nodeTransforms[i] = getNodeTransform(model.nodes[i]);

		updateAnimation(model, model.animations[0], animationObjects[0],
			time, nodeTransforms);
		updateSkinning(nodeTransforms);
	}

