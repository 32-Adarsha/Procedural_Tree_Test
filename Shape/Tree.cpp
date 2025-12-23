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

void Tree::generateCylinder(glm::vec3 start, glm::vec3 end, float radius,
                            int segments) {
  glm::vec3 axis = end - start;
  float len = glm::length(axis);

  if (len < 0.0001f)
    return;

  glm::vec3 dir = glm::normalize(axis);

  glm::vec3 ref =
      (std::abs(dir.y) < 0.99f) ? glm::vec3(0, 1, 0) : glm::vec3(1, 0, 0);
  glm::vec3 right = glm::normalize(glm::cross(dir, ref));
  glm::vec3 up = glm::normalize(glm::cross(right, dir));

  unsigned int baseIndex = vertices.size();

  for (int i = 0; i <= segments; ++i) {
    float theta = (float)i / (float)segments * 2.0f * 3.14159265f;
    float x = cos(theta);
    float y = sin(theta);

    glm::vec3 circleOffset = (right * x + up * y) * radius;

    Vertex v1;
    v1.position = start + circleOffset;
    v1.color = glm::vec3(0.5f, 0.35f, 0.05f); // Brown
    vertices.push_back(v1);

    Vertex v2;
    v2.position = end + circleOffset;
    v2.color = glm::vec3(0.5f, 0.35f, 0.05f);
    vertices.push_back(v2);
  }

  for (int i = 0; i < segments; ++i) {

    unsigned int p1 = baseIndex + i * 2;
    unsigned int p2 = baseIndex + i * 2 + 1;
    unsigned int p3 = baseIndex + (i + 1) * 2;
    unsigned int p4 = baseIndex + (i + 1) * 2 + 1;

    indices.push_back(p1);
    indices.push_back(p2);
    indices.push_back(p3);

    indices.push_back(p3);
    indices.push_back(p2);
    indices.push_back(p4);
  }
}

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

  for (char c : lsys) {
    switch (c) {
    case 'F': {
      glm::vec3 nextPos = turtle.position + turtle.direction * turtle.length;
      generateCylinder(turtle.position, nextPos, turtle.radius, 32);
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
      turtle.radius *=
          0.707f; // Reduce radius by ~sqr(0.5) for area preservation (Da Vinci)
      turtle.length *= reductionFactor;
      break;
    }
    case ']': {
      if (!stack.empty()) {
        turtle = stack.top();
        stack.pop();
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

  leaves->addVertex({p0, glm::vec3(0.0f, 0.8f, 0.0f)}); // Green
  leaves->addVertex({p1, glm::vec3(0.0f, 0.8f, 0.0f)});
  leaves->addVertex({p2, glm::vec3(0.0f, 0.8f, 0.0f)});
  leaves->addVertex({p3, glm::vec3(0.0f, 0.8f, 0.0f)});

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
  flowers->addVertex({pos, glm::vec3(1.0f, 0.0f, 0.0f)}); // Red Center

  for (int i = 0; i <= segments; ++i) {
    float theta = (float)i / (float)segments * 2.0f * 3.14159265f;
    float x = cos(theta);
    float y = sin(theta);

    glm::vec3 edgePos = pos + radius * (right * x + flowerUp * y);
    flowers->addVertex({edgePos, glm::vec3(1.0f, 0.0f, 0.0f)}); // Red Edge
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
