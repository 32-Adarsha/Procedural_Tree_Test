#include "TreeMeshData.h"

#include <cmath>
#include <cstring>
#include <fcntl.h>
#include <glm/gtc/matrix_transform.hpp>
#include <random>
#include <stack>
#include <unistd.h>

namespace {

constexpr uint32_t kTreeMeshMagic = 0x54524545; // "TREE"
constexpr uint32_t kTreeMeshVersion = 1;

struct BinaryHeader {
  uint32_t magic;
  uint32_t version;
  uint64_t trunkVertCount;
  uint64_t trunkIdxCount;
  uint64_t leafVertCount;
  uint64_t leafIdxCount;
  uint64_t flowerVertCount;
  uint64_t flowerIdxCount;
};

static_assert(std::is_trivially_copyable_v<BinaryHeader>,
              "BinaryHeader must be trivially copyable");

std::string expandGrammar(const std::map<char, std::string> &rule,
                          std::string axiom, int iteration) {
  for (int i = 0; i < iteration; ++i) {
    std::string newAxiom;
    newAxiom.reserve(axiom.size() * 4);
    for (char c : axiom) {
      auto it = rule.find(c);
      if (it != rule.end()) {
        newAxiom += it->second;
      } else {
        newAxiom += c;
      }
    }
    axiom = std::move(newAxiom);
  }
  return axiom;
}

struct TurtleState {
  glm::vec3 position;
  glm::vec3 direction;
  glm::vec3 up;
  glm::vec3 left;
  float radius;
  float length = 0.0f;
};

struct Ring {
  std::vector<unsigned int> indices;
  glm::vec3 center;
  glm::vec3 tangent;
  glm::vec3 up;
  float radius;
};

void appendLeaf(MeshBuffers &leaves, glm::vec3 pos, glm::vec3 dir, glm::vec3 up,
                float size) {
  glm::vec3 right = glm::cross(dir, up);
  float width = size * 0.5f;
  glm::vec3 p0 = pos + (-width * right);
  glm::vec3 p1 = pos + (width * right);
  glm::vec3 p2 = pos + (width * right) + (size * dir);
  glm::vec3 p3 = pos + (-width * right) + (size * dir);

  unsigned int startIdx = static_cast<unsigned int>(leaves.vertices.size());
  glm::vec3 green(0.0f, 0.8f, 0.0f);
  leaves.vertices.push_back({p0, green, up});
  leaves.vertices.push_back({p1, green, up});
  leaves.vertices.push_back({p2, green, up});
  leaves.vertices.push_back({p3, green, up});

  leaves.indices.push_back(startIdx + 0);
  leaves.indices.push_back(startIdx + 1);
  leaves.indices.push_back(startIdx + 2);
  leaves.indices.push_back(startIdx + 0);
  leaves.indices.push_back(startIdx + 2);
  leaves.indices.push_back(startIdx + 3);
}

void appendFlower(MeshBuffers &flowers, glm::vec3 pos, glm::vec3 dir,
                  float radius) {
  glm::vec3 normal = glm::normalize(dir);
  glm::vec3 ref =
      (std::abs(normal.y) < 0.99f) ? glm::vec3(0, 1, 0) : glm::vec3(1, 0, 0);
  glm::vec3 right = glm::normalize(glm::cross(normal, ref));
  glm::vec3 flowerUp = glm::normalize(glm::cross(right, normal));

  const int segments = 12;
  unsigned int centerIdx = static_cast<unsigned int>(flowers.vertices.size());
  glm::vec3 red(1.0f, 0.0f, 0.0f);
  flowers.vertices.push_back({pos, red, normal});

  for (int i = 0; i <= segments; ++i) {
    float theta = static_cast<float>(i) / static_cast<float>(segments) * 2.0f *
                  3.14159265f;
    float x = std::cos(theta);
    float y = std::sin(theta);
    glm::vec3 edgePos = pos + radius * (right * x + flowerUp * y);
    flowers.vertices.push_back({edgePos, red, normal});
  }

  for (int i = 0; i < segments; ++i) {
    flowers.indices.push_back(centerIdx);
    flowers.indices.push_back(centerIdx + 1 + i);
    flowers.indices.push_back(centerIdx + 1 + i + 1);
  }
}

bool writeExact(int fd, const void *buf, size_t bytes) {
  const uint8_t *ptr = static_cast<const uint8_t *>(buf);
  size_t remaining = bytes;
  while (remaining > 0) {
    ssize_t written = ::write(fd, ptr, remaining);
    if (written <= 0) {
      return false;
    }
    ptr += written;
    remaining -= static_cast<size_t>(written);
  }
  return true;
}

bool readExact(int fd, void *buf, size_t bytes) {
  uint8_t *ptr = static_cast<uint8_t *>(buf);
  size_t remaining = bytes;
  while (remaining > 0) {
    ssize_t nread = ::read(fd, ptr, remaining);
    if (nread <= 0) {
      return false;
    }
    ptr += nread;
    remaining -= static_cast<size_t>(nread);
  }
  return true;
}

bool writeMeshBuffers(int fd, const MeshBuffers &mb) {
  if (!mb.vertices.empty() &&
      !writeExact(fd, mb.vertices.data(),
                  mb.vertices.size() * sizeof(Vertex))) {
    return false;
  }
  if (!mb.indices.empty() &&
      !writeExact(fd, mb.indices.data(),
                  mb.indices.size() * sizeof(unsigned int))) {
    return false;
  }
  return true;
}

bool readMeshBuffers(int fd, MeshBuffers &mb, uint64_t vertCount,
                     uint64_t idxCount) {
  mb.vertices.resize(static_cast<size_t>(vertCount));
  mb.indices.resize(static_cast<size_t>(idxCount));
  if (vertCount > 0 &&
      !readExact(fd, mb.vertices.data(),
                 mb.vertices.size() * sizeof(Vertex))) {
    return false;
  }
  if (idxCount > 0 &&
      !readExact(fd, mb.indices.data(),
                 mb.indices.size() * sizeof(unsigned int))) {
    return false;
  }
  return true;
}

} // namespace

