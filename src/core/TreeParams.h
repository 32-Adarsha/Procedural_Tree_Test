#pragma once

#include <cstdint>
#include <glm/glm.hpp>
#include <map>
#include <string>

// Everything needed to grow one tree. The same parameters (including the
// seed) always give exactly the same mesh.
struct TreeParams {
  glm::vec3 startPos{0.0f, -0.8f, 0.0f};
  std::string axiom{"X"};
  std::map<char, std::string> rules;
  int iteration = 5;          // how many times the rules are applied
  float angle = 32.5f;        // turn angle in degrees
  float length = 0.08f;       // length of one 'F' segment
  float radius = 0.008f;      // branch radius at the trunk
  float reductionFactor = 0.5f; // segment length multiplier per branch level
  float leafSize = 0.008f;
  float flowerSize = 0.005f;
  uint32_t seed = 42;         // decides where leaves and flowers go
};
