#pragma once
#include <glm/glm.hpp>
#include <map>
#include <memory>
#include <vector>

struct Vertex {
  glm::vec3 position;
};

class Shape {
public:
  Shape();
  virtual ~Shape();
  virtual void draw();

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
       float reductionFactor);
  void draw() override;

private:
  void generateMesh(glm::vec3 startPos, std::string axiom,
                    std::map<char, std::string> rule, int iteration,
                    float angle, float length, float radius,
                    float reductionFactor);
  std::string getGrammer(std::map<char, std::string> rule, std::string axiom,
                         int iteration);
  void generateCylinder(glm::vec3 start, glm::vec3 end, float radius,
                        int segments);
  void generateLeave(std::vector<glm::vec3> points) {}
};

class Circle : public Shape {
public:
private:
}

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
             float length, float radius, float reductionFactor);
};
