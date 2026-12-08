#pragma once

struct GLFWwindow;

// A hidden 64x64 window that exists only to give us an OpenGL context, so
// the GPU upload can be timed. ok() is false if there is no display (for
// example over SSH); GPU times are then reported as NaN.
class OffscreenContext {
public:
  OffscreenContext();
  ~OffscreenContext();

  OffscreenContext(const OffscreenContext &) = delete;
  OffscreenContext &operator=(const OffscreenContext &) = delete;

  bool ok() const { return window_ != nullptr; }

private:
  GLFWwindow *window_ = nullptr;
};
