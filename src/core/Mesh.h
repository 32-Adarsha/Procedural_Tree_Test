#pragma once

#include <cstddef>
#include <glm/glm.hpp>
#include <type_traits>
#include <vector>

// One vertex as it is stored in memory, on disk (.tmesh) and on the GPU.
struct Vertex {
  glm::vec3 position;
  glm::vec3 color;
  glm::vec3 normal;

  bool operator==(const Vertex &other) const {
    return position == other.position && color == other.color &&
           normal == other.normal;
  }
};

// The mesh file is written with raw memory copies, so Vertex must stay a
// plain struct.
static_assert(std::is_trivially_copyable_v<Vertex>);

// Indexed triangle list.
struct MeshBuffers {
  std::vector<Vertex> vertices;
  std::vector<unsigned int> indices;

  size_t byteSize() const {
    return vertices.size() * sizeof(Vertex) +
           indices.size() * sizeof(unsigned int);
  }

  bool operator==(const MeshBuffers &other) const {
    return vertices == other.vertices && indices == other.indices;
  }
};

// A whole tree: brown branches, green leaves and red flowers are kept apart
// so they can be drawn (and saved) as three separate meshes.
struct TreeMeshData {
  MeshBuffers trunk;
  MeshBuffers leaves;
  MeshBuffers flowers;

  size_t totalVertices() const {
    return trunk.vertices.size() + leaves.vertices.size() +
           flowers.vertices.size();
  }

  size_t totalTriangles() const {
    return (trunk.indices.size() + leaves.indices.size() +
            flowers.indices.size()) / 3;
  }

  size_t memoryBytes() const {
    return trunk.byteSize() + leaves.byteSize() + flowers.byteSize();
  }

  bool operator==(const TreeMeshData &other) const {
    return trunk == other.trunk && leaves == other.leaves &&
           flowers == other.flowers;
  }
};
