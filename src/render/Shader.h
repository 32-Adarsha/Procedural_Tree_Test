#pragma once

#include <glm/glm.hpp>

// A compiled and linked GLSL program. Compile or link errors are printed to
// stderr (the program then draws nothing).
class Shader {
public:
  Shader(const char *vertexSource, const char *fragmentSource);
  ~Shader();

  Shader(const Shader &) = delete;
  Shader &operator=(const Shader &) = delete;

  void use() const;
  void setMat4(const char *name, const glm::mat4 &value) const;
  void setVec3(const char *name, const glm::vec3 &value) const;

private:
  unsigned int program_ = 0;
};
