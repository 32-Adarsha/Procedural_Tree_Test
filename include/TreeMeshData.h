#pragma once

#include <cstddef>
#include <cstdint>
#include <glm/glm.hpp>
#include <map>
#include <string>
#include <type_traits>
#include <vector>

struct Vertex {
  glm::vec3 position;
  glm::vec3 color;
  glm::vec3 normal;

  bool operator==(const Vertex &other) const {
    return position == other.position && color == other.color &&
           normal == other.normal;
  }
};

static_assert(std::is_trivially_copyable_v<Vertex>,
              "Vertex must be trivially copyable for binary serialization");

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

struct TreeMeshData {
  MeshBuffers trunk;
  MeshBuffers leaves;
  MeshBuffers flowers;

  size_t totalVertices() const {
    return trunk.vertices.size() + leaves.vertices.size() +
           flowers.vertices.size();
  }

  size_t totalIndices() const {
    return trunk.indices.size() + leaves.indices.size() +
           flowers.indices.size();
  }

  size_t totalTriangles() const { return totalIndices() / 3; }

  size_t memoryBytes() const {
    return trunk.byteSize() + leaves.byteSize() + flowers.byteSize();
  }

  bool operator==(const TreeMeshData &other) const {
    return trunk == other.trunk && leaves == other.leaves &&
           flowers == other.flowers;
  }
};

struct TreeParams {
  glm::vec3 startPos{0.0f, -0.8f, 0.0f};
  std::string axiom{"X"};
  std::map<char, std::string> rules;
  int iteration = 5;
  float angle = 32.5f;
  float length = 0.08f;
  float radius = 0.008f;
  float reductionFactor = 0.5f;
  float leafSize = 0.008f;
  float flowerSize = 0.005f;
  uint32_t seed = 42;
};

struct LoadTimingBreakdown {
  double allocationMs = 0.0;
  double readMs = 0.0;
  double totalMs = 0.0;
};

/// Longest L-system command string the generator will expand (64 Mi chars).
constexpr size_t kMaxLSystemLength = size_t{64} << 20;

/// Most geometry-producing commands ('F' and 'X') the generator will draw.
/// One 'F' adds ~756 bytes of mesh, so 1 Mi commands is at most ~0.75 GB.
/// The largest benchmark tree uses about 40 K.
constexpr size_t kMaxDrawCommands = size_t{1} << 20;

/// Generates procedural tree geometry purely in CPU memory (thread-safe, no OpenGL).
/// Returns an empty TreeMeshData if the expanded L-system would exceed
/// kMaxLSystemLength or kMaxDrawCommands (e.g. user-typed rules that grow
/// exponentially).
TreeMeshData generateTreeMeshData(const TreeParams &params);

/// Saves a TreeMeshData to a compact binary file.
bool saveTreeMeshBinary(const std::string &path, const TreeMeshData &data);

/// Reads only the binary header to compute the in-memory size (no full mesh load).
bool inspectTreeMeshHeader(const std::string &path, size_t &outMemoryBytes);

/// Allocates and initializes trunk, leaf, and flower buffers from the file header.
bool preallocateTreeMeshBuffers(const std::string &path, TreeMeshData &outData,
                                double &outAllocationMs);

/// Reads mesh buffers into already-allocated TreeMeshData (measures pure I/O).
bool readTreeMeshPreallocated(const std::string &path, TreeMeshData &outData,
                              bool noCache, double &outReadMs);

/// Loads a TreeMeshData from a binary file.
/// When noCache is true on macOS, sets F_NOCACHE on the file descriptor and
/// fails if fcntl() fails or F_NOCACHE is unsupported.
bool loadTreeMeshBinary(const std::string &path, TreeMeshData &outData,
                        bool noCache = false);

/// Loads a TreeMeshData and records allocation, read, and total load times.
bool loadTreeMeshBinaryTimed(const std::string &path, TreeMeshData &outData,
                             bool noCache, LoadTimingBreakdown &outTiming);
