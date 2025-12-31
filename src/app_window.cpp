#define GL_SILENCE_DEPRECATION
#define GLFW_INCLUDE_GLCOREARB
#include "../include/Draw.h"
#include "imgui.h"
#include "imgui_impl_glfw.h"
#include "imgui_impl_opengl3.h"
#include <GLFW/glfw3.h>

#include <glm/glm.hpp>
#include <glm/gtc/matrix_transform.hpp>
#include <glm/gtc/type_ptr.hpp>
#include <iostream>
#include <memory>

void framebuffer_size_callback(GLFWwindow *window, int width, int height);
void processInput(GLFWwindow *window);

const char *vertexShaderSource =
    "#version 330 core\n"
    "layout (location = 0) in vec3 aPos;\n"
    "layout (location = 1) in vec3 aColor;\n"
    "layout (location = 2) in vec3 aNormal;\n"
    "uniform mat4 model;\n"
    "out vec3 FragPos;\n"
    "out vec3 Normal;\n"
    "out vec3 Color;\n"
    "void main()\n"
    "{\n"
    "   gl_Position = model * vec4(aPos, 1.0);\n"
    "   FragPos = vec3(model * vec4(aPos, 1.0));\n"
    "   Normal = mat3(transpose(inverse(model))) * aNormal;\n"
    "   Color = aColor;\n"
    "}\0";
const char *fragmentShaderSource =
    "#version 330 core\n"
    "out vec4 FragColor;\n"
    "in vec3 FragPos;\n"
    "in vec3 Normal;\n"
    "in vec3 Color;\n"
    "uniform vec3 lightPos;\n"
    "void main()\n"
    "{\n"
    "   vec3 norm = normalize(Normal);\n"
    "   vec3 lightDir = normalize(lightPos - FragPos);\n"
    "   float diff = max(dot(norm, lightDir), 0.0);\n"
    "   float intensity;\n"
    "   if (diff > 0.95) intensity = 1.0;\n"
    "   else if (diff > 0.5) intensity = 0.7;\n"
    "   else if (diff > 0.25) intensity = 0.4;\n"
    "   else intensity = 0.2;\n"
    "   vec3 result = intensity * Color;\n"
    "   FragColor = vec4(result, 1.0);\n"
    "}\n\0";

