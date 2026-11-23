#include "Draw.h"
#include <cmath>
#include <stack>
#define GL_SILENCE_DEPRECATION
#define GLFW_INCLUDE_GLCOREARB
#include <GLFW/glfw3.h>
#include <map>

Shape::Shape() : VAO(0), VBO(0), EBO(0) {};

void Shape::setMeshBuffers(MeshBuffers buffers) {
  vertices = std::move(buffers.vertices);
  indices = std::move(buffers.indices);
}

Shape::~Shape() {
  if (VAO)
    glDeleteVertexArrays(1, &VAO);
  if (VBO)
    glDeleteBuffers(1, &VBO);
  if (EBO)
    glDeleteBuffers(1, &EBO);
}

void Shape::setUpBuffer() {
  glGenVertexArrays(1, &VAO);
  glGenBuffers(1, &VBO);
  glGenBuffers(1, &EBO);

  glBindVertexArray(VAO);

  glBindBuffer(GL_ARRAY_BUFFER, VBO);
  glBufferData(GL_ARRAY_BUFFER, vertices.size() * sizeof(Vertex),
               vertices.data(), GL_STATIC_DRAW);

  glBindBuffer(GL_ELEMENT_ARRAY_BUFFER, EBO);
  glBufferData(GL_ELEMENT_ARRAY_BUFFER, indices.size() * sizeof(unsigned int),
               indices.data(), GL_STATIC_DRAW);

  glVertexAttribPointer(0, 3, GL_FLOAT, GL_FALSE, sizeof(Vertex), (void *)0);
  glEnableVertexAttribArray(0);

  glVertexAttribPointer(1, 3, GL_FLOAT, GL_FALSE, sizeof(Vertex),
                        (void *)offsetof(Vertex, color));
  glEnableVertexAttribArray(1);

  glVertexAttribPointer(2, 3, GL_FLOAT, GL_FALSE, sizeof(Vertex),
                        (void *)offsetof(Vertex, normal));
  glEnableVertexAttribArray(2);

  glBindVertexArray(0);
}

void Shape::draw() {
  glBindVertexArray(VAO);
  glDrawElements(GL_TRIANGLES, indices.size(), GL_UNSIGNED_INT, 0);
  glBindVertexArray(0);
}

Cylinder::Cylinder(float radius, float height, int segments) {
  generateMesh(radius, height, segments);
  setUpBuffer();
}

void Cylinder::generateMesh(float radius, float height, int segments) {
  const float PI = 3.14159265359f;

  for (int i = 0; i <= segments; i++) {
    float angle = (float)i / segments * 2.0f * PI;
    float x = cos(angle);
    float z = sin(angle);

    Vertex topVert;
    topVert.position = glm::vec3(x * radius, height / 2.0f, z * radius);
    topVert.color = glm::vec3(0.5f, 0.35f, 0.05f); // Brown
    topVert.normal = glm::vec3(x, 0.0f, z);
    vertices.push_back(topVert);

    Vertex bottomVert;
    bottomVert.position = glm::vec3(x * radius, -height / 2.0f, z * radius);
    bottomVert.color = glm::vec3(0.5f, 0.35f, 0.05f); // Brown
    bottomVert.normal = glm::vec3(x, 0.0f, z);
    vertices.push_back(bottomVert);
  }

  for (int i = 0; i < segments; i++) {
    int top1 = i * 2;
    int bottom1 = i * 2 + 1;
    int top2 = (i + 1) * 2;
    int bottom2 = (i + 1) * 2 + 1;

    // First triangle
    indices.push_back(top1);
    indices.push_back(bottom1);
    indices.push_back(top2);

    // Second triangle
    indices.push_back(top2);
    indices.push_back(bottom1);
    indices.push_back(bottom2);
  }
}

void Line::draw() {
  if (indices.empty())
    return;

  glBindVertexArray(VAO);
  glDrawElements(GL_LINES, static_cast<GLsizei>(indices.size()),
                 GL_UNSIGNED_INT, 0);
  glBindVertexArray(0);
}

