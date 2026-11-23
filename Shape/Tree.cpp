#include "Draw.h"
#define GL_SILENCE_DEPRECATION
#define GLFW_INCLUDE_GLCOREARB
#include <GLFW/glfw3.h>

Tree::Tree(glm::vec3 startPos, std::string axiom,
           std::map<char, std::string> rule, int iteration, float angle,
           float length, float radius, float reductionFactor, float leafSize,
           float flowerSize) {
  TreeParams params;
  params.startPos = startPos;
  params.axiom = std::move(axiom);
  params.rules = std::move(rule);
  params.iteration = iteration;
  params.angle = angle;
  params.length = length;
  params.radius = radius;
  params.reductionFactor = reductionFactor;
  params.leafSize = leafSize;
  params.flowerSize = flowerSize;

  TreeMeshData data = generateTreeMeshData(params);
  leaves = std::make_unique<Mesh>();
  flowers = std::make_unique<Mesh>();

  setMeshBuffers(std::move(data.trunk));
  leaves->setMeshBuffers(std::move(data.leaves));
  flowers->setMeshBuffers(std::move(data.flowers));

  uploadToGPU();
}

Tree::Tree(TreeMeshData data, bool uploadNow) {
  leaves = std::make_unique<Mesh>();
  flowers = std::make_unique<Mesh>();

  setMeshBuffers(std::move(data.trunk));
  leaves->setMeshBuffers(std::move(data.leaves));
  flowers->setMeshBuffers(std::move(data.flowers));

  if (uploadNow) {
    uploadToGPU();
  }
}

void Tree::uploadToGPU() {
  setUpBuffer();
  if (leaves)
    leaves->setup();
  if (flowers)
    flowers->setup();
}

void Tree::draw() {
  if (indices.empty())
    return;
  glBindVertexArray(VAO);
  glDrawElements(GL_TRIANGLES, static_cast<GLsizei>(indices.size()),
                 GL_UNSIGNED_INT, 0);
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
  return std::make_unique<Tree>(startPos, std::move(axiom), std::move(rule),
                                iteration, angle, length, radius,
                                reductionFactor, leafSize, flowerSize);
}
