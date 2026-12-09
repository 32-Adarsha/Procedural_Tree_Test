#include "app/SettingsPanel.h"

#include "imgui.h"

TreeParams TreeSettings::toParams() const {
  TreeParams p = params;
  p.rules['F'] = ruleF;
  p.rules['X'] = ruleX;
  return p;
}

bool drawSettingsPanel(TreeSettings &settings) {
  TreeParams &p = settings.params;
  bool changed = false;

  ImGui::Begin("L-System Settings");
  // |= (not ||) so every widget is drawn even after one has changed.
  changed |= ImGui::SliderInt("Iterations", &p.iteration, 1, 8);
  changed |= ImGui::SliderFloat("Angle", &p.angle, 0.0f, 360.0f);
  changed |= ImGui::SliderFloat("Length", &p.length, 0.01f, 0.2f);
  changed |= ImGui::SliderFloat("reductionFactor", &p.reductionFactor, 0.3f, 0.9f);
  changed |= ImGui::SliderFloat("Leaf Size", &p.leafSize, 0.001f, 0.03f);
  changed |= ImGui::SliderFloat("Flower Size", &p.flowerSize, 0.001f, 0.03f);
  changed |= ImGui::InputText("Rule F", settings.ruleF, sizeof(settings.ruleF));
  changed |= ImGui::InputText("Rule X", settings.ruleX, sizeof(settings.ruleX));

  float fps = ImGui::GetIO().Framerate;
  ImGui::Text("Application average %.3f ms/frame (%.1f FPS)", 1000.0f / fps, fps);
  ImGui::End();

  return changed;
}
