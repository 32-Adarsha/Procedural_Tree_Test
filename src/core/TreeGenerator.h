#pragma once

#include "core/Mesh.h"
#include "core/TreeParams.h"

// Grows a tree from an L-system with a 3D turtle and returns its mesh.
// Runs on the CPU only (no OpenGL), so it is safe to call from any thread.
// Returns an empty mesh if the L-system is too large (see core/LSystem.h).
//
// Turtle commands:
//   F  draw a branch segment       f  move without drawing
//   +  turn left   -  turn right   &  pitch down   ^  pitch up
//   \  roll left   /  roll right   |  turn around
//   [  start a branch (thinner, shorter)   ]  return to where it started
//   X  maybe add a leaf (60%) or flower (10%)
TreeMeshData generateTreeMeshData(const TreeParams &params);
