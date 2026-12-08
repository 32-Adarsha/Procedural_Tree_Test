#pragma once

#include "core/Mesh.h"

#include <glm/glm.hpp>
#include <vector>

// Small helpers that append geometry pieces to a mesh. The tree generator
// calls these while the turtle walks through the L-system string.

// A circle of vertices around a branch. Two rings are joined into a tube.
struct Ring {
  std::vector<unsigned int> indices; // vertex indices in the trunk mesh
};

// Adds a ring of 13 vertices (12 segments, first and last at the same spot)
// centred on `pos`, facing `dir`.
Ring addRing(MeshBuffers &trunk, glm::vec3 pos, glm::vec3 dir, glm::vec3 up,
             float radius);

// Joins two rings with 24 triangles to form one branch segment.
void connectRings(MeshBuffers &trunk, const Ring &from, const Ring &to);

// Adds a green quad starting at `pos` and growing along `dir`.
void addLeaf(MeshBuffers &leaves, glm::vec3 pos, glm::vec3 dir, glm::vec3 up,
             float size);

// Adds a red disc (12 triangles around a centre vertex) facing `dir`.
void addFlower(MeshBuffers &flowers, glm::vec3 pos, glm::vec3 dir,
               float radius);
