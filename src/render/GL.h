#pragma once

// Include this instead of <GLFW/glfw3.h>. On macOS it brings in the OpenGL
// 3.3 core profile functions and hides the "OpenGL is deprecated" warnings.
#define GL_SILENCE_DEPRECATION
#define GLFW_INCLUDE_GLCOREARB
#include <GLFW/glfw3.h>
