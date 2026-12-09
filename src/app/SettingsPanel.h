#pragma once

#include "core/TreeParams.h"

// What the user can change in the viewer's "L-System Settings" panel.
struct TreeSettings {
  TreeParams params; // edited by the sliders
  // Text boxes for the two rules (ImGui edits plain char buffers).
  char ruleF[128] = "F";
  char ruleX[256] = "F[&X]F[\\\\\\&X]F[////&X]F[||&X]";

  // The params with the rules taken from the text boxes.
  TreeParams toParams() const;
};

// Draws the settings panel. Returns true if the user changed anything, so
// the tree has to be regenerated.
bool drawSettingsPanel(TreeSettings &settings);
