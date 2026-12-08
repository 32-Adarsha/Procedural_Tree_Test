#pragma once

struct GLFWwindow;

// The viewer's window: GLFW with an OpenGL 3.3 core context, plus Dear ImGui
// for the settings panel. Esc closes it.
class AppWindow {
public:
  AppWindow(int width, int height, const char *title);
  ~AppWindow();

  AppWindow(const AppWindow &) = delete;
  AppWindow &operator=(const AppWindow &) = delete;

  // False if the window could not be created.
  bool isOpen() const { return window_ != nullptr; }
  bool shouldClose() const;

  // Call at the start of every frame: handles input, starts a new ImGui
  // frame and sets the viewport to the window size.
  void beginFrame();
  // Call at the end of every frame: draws the ImGui widgets on top of the
  // scene and shows the frame.
  void endFrame();

private:
  GLFWwindow *window_ = nullptr;
};