TreeMeshData generateTreeMeshData(const TreeParams &params) {
  TreeMeshData out;
  std::string lsys = expandGrammar(params.rules, params.axiom, params.iteration);
  float angleRad = glm::radians(params.angle);

  std::mt19937 rng(params.seed);
  std::uniform_int_distribution<int> dist(0, 99);

  TurtleState turtle;
  turtle.position = params.startPos;
  turtle.direction = glm::vec3(0.0f, 1.0f, 0.0f);
  turtle.up = glm::vec3(0.0f, 0.0f, 1.0f);
  turtle.left = glm::cross(turtle.direction, turtle.up);
  turtle.radius = params.radius;
  turtle.length = params.length;

  std::stack<TurtleState> stack;
  std::stack<Ring> ringStack;
  Ring currentRing;
  bool hasCurrentRing = false;

  auto generateRing = [&](glm::vec3 pos, glm::vec3 dir, glm::vec3 up,
                          float r) -> Ring {
    Ring ring;
    ring.center = pos;
    ring.tangent = dir;
    ring.up = up;
    ring.radius = r;

    glm::vec3 right = glm::normalize(glm::cross(dir, up));
    glm::vec3 orthoUp = glm::normalize(glm::cross(right, dir));

    const int segments = 12;
    for (int i = 0; i <= segments; ++i) {
      float theta = static_cast<float>(i) / segments * 2.0f * 3.14159f;
      float x = std::cos(theta);
      float y = std::sin(theta);

      glm::vec3 offset = r * (right * x + orthoUp * y);
      Vertex v;
      v.position = pos + offset;
      v.color = glm::vec3(0.5f, 0.35f, 0.05f);
      v.normal = glm::normalize(offset);

      out.trunk.vertices.push_back(v);
      ring.indices.push_back(
          static_cast<unsigned int>(out.trunk.vertices.size() - 1));
    }
    return ring;
  };

  auto connectRings = [&](const Ring &r1, const Ring &r2) {
    const int segments = 12;
    for (int i = 0; i < segments; ++i) {
      unsigned int a1 = r1.indices[i];
      unsigned int a2 = r1.indices[i + 1];
      unsigned int b1 = r2.indices[i];
      unsigned int b2 = r2.indices[i + 1];

      out.trunk.indices.push_back(a1);
      out.trunk.indices.push_back(b1);
      out.trunk.indices.push_back(a2);
      out.trunk.indices.push_back(a2);
      out.trunk.indices.push_back(b1);
      out.trunk.indices.push_back(b2);
    }
  };

  for (char c : lsys) {
    switch (c) {
    case 'F': {
      glm::vec3 nextPos = turtle.position + turtle.direction * turtle.length;
      if (!hasCurrentRing) {
        currentRing = generateRing(turtle.position, turtle.direction, turtle.up,
                                   turtle.radius);
        hasCurrentRing = true;
      }
      Ring nextRing =
          generateRing(nextPos, turtle.direction, turtle.up, turtle.radius);
      connectRings(currentRing, nextRing);
      currentRing = nextRing;
      turtle.position = nextPos;
      break;
    }
    case 'f': {
      turtle.position += turtle.direction * turtle.length;
      break;
    }
    case '+': {
      glm::mat4 rot = glm::rotate(glm::mat4(1.0f), angleRad, turtle.up);
      turtle.direction = glm::vec3(rot * glm::vec4(turtle.direction, 0.0f));
      turtle.left = glm::vec3(rot * glm::vec4(turtle.left, 0.0f));
      break;
    }
    case '-': {
      glm::mat4 rot = glm::rotate(glm::mat4(1.0f), -angleRad, turtle.up);
      turtle.direction = glm::vec3(rot * glm::vec4(turtle.direction, 0.0f));
      turtle.left = glm::vec3(rot * glm::vec4(turtle.left, 0.0f));
      break;
    }
    case '&': {
      glm::mat4 rot = glm::rotate(glm::mat4(1.0f), angleRad, turtle.left);
      turtle.direction = glm::vec3(rot * glm::vec4(turtle.direction, 0.0f));
      turtle.up = glm::vec3(rot * glm::vec4(turtle.up, 0.0f));
      break;
    }
    case '^': {
      glm::mat4 rot = glm::rotate(glm::mat4(1.0f), -angleRad, turtle.left);
      turtle.direction = glm::vec3(rot * glm::vec4(turtle.direction, 0.0f));
      turtle.up = glm::vec3(rot * glm::vec4(turtle.up, 0.0f));
      break;
    }
    case '\\': {
      glm::mat4 rot = glm::rotate(glm::mat4(1.0f), angleRad, turtle.direction);
      turtle.up = glm::vec3(rot * glm::vec4(turtle.up, 0.0f));
      turtle.left = glm::vec3(rot * glm::vec4(turtle.left, 0.0f));
      break;
    }
    case '/': {
      glm::mat4 rot = glm::rotate(glm::mat4(1.0f), -angleRad, turtle.direction);
      turtle.up = glm::vec3(rot * glm::vec4(turtle.up, 0.0f));
      turtle.left = glm::vec3(rot * glm::vec4(turtle.left, 0.0f));
      break;
    }
    case '|': {
      glm::mat4 rot =
          glm::rotate(glm::mat4(1.0f), glm::radians(180.0f), turtle.up);
      turtle.direction = glm::vec3(rot * glm::vec4(turtle.direction, 0.0f));
      turtle.left = glm::vec3(rot * glm::vec4(turtle.left, 0.0f));
      break;
    }
    case 'X': {
      int randomNum = dist(rng);
      if (randomNum < 10) {
        appendFlower(out.flowers, turtle.position, turtle.direction,
                     params.flowerSize);
      } else if (randomNum < 70) {
        appendLeaf(out.leaves, turtle.position, turtle.direction, turtle.up,
                   params.leafSize);
      }
      break;
    }
    case '[': {
      stack.push(turtle);
      ringStack.push(currentRing);
      turtle.radius *= 0.707f;
      turtle.length *= params.reductionFactor;
      break;
    }
    case ']': {
      if (!stack.empty()) {
        turtle = stack.top();
        stack.pop();
        if (!ringStack.empty()) {
          currentRing = ringStack.top();
          ringStack.pop();
          hasCurrentRing = true;
        }
      }
      break;
    }
    }

    turtle.direction = glm::normalize(turtle.direction);
    turtle.left = glm::normalize(turtle.left);
    turtle.up = glm::normalize(turtle.up);
  }

  return out;
}

