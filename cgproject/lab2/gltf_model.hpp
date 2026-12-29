#ifndef CGPROJECT_LAB2_GLTF_MODEL_HPP
#define CGPROJECT_LAB2_GLTF_MODEL_HPP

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

#endif
