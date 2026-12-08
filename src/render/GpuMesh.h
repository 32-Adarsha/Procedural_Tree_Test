#pragma once

#include "core/Mesh.h"

// A mesh uploaded to the GPU (vertex array + vertex and index buffers).
// Needs a current OpenGL context when created, drawn and destroyed.
class GpuMesh {
public:
  explicit GpuMesh(const MeshBuffers &mesh);
  ~GpuMesh();

  // Owns OpenGL objects, so it cannot be copied.
  GpuMesh(const GpuMesh &) = delete;
  GpuMesh &operator=(const GpuMesh &) = delete;

  void draw() const;

private:
  unsigned int vao_ = 0;
  unsigned int vbo_ = 0;
  unsigned int ebo_ = 0;
  int indexCount_ = 0;
};