int main(void) {
  // 1. Initialize GLFW
  if (!glfwInit())
    return -1;

  // 2. Configure GLFW
  glfwWindowHint(GLFW_CONTEXT_VERSION_MAJOR, 3);
  glfwWindowHint(GLFW_CONTEXT_VERSION_MINOR, 3);
  glfwWindowHint(GLFW_OPENGL_PROFILE, GLFW_OPENGL_CORE_PROFILE);
  glfwWindowHint(GLFW_OPENGL_FORWARD_COMPAT, GL_TRUE); // Required on Mac

  // 3. Create Window
  GLFWwindow *window = glfwCreateWindow(640, 480, "Flower", NULL, NULL);
  if (!window) {
    std::cout << "Failed to create GLFW window" << std::endl;
    glfwTerminate();
    return -1;
  }

  // 4. Make Context Current
  glfwMakeContextCurrent(window);
  glfwSetFramebufferSizeCallback(window, framebuffer_size_callback);

  // Setup Dear ImGui context
  IMGUI_CHECKVERSION();
  ImGui::CreateContext();
  ImGuiIO &io = ImGui::GetIO();
  (void)io;
  io.ConfigFlags |=
      ImGuiConfigFlags_NavEnableKeyboard; // Enable Keyboard Controls
  io.ConfigFlags |=
      ImGuiConfigFlags_NavEnableGamepad; // Enable Gamepad Controls

  // Setup Dear ImGui style
  ImGui::StyleColorsDark();

  // Setup Platform/Renderer backends
  ImGui_ImplGlfw_InitForOpenGL(window, true);
  ImGui_ImplOpenGL3_Init("#version 330");

  // ------------------------------------
  // OPENGL SETUP (Must be after Context)
  // ------------------------------------

  // Build and compile our shader program
  // ------------------------------------

  // Vertex Shader
  unsigned int vertexShader = glCreateShader(GL_VERTEX_SHADER);
  glShaderSource(vertexShader, 1, &vertexShaderSource, NULL);
  glCompileShader(vertexShader);

  int success;
  char infoLog[512];
  glGetShaderiv(vertexShader, GL_COMPILE_STATUS, &success);
  if (!success) {
    glGetShaderInfoLog(vertexShader, 512, NULL, infoLog);
    std::cout << "ERROR::SHADER::VERTEX::COMPILATION_FAILED\n"
              << infoLog << std::endl;
  }

  // Fragment Shader
  unsigned int fragShader = glCreateShader(GL_FRAGMENT_SHADER);
  glShaderSource(fragShader, 1, &fragmentShaderSource, NULL);
  glCompileShader(fragShader);

  glGetShaderiv(fragShader, GL_COMPILE_STATUS, &success);
  if (!success) {
    glGetShaderInfoLog(fragShader, 512, NULL, infoLog);
    std::cout << "ERROR::SHADER::FRAGMENT::COMPILATION_FAILED\n"
              << infoLog << std::endl;
  }

  // Link Shader
  unsigned int shaderProgram = glCreateProgram();
  glAttachShader(shaderProgram, vertexShader);
  glAttachShader(shaderProgram, fragShader);
  glLinkProgram(shaderProgram);
  glGetProgramiv(shaderProgram, GL_LINK_STATUS, &success);
  if (!success) {
    glGetProgramInfoLog(shaderProgram, 512, NULL, infoLog);
    std::cout << "ERROR::SHADER::PROGRAM::LINKING_FAILED\n"
              << infoLog << std::endl;
  }

  glDeleteShader(vertexShader);
  glDeleteShader(fragShader);

  // Set up vertex data (and buffer(s)) and configure vertex attributes
  // ------------------------------------------------------------------
  // Position (3) + Color (3)
  float vertex[] = {
      // Pos              // Color
      -0.5f, -0.5f, 0.0f, 1.0f, 0.0f, 0.0f, // Left
      0.5f,  -0.5f, 0.0f, 0.0f, 1.0f, 0.0f, // Right
      0.0f,  0.5f,  0.0f, 0.0f, 0.0f, 1.0f  // Top
  };

  unsigned int VBO, VAO;
  glGenVertexArrays(1, &VAO);
  glGenBuffers(1, &VBO);

  // Bind the Vertex Array Object first, then bind and set vertex buffer(s), and
  // then configure vertex attributes(s).
  glBindVertexArray(VAO);

  glBindBuffer(GL_ARRAY_BUFFER, VBO);
  glBufferData(GL_ARRAY_BUFFER, sizeof(vertex), vertex, GL_STATIC_DRAW);

  // Position
  glVertexAttribPointer(0, 3, GL_FLOAT, GL_FALSE, 6 * sizeof(float), (void *)0);
  glEnableVertexAttribArray(0);

  // Color
  glVertexAttribPointer(1, 3, GL_FLOAT, GL_FALSE, 6 * sizeof(float),
                        (void *)(3 * sizeof(float)));
  glEnableVertexAttribArray(1);

  // Note that this is allowed, the call to glVertexAttribPointer registered VBO
  // as the vertex attribute's bound vertex buffer object so afterwards we can
  // safely unbind
  glBindBuffer(GL_ARRAY_BUFFER, 0);

  // You can unbind the VAO afterwards so other VAO calls won't accidentally
  // modify this VAO, but this rarely happens. Modifying other VAOs requires a
  // call to glBindVertexArray anyways so we generally don't unbind VAOs (nor
  // VBOs) when it's not directly necessary.
  glBindVertexArray(0);

  // L-System Parameters
  int iterations = 5;
  float angle = 32.5f;
  float length = 0.08f;
  float reductionFactor = 0.5f;
  float leafSize = 0.008f;
  float flowerSize = 0.005f;

  // Create L-System
  std::map<char, std::string> rules;
  // Bonsai-like L-System
  // Using a rule that creates twisted, gnarled branches
  rules['F'] = "F";
  // Balanced 3D growth: Branches distributed at 0, 120, and 240 degrees
  // Using multiple roll characters to sum up to ~120 degrees (4 * 30 = 120)
  rules['X'] = "F[&X]F[\\\\\\&X]F[////&X]F[||&X]";

  char ruleF[128] = "F";
  char ruleX[256] = "F[&X]F[\\\\\\&X]F[////&X]F[||&X]";

  auto lSystem = ShapeFactory::createTree(
      glm::vec3(0.0f, -0.8f, 0.0f), "X", rules, iterations, angle, length,
      0.008f, reductionFactor, leafSize, flowerSize);

  // Render Loop
  // -----------
  while (!glfwWindowShouldClose(window)) {
    // Input
    processInput(window);

    // Start the Dear ImGui frame
    ImGui_ImplOpenGL3_NewFrame();
    ImGui_ImplGlfw_NewFrame();
    ImGui::NewFrame();

    {
      ImGui::Begin("L-System Settings");

      bool changed = false;
      if (ImGui::SliderInt("Iterations", &iterations, 1, 8))
        changed = true;
      if (ImGui::SliderFloat("Angle", &angle, 0.0, 360.0))
        changed = true;
      if (ImGui::SliderFloat("Length", &length, 0.01, 0.2))
        changed = true;
      if (ImGui::SliderFloat("reductionFactor", &reductionFactor, 0.3, 0.9))
        changed = true;
      if (ImGui::SliderFloat("Leaf Size", &leafSize, 0.001, 0.03))
        changed = true;
      if (ImGui::SliderFloat("Flower Size", &flowerSize, 0.001, 0.03))
        changed = true;

      if (ImGui::InputText("Rule F", ruleF, sizeof(ruleF)))
        changed = true;
      if (ImGui::InputText("Rule X", ruleX, sizeof(ruleX)))
        changed = true;

      if (changed) {
        rules['F'] = ruleF;
        rules['X'] = ruleX;
        lSystem = ShapeFactory::createTree(
            glm::vec3(0.0f, -0.8f, 0.0f), "X", rules, iterations, angle, length,
            0.008f, reductionFactor, leafSize, flowerSize);
      }

      ImGui::Text("Application average %.3f ms/frame (%.1f FPS)",
                  1000.0f / ImGui::GetIO().Framerate, ImGui::GetIO().Framerate);
      ImGui::End();
    }

    ImGui::Render();

    int display_w, display_h;
    glfwGetFramebufferSize(window, &display_w, &display_h);
    glViewport(0, 0, display_w, display_h);

    glClearColor(0.2f, 0.3f, 0.3f, 1.0f);
    glClear(GL_COLOR_BUFFER_BIT);

    glUseProgram(shaderProgram);

    glm::mat4 model = glm::mat4(1.0f);
    model =
        glm::rotate(model, (float)glfwGetTime(), glm::vec3(0.0f, 1.0f, 0.0f));
    unsigned int modelLoc = glGetUniformLocation(shaderProgram, "model");
    glUniformMatrix4fv(modelLoc, 1, GL_FALSE, glm::value_ptr(model));

    unsigned int lightPosLoc = glGetUniformLocation(shaderProgram, "lightPos");
    glUniform3f(lightPosLoc, 1.0f, 1.0f, 2.0f); // Light source at (1,1,2)

    if (lSystem)
      lSystem->draw();

    ImGui_ImplOpenGL3_RenderDrawData(ImGui::GetDrawData());

    glfwSwapBuffers(window);
    glfwPollEvents();
  }

  ImGui_ImplOpenGL3_Shutdown();
  ImGui_ImplGlfw_Shutdown();
  ImGui::DestroyContext();

  glDeleteVertexArrays(1, &VAO);
  glDeleteBuffers(1, &VBO);
  glDeleteProgram(shaderProgram);

  glfwTerminate();
  return 0;
}

void processInput(GLFWwindow *window) {
  if (glfwGetKey(window, GLFW_KEY_ESCAPE) == GLFW_PRESS)
    glfwSetWindowShouldClose(window, true);
}

void framebuffer_size_callback(GLFWwindow *window, int width, int height) {
  glViewport(0, 0, width, height);
}