Line::Line(float xPos, float yPos, float angle, std::string axiom,
           std::map<char, std::string> rule, int iteration) {
  generateMesh(xPos, yPos, angle, axiom, rule, iteration);
  setUpBuffer();
}
std::string Line::getGrammer(std::map<char, std::string> rule,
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

struct LineData {
  float xPos;
  float yPos;
  int preIndex;
  float angle;
};

void Line::generateMesh(float xPos, float yPos, float angle, std::string axiom,
                        std::map<char, std::string> rule, int iteration) {

  std::string lsys = getGrammer(rule, axiom, iteration);
  float stepSize = 0.010;
  const float PI = 3.14159265358979323846f;
  float deltaAngle = 22.5f * PI / 180.0f; // 22.5 degrees in radians
  int currentIndex = 0;                   // Index of the current vertex

  // Initial vertex
  Vertex v;
  v.position = glm::vec3(xPos, yPos, 0.0f);
  v.color = glm::vec3(1.0f); // White lines
  v.normal = glm::vec3(0.0f, 0.0f, 1.0f);
  vertices.push_back(v);

  std::stack<LineData> s;

  // We start at index 0 (the initial vertex we just pushed)
  int currentParentIndex = 0;

  // Convert angle to radians for internal calculation if needed,
  // but here we accumulate angle in radians directly if we want
  // or keep it in unknown units. The original code used 0.2f as generic units
  // then multiplied by PI/180. Let's stick to doing math with Radians directly
  // or convert consistently. The original code: xPos += stepSize *
  // std::cos(angle * PI / 180.f); angle was passed in, presumably in degrees if
  // it's converting * PI / 180. BUT deltaAngle was 0.2f. 0.2 radians is ~11
  // degrees. 0.2 degrees is tiny. Let's assume the system works in Radians for
  // simplicity, or we convert everything. Let's switch to Radians for
  // everything to be safe.

  // Converting input angle (likely degrees) to radians first
  float currentAngle = angle * PI / 180.0f;

  for (auto c : lsys) {
    switch (c) {
    case 'F': {
      // Move forward
      xPos += stepSize * std::cos(currentAngle);
      yPos += stepSize * std::sin(currentAngle);

      Vertex v;
      v.position = glm::vec3(xPos, yPos, 0.0f);
      v.normal = glm::vec3(0.0f, 0.0f, 1.0f);
      vertices.push_back(v);

      currentIndex++; // We just added a vertex

      // Connect parent to this new vertex
      indices.push_back(currentParentIndex);
      indices.push_back(currentIndex);

      // This vertex becomes the parent for the next segment
      currentParentIndex = currentIndex;
      break;
    }
    case '+':
      currentAngle -= deltaAngle;
      break;

    case '-':
      currentAngle += deltaAngle;
      break;

    case '[':
      // Pushing current state including the current vertex index
      // (currentParentIndex) so we can branch off from here later
      s.push({xPos, yPos, currentParentIndex, currentAngle});
      break;

    case ']':
      if (!s.empty()) {
        LineData lData = s.top();
        s.pop();
        xPos = lData.xPos;
        yPos = lData.yPos;
        currentAngle = lData.angle;
        // CRITICAL: We restore the parent index.
        // Any new F's will connect to THIS restored vertex, creating a branch.
        currentParentIndex = lData.preIndex;
      }
      break;

    case 'X':
      break;
    }
  }
}

std::unique_ptr<Shape>
ShapeFactory::createLine(float xPos, float yPos, float angle, std::string axiom,
                         std::map<char, std::string> rule, int iteration) {
  return std::make_unique<Line>(xPos, yPos, angle, axiom, rule, iteration);
}

std::unique_ptr<Shape> ShapeFactory::createCylinder(float radius, float height,
                                                    int segments) {
  return std::make_unique<Cylinder>(radius, height, segments);
}
