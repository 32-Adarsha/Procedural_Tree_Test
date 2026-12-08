#include "TreeMeshData.h"

#include <algorithm>
#include <cmath>
#include <glm/gtc/matrix_transform.hpp>
#include <random>
#include <stack>

namespace {

// ============================================================================
// Section 1: L-System String Expansion
// ============================================================================

// Commands that emit geometry: 'F' (branch segment) and 'X' (leaf/flower).
size_t countDrawCommands(const std::string &s) {
  return static_cast<size_t>(std::count(s.begin(), s.end(), 'F') +
                             std::count(s.begin(), s.end(), 'X'));
}

// Returns an empty string if the expansion would exceed kMaxLSystemLength
// characters or kMaxDrawCommands geometry-producing commands.
std::string expandGrammar(const std::map<char, std::string> &rule,
                          std::string axiom, int iteration) {
  std::map<char, size_t> drawsPerRule;
  for (const auto &[c, replacement] : rule)
    drawsPerRule[c] = countDrawCommands(replacement);

  for (int i = 0; i < iteration; ++i) {
    std::string newAxiom;
    newAxiom.reserve(std::min(axiom.size() * 4, kMaxLSystemLength));
    size_t draws = 0;
    for (char c : axiom) {
      auto it = rule.find(c);
      if (it != rule.end()) {
        newAxiom += it->second;
        draws += drawsPerRule[c];
      } else {
        newAxiom += c;
        draws += (c == 'F' || c == 'X') ? 1 : 0;
      }
      if (newAxiom.size() > kMaxLSystemLength || draws > kMaxDrawCommands) {
        return {};
      }
    }
    axiom = std::move(newAxiom);
  }
  return axiom;
}

// ============================================================================
// Section 2: 3D Turtle & Geometry Helpers
// ============================================================================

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

Ring generateBranchRing(MeshBuffers &trunk, glm::vec3 pos, glm::vec3 dir,
                        glm::vec3 up, float radius) {
  Ring ring;
  ring.center = pos;
  ring.tangent = dir;
  ring.up = up;
  ring.radius = radius;

  glm::vec3 right = glm::normalize(glm::cross(dir, up));
  glm::vec3 orthoUp = glm::normalize(glm::cross(right, dir));

  const int segments = 12;
  for (int i = 0; i <= segments; ++i) {
    float theta = static_cast<float>(i) / segments * 2.0f * 3.14159f;
    float x = std::cos(theta);
    float y = std::sin(theta);

    glm::vec3 offset = radius * (right * x + orthoUp * y);
    Vertex v;
    v.position = pos + offset;
    v.color = glm::vec3(0.5f, 0.35f, 0.05f);
    v.normal = glm::normalize(offset);

    trunk.vertices.push_back(v);
    ring.indices.push_back(static_cast<unsigned int>(trunk.vertices.size() - 1));
  }
  return ring;
}

void connectBranchRings(MeshBuffers &trunk, const Ring &r1, const Ring &r2) {
  const int segments = 12;
  for (int i = 0; i < segments; ++i) {
    unsigned int a1 = r1.indices[i];
    unsigned int a2 = r1.indices[i + 1];
    unsigned int b1 = r2.indices[i];
    unsigned int b2 = r2.indices[i + 1];

    trunk.indices.push_back(a1);
    trunk.indices.push_back(b1);
    trunk.indices.push_back(a2);
    trunk.indices.push_back(a2);
    trunk.indices.push_back(b1);
    trunk.indices.push_back(b2);
  }
}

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

glm::vec3 rotateVec(glm::vec3 v, float angleRad, glm::vec3 axis) {
  glm::mat4 rot = glm::rotate(glm::mat4(1.0f), angleRad, axis);
  return glm::vec3(rot * glm::vec4(v, 0.0f));
}

} // namespace

// ============================================================================
// Section 3: Main Procedural Tree Generator (CPU Only)
// ============================================================================

