#include "core/MeshBuilder.h"

#include <cmath>

namespace {

const int kSegments = 12;
const glm::vec3 kBrown(0.5f, 0.35f, 0.05f);
const glm::vec3 kGreen(0.0f, 0.8f, 0.0f);
const glm::vec3 kRed(1.0f, 0.0f, 0.0f);

} // namespace

Ring addRing(MeshBuffers &trunk, glm::vec3 pos, glm::vec3 dir, glm::vec3 up,
             float radius) {
  // Two axes perpendicular to the branch direction span the circle.
  glm::vec3 right = glm::normalize(glm::cross(dir, up));
  glm::vec3 side = glm::normalize(glm::cross(right, dir));

  Ring ring;
  for (int i = 0; i <= kSegments; ++i) {
    float theta = static_cast<float>(i) / kSegments * 2.0f * 3.14159f;
    glm::vec3 offset = radius * (right * std::cos(theta) + side * std::sin(theta));

    Vertex v;
    v.position = pos + offset;
    v.color = kBrown;
    v.normal = glm::normalize(offset);
    trunk.vertices.push_back(v);
    ring.indices.push_back(static_cast<unsigned int>(trunk.vertices.size() - 1));
  }
  return ring;
}

void connectRings(MeshBuffers &trunk, const Ring &from, const Ring &to) {
  for (int i = 0; i < kSegments; ++i) {
    unsigned int a1 = from.indices[i];
    unsigned int a2 = from.indices[i + 1];
    unsigned int b1 = to.indices[i];
    unsigned int b2 = to.indices[i + 1];

    // Two triangles per quad between the rings.
    trunk.indices.insert(trunk.indices.end(), {a1, b1, a2, a2, b1, b2});
  }
}

void addLeaf(MeshBuffers &leaves, glm::vec3 pos, glm::vec3 dir, glm::vec3 up,
             float size) {
  glm::vec3 right = glm::cross(dir, up);
  float halfWidth = size * 0.5f;

  unsigned int first = static_cast<unsigned int>(leaves.vertices.size());
  leaves.vertices.push_back({pos - halfWidth * right, kGreen, up});
  leaves.vertices.push_back({pos + halfWidth * right, kGreen, up});
  leaves.vertices.push_back({pos + halfWidth * right + size * dir, kGreen, up});
  leaves.vertices.push_back({pos - halfWidth * right + size * dir, kGreen, up});

  leaves.indices.insert(leaves.indices.end(),
                        {first, first + 1, first + 2, first, first + 2, first + 3});
}

void addFlower(MeshBuffers &flowers, glm::vec3 pos, glm::vec3 dir,
               float radius) {
  glm::vec3 normal = glm::normalize(dir);
  // Any vector not parallel to the normal works to build the disc's axes.
  glm::vec3 helper =
      (std::abs(normal.y) < 0.99f) ? glm::vec3(0, 1, 0) : glm::vec3(1, 0, 0);
  glm::vec3 right = glm::normalize(glm::cross(normal, helper));
  glm::vec3 up = glm::normalize(glm::cross(right, normal));

  unsigned int center = static_cast<unsigned int>(flowers.vertices.size());
  flowers.vertices.push_back({pos, kRed, normal});
  for (int i = 0; i <= kSegments; ++i) {
    float theta = static_cast<float>(i) / static_cast<float>(kSegments) *
                  2.0f * 3.14159265f;
    glm::vec3 edge = pos + radius * (right * std::cos(theta) + up * std::sin(theta));
    flowers.vertices.push_back({edge, kRed, normal});
  }

  for (int i = 0; i < kSegments; ++i) {
    unsigned int k = static_cast<unsigned int>(i);
    flowers.indices.insert(flowers.indices.end(),
                           {center, center + 1 + k, center + 2 + k});
  }
}
