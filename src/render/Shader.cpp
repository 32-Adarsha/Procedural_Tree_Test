#include "render/Shader.h"

#include "render/GL.h"

#include <glm/gtc/type_ptr.hpp>
#include <iostream>

namespace {

unsigned int compileStage(GLenum type, const char *source, const char *name) {
  unsigned int shader = glCreateShader(type);
  glShaderSource(shader, 1, &source, nullptr);
  glCompileShader(shader);

  int ok = 0;
  glGetShaderiv(shader, GL_COMPILE_STATUS, &ok);
  if (!ok) {
    char log[512];
    glGetShaderInfoLog(shader, sizeof(log), nullptr, log);
    std::cerr << "Error compiling " << name << " shader:\n" << log << "\n";
  }
  return shader;
}

} // namespace

Shader::Shader(const char *vertexSource, const char *fragmentSource) {
  unsigned int vertex = compileStage(GL_VERTEX_SHADER, vertexSource, "vertex");
  unsigned int fragment =
      compileStage(GL_FRAGMENT_SHADER, fragmentSource, "fragment");

  program_ = glCreateProgram();
  glAttachShader(program_, vertex);
  glAttachShader(program_, fragment);
  glLinkProgram(program_);

  int ok = 0;
  glGetProgramiv(program_, GL_LINK_STATUS, &ok);
  if (!ok) {
    char log[512];
    glGetProgramInfoLog(program_, sizeof(log), nullptr, log);
    std::cerr << "Error linking shader program:\n" << log << "\n";
  }

  // The program keeps its own copy, so the stages can be deleted.
  glDeleteShader(vertex);
  glDeleteShader(fragment);
}

Shader::~Shader() { glDeleteProgram(program_); }

void Shader::use() const { glUseProgram(program_); }

void Shader::setMat4(const char *name, const glm::mat4 &value) const {
  glUniformMatrix4fv(glGetUniformLocation(program_, name), 1, GL_FALSE,
                     glm::value_ptr(value));
}

void Shader::setVec3(const char *name, const glm::vec3 &value) const {
  glUniform3f(glGetUniformLocation(program_, name), value.x, value.y, value.z);
}
