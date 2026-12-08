#include "core/TreeGenerator.h"

#include "core/LSystem.h"
#include "core/MeshBuilder.h"

#include <glm/gtc/matrix_transform.hpp>
#include <optional>
#include <random>
#include <stack>

namespace {

// Position and orientation of the "pen". direction, up and left are kept
// perpendicular to each other.
struct Turtle {
  glm::vec3 position;
  glm::vec3 direction;
  glm::vec3 up;
  glm::vec3 left;
  float radius;
  float length;
};

// What '[' saves and ']' restores. The ring is the end of the branch we were
// drawing; it is empty if no 'F' has been drawn yet at that point, so the
// first 'F' after ']' knows it has to start a new ring.
struct Branch {
  Turtle turtle;
  std::optional<Ring> ring;
};

glm::vec3 rotate(glm::vec3 v, float angleRad, glm::vec3 axis) {
  glm::mat4 rotation = glm::rotate(glm::mat4(1.0f), angleRad, axis);
  return glm::vec3(rotation * glm::vec4(v, 0.0f));
}

// Handles the turning commands + - & ^ \ / |. Other characters are ignored.
void rotateTurtle(Turtle &t, char command, float angleRad) {
  switch (command) {
  case '+': // turn around the up axis
    t.direction = rotate(t.direction, angleRad, t.up);
    t.left = rotate(t.left, angleRad, t.up);
    break;
  case '-':
    t.direction = rotate(t.direction, -angleRad, t.up);
    t.left = rotate(t.left, -angleRad, t.up);
    break;
  case '&': // pitch around the left axis
    t.direction = rotate(t.direction, angleRad, t.left);
    t.up = rotate(t.up, angleRad, t.left);
    break;
  case '^':
    t.direction = rotate(t.direction, -angleRad, t.left);
    t.up = rotate(t.up, -angleRad, t.left);
    break;
  case '\\': // roll around the direction
    t.up = rotate(t.up, angleRad, t.direction);
    t.left = rotate(t.left, angleRad, t.direction);
    break;
  case '/':
    t.up = rotate(t.up, -angleRad, t.direction);
    t.left = rotate(t.left, -angleRad, t.direction);
    break;
  case '|': // turn around 180 degrees
    t.direction = rotate(t.direction, glm::radians(180.0f), t.up);
    t.left = rotate(t.left, glm::radians(180.0f), t.up);
    break;
  }
}

} // namespace

TreeMeshData generateTreeMeshData(const TreeParams &params) {
  TreeMeshData mesh;
  std::string commands =
      expandLSystem(params.axiom, params.rules, params.iteration);
  float angleRad = glm::radians(params.angle);

  // Fixed seed, so generating the same tree twice gives the same mesh.
  std::mt19937 rng(params.seed);
  std::uniform_int_distribution<int> percent(0, 99);

  // Start at the base, pointing straight up.
  Turtle turtle;
  turtle.position = params.startPos;
  turtle.direction = glm::vec3(0.0f, 1.0f, 0.0f);
  turtle.up = glm::vec3(0.0f, 0.0f, 1.0f);
  turtle.left = glm::cross(turtle.direction, turtle.up);
  turtle.radius = params.radius;
  turtle.length = params.length;

  std::optional<Ring> ring; // end of the branch currently being drawn
  std::stack<Branch> branches;

  for (char c : commands) {
    switch (c) {
    case 'F': {
      glm::vec3 next = turtle.position + turtle.direction * turtle.length;
      if (!ring)
        ring = addRing(mesh.trunk, turtle.position, turtle.direction,
                       turtle.up, turtle.radius);
      Ring nextRing = addRing(mesh.trunk, next, turtle.direction, turtle.up,
                              turtle.radius);
      connectRings(mesh.trunk, *ring, nextRing);
      ring = nextRing;
      turtle.position = next;
      break;
    }
    case 'f':
      turtle.position += turtle.direction * turtle.length;
      break;
    case 'X': {
      int roll = percent(rng);
      if (roll < 10)
        addFlower(mesh.flowers, turtle.position, turtle.direction,
                  params.flowerSize);
      else if (roll < 70)
        addLeaf(mesh.leaves, turtle.position, turtle.direction, turtle.up,
                params.leafSize);
      break;
    }
    case '[':
      branches.push({turtle, ring});
      turtle.radius *= 0.707f; // about 1/sqrt(2)
      turtle.length *= params.reductionFactor;
      break;
    case ']':
      if (!branches.empty()) {
        turtle = branches.top().turtle;
        ring = branches.top().ring;
        branches.pop();
      }
      break;
    default:
      rotateTurtle(turtle, c, angleRad);
      break;
    }

    // Re-normalize so rounding errors do not build up over many rotations.
    turtle.direction = glm::normalize(turtle.direction);
    turtle.left = glm::normalize(turtle.left);
    turtle.up = glm::normalize(turtle.up);
  }

  return mesh;
}
