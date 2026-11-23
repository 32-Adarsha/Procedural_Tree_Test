#pragma once
#include "TreeMeshData.h"
#include <glm/glm.hpp>
#include <map>
#include <memory>
#include <vector>

class Shape {
public:
  Shape();
  virtual ~Shape();
  virtual void draw();
  void setMeshBuffers(MeshBuffers buffers);
  void uploadToGPU() { setUpBuffer(); }

protected:
  std::vector<Vertex> vertices;
  std::vector<unsigned int> indices;
  unsigned int VAO, VBO, EBO;

  void setUpBuffer();
};

class Cylinder : public Shape {
public:
  Cylinder(float radius, float height, int segments = 32);

private:
  void generateMesh(float radius, float height, int segments);
};

class Line : public Shape {
public:
  Line(float xPos, float yPos, float angle, std::string axiom,
       std::map<char, std::string> rule, int iteration);
  void draw() override;

private:
  void generateMesh(float xPos, float yPos, float dAngle, std::string axiom,
                    std::map<char, std::string> rule, int iteration);
  std::string getGrammer(std::map<char, std::string> rule, std::string axiom,
                         int iteration);
};

class Tree : public Shape {
public:
  Tree(glm::vec3 startPos, std::string axiom, std::map<char, std::string> rule,
       int iteration, float angle, float length, float radius,
       float reductionFactor, float leafSize, float flowerSize);
  explicit Tree(TreeMeshData data, bool uploadNow = true);
  void uploadToGPU();
  void draw() override;

private:
  std::unique_ptr<class Mesh> leaves;
  std::unique_ptr<class Mesh> flowers;
};

class Mesh : public Shape {
public:
  void addVertex(Vertex v) { vertices.push_back(v); }
  void addIndex(unsigned int i) { indices.push_back(i); }
  unsigned int getVertexCount() const { return vertices.size(); }
  void setup() { setUpBuffer(); }
};
class ShapeFactory {
public:
  static std::unique_ptr<Shape> createCylinder(float radius, float height,
                                               int segments);
  static std::unique_ptr<Shape> createLine(float xPos, float yPos, float angle,
                                           std::string axiom,
                                           std::map<char, std::string> rule,
                                           int iteration);
  static std::unique_ptr<Shape>
  createTree(glm::vec3 startPos, std::string axiom,
             std::map<char, std::string> rule, int iteration, float angle,
             float length, float radius, float reductionFactor, float leafSize,
             float flowerSize);
};
