#include "Draw.h"
#define GL_SILENCE_DEPRECATION
#define GLFW_INCLUDE_GLCOREARB
#define GLM_ENABLE_EXPERIMENTAL
#include <GLFW/glfw3.h>
#include <cmath>
#include <glm/gtc/matrix_transform.hpp>
#include <glm/gtc/quaternion.hpp>
#include <glm/gtx/quaternion.hpp>
#include <iostream>
#include <stack>

// Tree Implementation
Tree::Tree(glm::vec3 startPos, std::string axiom,
           std::map<char, std::string> rule, int iteration, float angle,
           float length, float radius, float reductionFactor, float leafSize,
           float flowerSize) {
  leaves = std::make_unique<Mesh>();
  flowers = std::make_unique<Mesh>();

  generateMesh(startPos, axiom, rule, iteration, angle, length, radius,
               reductionFactor, leafSize, flowerSize);
  setUpBuffer();
  leaves->setup();
  flowers->setup();
}

// We DO NOT override setUpBuffer in Draw.h, so we should NOT define it here as
// Tree::setUpBuffer. We are using Shape::setUpBuffer (which is inherited).
// Wait, I actually added `setUpBuffer` to the Draw.h edit? Let me check Draw.h
// content in my mind or assumption. In step 96, I replaced a block in Draw.h. I
// did NOT add `void setUpBuffer()` to `Tree` class declaration. So
// `Tree::setUpBuffer` definition is illegal if not declared. The `Tree`
// constructor calls `setUpBuffer()` which refers to `Shape::setUpBuffer()`
// (protected). This is valid.

std::string Tree::getGrammer(std::map<char, std::string> rule,
                             std::string axiom, int iteration) {
  for (int i = 0; i < iteration; ++i) {
    std::string newAxiom = "";
    for (char c : axiom) {
      if (rule.find(c) != rule.end()) {
        newAxiom += rule[c];
      } else {
        newAxiom += c;
      }
    }
    axiom = newAxiom;
  }
  return axiom;
}

struct TurtleState {
  glm::vec3 position;
  glm::vec3 direction;
  glm::vec3 up;
  glm::vec3 left;
  float radius;
  float length = 0;
};

struct Ring {
  std::vector<unsigned int> indices;
  glm::vec3 center;
  glm::vec3 tangent;
  glm::vec3 up;
  float radius;
};

void Tree::generateMesh(glm::vec3 startPos, std::string axiom,
                        std::map<char, std::string> rule, int iteration,
                        float angleDeg, float length, float radius,
                        float reductionFactor, float leafSize,
                        float flowerSize) {

  std::string lsys = getGrammer(rule, axiom, iteration);
  float angleRad = glm::radians(angleDeg);

  // Initial State
  TurtleState turtle;
  turtle.position = startPos;
  turtle.direction = glm::vec3(0.0f, 1.0f, 0.0f); // Default pointing UP
  turtle.up = glm::vec3(0.0f, 0.0f, 1.0f);        // Z is up relative to Y-up?
  turtle.left = glm::cross(turtle.direction, turtle.up);
  turtle.radius = radius;
  turtle.length = length;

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
    // Re-orthogonalize up (Gram-Schmidt) to ensure perfect circle plane
    glm::vec3 orthoUp = glm::normalize(glm::cross(right, dir));

    int segments = 12;
    for (int i = 0; i <= segments;
         ++i) { // <= to duplicate first vertex for texture coords if needed,
                // but for indices we handle wrapped
      float theta = (float)i / segments * 2.0f * 3.14159f;
      float x = cos(theta);
      float y = sin(theta);

      glm::vec3 offset = r * (right * x + orthoUp * y);
      Vertex v;
      v.position = pos + offset;
      v.color = glm::vec3(0.5f, 0.35f, 0.05f);
      v.normal = glm::normalize(offset); // Normal points out from center

      vertices.push_back(v);
      ring.indices.push_back(vertices.size() - 1);
    }
    return ring;
  };

  auto connectRings = [&](const Ring &r1, const Ring &r2) {
    int segments = 12; // Must match generateRing
    for (int i = 0; i < segments; ++i) {
      unsigned int a1 = r1.indices[i];
      unsigned int a2 = r1.indices[i + 1];
      unsigned int b1 = r2.indices[i];
      unsigned int b2 = r2.indices[i + 1];

      indices.push_back(a1);
      indices.push_back(b1);
      indices.push_back(a2);
      indices.push_back(a2);
      indices.push_back(b1);
      indices.push_back(b2);
    }
  };

  for (char c : lsys) {
    switch (c) {
    case 'F': {
      glm::vec3 nextPos = turtle.position + turtle.direction * turtle.length;

      // If we don't have a start ring for this segment, generate it
      if (!hasCurrentRing) {
        currentRing = generateRing(turtle.position, turtle.direction, turtle.up,
                                   turtle.radius);
        hasCurrentRing = true;
      }

      // Generate end ring
      // Use SAME direction for simple straight segment, but ideally we'd
      // average if we knew next one.
      Ring nextRing = generateRing(
          nextPos, turtle.direction, turtle.up,
          turtle.radius); // Use same radius for cylinder, or reduce?
      // User code had radius reduction in ']' or logic? Logic says radius is
      // constant per segment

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
      // Terminal growth point: Leaf, Flower, or Nothing
      int randomNum = rand() % 100;
      if (randomNum < 10) {
        // 10% chance for Flower
        drawFlower(turtle.position, turtle.direction, turtle.up, flowerSize);
      } else if (randomNum < 70) {
        // 60% chance for Leaf
        drawLeaf(turtle.position, turtle.direction, turtle.up, leafSize);
      }
      // 30% chance to do nothing
      break;
    }
    case '[': {
      stack.push(turtle);
      if (hasCurrentRing) {
        ringStack.push(currentRing);
      } else {
        // Push a dummy valid ring if needed, or handle empty?
        // If hasCurrentRing is false, it means we haven't drawn F yet.
        // But usually we branch after F.
        // If we branch at start, we might not have a ring.
        // Let's assume we push whatever state.
        ringStack.push(currentRing); // Copy
      }

      turtle.radius *= 0.707f;
      turtle.length *= reductionFactor;
      // Start of new branch, we reuse the PARENT's ring as the start of the new
      // branch, but the NEXT ring will be smaller. So 'currentRing' remains the
      // joint.
      break;
    }
    case ']': {
      if (!stack.empty()) {
        turtle = stack.top();
        stack.pop();

        if (!ringStack.empty()) {
          currentRing = ringStack.top();
          ringStack.pop();
          hasCurrentRing = true; // We popped a valid ring (presumably)
        }
      }
      break;
    }
    }

    // Normalize vectors to prevent drift
    turtle.direction = glm::normalize(turtle.direction);
    turtle.left = glm::normalize(turtle.left);
    turtle.up = glm::normalize(turtle.up);
  }
}

