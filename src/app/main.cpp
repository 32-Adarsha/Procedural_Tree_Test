// Interactive viewer: shows an L-system tree that slowly rotates, with a
// panel to change the parameters. The tree is regenerated on every change.

#include "app/AppWindow.h"
#include "app/SettingsPanel.h"
#include "app/TreeShader.h"
#include "core/TreeGenerator.h"
#include "render/GL.h"
#include "render/Shader.h"
#include "render/TreeModel.h"

#include <glm/gtc/matrix_transform.hpp>
#include <memory>

int main() {
  AppWindow window(640, 480, "Flower");
  if (!window.isOpen())
    return -1;

  // Everything below uses OpenGL, so it is destroyed before the window.
  Shader shader(kTreeVertexShader, kTreeFragmentShader);
  TreeSettings settings;
  auto tree =
      std::make_unique<TreeModel>(generateTreeMeshData(settings.toParams()));

  while (!window.shouldClose()) {
    window.beginFrame();

    if (drawSettingsPanel(settings))
      tree = std::make_unique<TreeModel>(
          generateTreeMeshData(settings.toParams()));

    glClearColor(0.2f, 0.3f, 0.3f, 1.0f);
    glClear(GL_COLOR_BUFFER_BIT);

    // Spin around the vertical axis, one radian per second.
    glm::mat4 model = glm::rotate(glm::mat4(1.0f),
                                  static_cast<float>(glfwGetTime()),
                                  glm::vec3(0.0f, 1.0f, 0.0f));
    shader.use();
    shader.setMat4("model", model);
    shader.setVec3("lightPos", glm::vec3(1.0f, 1.0f, 2.0f));
    tree->draw();

    window.endFrame();
  }
  return 0;
}
