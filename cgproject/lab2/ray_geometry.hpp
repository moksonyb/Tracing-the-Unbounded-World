#ifndef CGPROJECT_LAB2_RAY_GEOMETRY_HPP
#define CGPROJECT_LAB2_RAY_GEOMETRY_HPP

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

#endif
