#include "OffscreenContext.h"

#include "render/GL.h"

OffscreenContext::OffscreenContext() {
  if (!glfwInit())
    return;
  glfwWindowHint(GLFW_CONTEXT_VERSION_MAJOR, 3);
  glfwWindowHint(GLFW_CONTEXT_VERSION_MINOR, 3);
  glfwWindowHint(GLFW_OPENGL_PROFILE, GLFW_OPENGL_CORE_PROFILE);
  glfwWindowHint(GLFW_OPENGL_FORWARD_COMPAT, GL_TRUE);
  glfwWindowHint(GLFW_VISIBLE, GLFW_FALSE);

  window_ = glfwCreateWindow(64, 64, "bench_ctx", nullptr, nullptr);
  if (window_)
    glfwMakeContextCurrent(window_);
  else
    glfwTerminate();
}

OffscreenContext::~OffscreenContext() {
  if (window_) {
    glfwDestroyWindow(window_);
    glfwTerminate();
  }
}