TreeMeshData generateTreeMeshData(const TreeParams &params) {
  TreeMeshData out;

  // Step 1: Expand the L-system rules into a full command string
  std::string lsys = expandGrammar(params.rules, params.axiom, params.iteration);
  float angleRad = glm::radians(params.angle);

  // Deterministic RNG so saving and regenerating produce identical meshes
  std::mt19937 rng(params.seed);
  std::uniform_int_distribution<int> dist(0, 99);

  // Step 2: Initialize the 3D turtle at the base of the tree
  TurtleState turtle;
  turtle.position = params.startPos;
  turtle.direction = glm::vec3(0.0f, 1.0f, 0.0f);
  turtle.up = glm::vec3(0.0f, 0.0f, 1.0f);
  turtle.left = glm::cross(turtle.direction, turtle.up);
  turtle.radius = params.radius;
  turtle.length = params.length;

  std::stack<TurtleState> stack;
  // Each saved ring remembers whether it was real: a '[' before the first 'F'
  // has no ring yet, and the branch after ']' must then start a fresh one.
  std::stack<std::pair<Ring, bool>> ringStack;
  Ring currentRing;
  bool hasCurrentRing = false;

  // Step 3: Walk through every command character to build vertices & triangles
  for (char c : lsys) {
    switch (c) {
    case 'F': {
      glm::vec3 nextPos = turtle.position + turtle.direction * turtle.length;
      if (!hasCurrentRing) {
        currentRing = generateBranchRing(out.trunk, turtle.position,
                                         turtle.direction, turtle.up,
                                         turtle.radius);
        hasCurrentRing = true;
      }
      Ring nextRing = generateBranchRing(out.trunk, nextPos, turtle.direction,
                                         turtle.up, turtle.radius);
      connectBranchRings(out.trunk, currentRing, nextRing);
      currentRing = nextRing;
      turtle.position = nextPos;
      break;
    }
    case 'f':
      turtle.position += turtle.direction * turtle.length;
      break;
    case '+':
      turtle.direction = rotateVec(turtle.direction, angleRad, turtle.up);
      turtle.left = rotateVec(turtle.left, angleRad, turtle.up);
      break;
    case '-':
      turtle.direction = rotateVec(turtle.direction, -angleRad, turtle.up);
      turtle.left = rotateVec(turtle.left, -angleRad, turtle.up);
      break;
    case '&':
      turtle.direction = rotateVec(turtle.direction, angleRad, turtle.left);
      turtle.up = rotateVec(turtle.up, angleRad, turtle.left);
      break;
    case '^':
      turtle.direction = rotateVec(turtle.direction, -angleRad, turtle.left);
      turtle.up = rotateVec(turtle.up, -angleRad, turtle.left);
      break;
    case '\\':
      turtle.up = rotateVec(turtle.up, angleRad, turtle.direction);
      turtle.left = rotateVec(turtle.left, angleRad, turtle.direction);
      break;
    case '/':
      turtle.up = rotateVec(turtle.up, -angleRad, turtle.direction);
      turtle.left = rotateVec(turtle.left, -angleRad, turtle.direction);
      break;
    case '|': {
      float pi = glm::radians(180.0f);
      turtle.direction = rotateVec(turtle.direction, pi, turtle.up);
      turtle.left = rotateVec(turtle.left, pi, turtle.up);
      break;
    }
    case 'X': {
      int roll = dist(rng);
      if (roll < 10) {
        appendFlower(out.flowers, turtle.position, turtle.direction,
                     params.flowerSize);
      } else if (roll < 70) {
        appendLeaf(out.leaves, turtle.position, turtle.direction, turtle.up,
                   params.leafSize);
      }
      break;
    }
    case '[':
      stack.push(turtle);
      ringStack.push({currentRing, hasCurrentRing});
      turtle.radius *= 0.707f;
      turtle.length *= params.reductionFactor;
      break;
    case ']':
      if (!stack.empty()) {
        turtle = stack.top();
        stack.pop();
        if (!ringStack.empty()) {
          currentRing = ringStack.top().first;
          hasCurrentRing = ringStack.top().second;
          ringStack.pop();
        }
      }
      break;
    }

    turtle.direction = glm::normalize(turtle.direction);
    turtle.left = glm::normalize(turtle.left);
    turtle.up = glm::normalize(turtle.up);
  }

  return out;
}