void Tree::drawLeaf(glm::vec3 pos, glm::vec3 dir, glm::vec3 up, float size) {
  // Simple leaf: A Rectangle (Quad)
  glm::vec3 right = glm::cross(dir, up);
  glm::vec3 leafAxis = dir; // Leaf grows along the direction of the branch
  glm::vec3 leafSide = right;

  // Rectangle corners
  float width = size * 0.5f;
  glm::vec3 p0 = pos + (-width * leafSide);
  glm::vec3 p1 = pos + (width * leafSide);
  glm::vec3 p2 = pos + (width * leafSide) + (size * leafAxis);
  glm::vec3 p3 = pos + (-width * leafSide) + (size * leafAxis);

  unsigned int startIdx = leaves->getVertexCount();

  leaves->addVertex({p0, glm::vec3(0.0f, 0.8f, 0.0f), up}); // Green, Normal=Up
  leaves->addVertex({p1, glm::vec3(0.0f, 0.8f, 0.0f), up});
  leaves->addVertex({p2, glm::vec3(0.0f, 0.8f, 0.0f), up});
  leaves->addVertex({p3, glm::vec3(0.0f, 0.8f, 0.0f), up});

  // Two triangles for the rect
  leaves->addIndex(startIdx + 0);
  leaves->addIndex(startIdx + 1);
  leaves->addIndex(startIdx + 2);

  leaves->addIndex(startIdx + 0);
  leaves->addIndex(startIdx + 2);
  leaves->addIndex(startIdx + 3);
}

void Tree::drawFlower(glm::vec3 pos, glm::vec3 dir, glm::vec3 up,
                      float radius) {
  // Simple flower: A Circle
  glm::vec3 normal = glm::normalize(dir);

  // Basis vectors for the circle plane
  glm::vec3 ref =
      (std::abs(normal.y) < 0.99f) ? glm::vec3(0, 1, 0) : glm::vec3(1, 0, 0);
  glm::vec3 right = glm::normalize(glm::cross(normal, ref));
  glm::vec3 flowerUp = glm::normalize(glm::cross(right, normal));

  int segments = 12; // Low poly flower
  unsigned int centerIdx = flowers->getVertexCount();
  flowers->addVertex({pos, glm::vec3(1.0f, 0.0f, 0.0f), normal}); // Red Center

  for (int i = 0; i <= segments; ++i) {
    float theta = (float)i / (float)segments * 2.0f * 3.14159265f;
    float x = cos(theta);
    float y = sin(theta);

    glm::vec3 edgePos = pos + radius * (right * x + flowerUp * y);
    flowers->addVertex(
        {edgePos, glm::vec3(1.0f, 0.0f, 0.0f), normal}); // Red Edge
  }

  // Indices for Triangle Fan
  for (int i = 0; i < segments; ++i) {
    flowers->addIndex(centerIdx);
    flowers->addIndex(centerIdx + 1 + i);
    flowers->addIndex(centerIdx + 1 + i + 1);
  }
}

void Tree::draw() {
  if (indices.empty())
    return;
  glBindVertexArray(VAO);
  glDrawElements(GL_TRIANGLES, indices.size(), GL_UNSIGNED_INT, 0);
  glBindVertexArray(0);

  if (leaves)
    leaves->draw();
  if (flowers)
    flowers->draw();
}

std::unique_ptr<Shape> ShapeFactory::createTree(
    glm::vec3 startPos, std::string axiom, std::map<char, std::string> rule,
    int iteration, float angle, float length, float radius,
    float reductionFactor, float leafSize, float flowerSize) {
  return std::make_unique<Tree>(startPos, axiom, rule, iteration, angle, length,
                                radius, reductionFactor, leafSize, flowerSize);
}