bool saveTreeMeshBinary(const std::string &path, const TreeMeshData &data) {
  int fd = ::open(path.c_str(), O_WRONLY | O_CREAT | O_TRUNC, 0644);
  if (fd < 0) {
    return false;
  }

  BinaryHeader hdr{};
  hdr.magic = kTreeMeshMagic;
  hdr.version = kTreeMeshVersion;
  hdr.trunkVertCount = data.trunk.vertices.size();
  hdr.trunkIdxCount = data.trunk.indices.size();
  hdr.leafVertCount = data.leaves.vertices.size();
  hdr.leafIdxCount = data.leaves.indices.size();
  hdr.flowerVertCount = data.flowers.vertices.size();
  hdr.flowerIdxCount = data.flowers.indices.size();

  bool ok = writeExact(fd, &hdr, sizeof(hdr)) &&
            writeMeshBuffers(fd, data.trunk) &&
            writeMeshBuffers(fd, data.leaves) &&
            writeMeshBuffers(fd, data.flowers);

  ::close(fd);
  return ok;
}

bool loadTreeMeshBinary(const std::string &path, TreeMeshData &outData,
                        bool noCache) {
  int fd = ::open(path.c_str(), O_RDONLY);
  if (fd < 0) {
    return false;
  }

#ifdef F_NOCACHE
  if (noCache) {
    ::fcntl(fd, F_NOCACHE, 1);
  }
#else
  (void)noCache;
#endif

  BinaryHeader hdr{};
  bool ok = readExact(fd, &hdr, sizeof(hdr)) &&
            hdr.magic == kTreeMeshMagic &&
            hdr.version == kTreeMeshVersion &&
            readMeshBuffers(fd, outData.trunk, hdr.trunkVertCount,
                            hdr.trunkIdxCount) &&
            readMeshBuffers(fd, outData.leaves, hdr.leafVertCount,
                            hdr.leafIdxCount) &&
            readMeshBuffers(fd, outData.flowers, hdr.flowerVertCount,
                            hdr.flowerIdxCount);

  ::close(fd);
  return ok;
}
