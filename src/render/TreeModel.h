#pragma once

#include "core/Mesh.h"
#include "render/GpuMesh.h"

// A tree on the GPU: trunk, leaves and flowers as three meshes.
// Creating it uploads the data (needs a current OpenGL context).
class TreeModel {
public:
  explicit TreeModel(const TreeMeshData &mesh);
  void draw() const;

private:
  GpuMesh trunk_;
  GpuMesh leaves_;
  GpuMesh flowers_;
};
