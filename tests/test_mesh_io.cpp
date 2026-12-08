#include "TreeMeshData.h"

#include "check.h"
#include <cstdio>
#include <iostream>

int main() {
  TreeParams params;
  params.rules['F'] = "F";
  params.rules['X'] = "F[&X]F[\\\\\\&X]F[////&X]F[||&X]";
  params.iteration = 5;
  params.seed = 12345;

  TreeMeshData generated1 = generateTreeMeshData(params);
  TreeMeshData generated2 = generateTreeMeshData(params);
  CHECK(generated1 == generated2);
  CHECK(generated1.totalVertices() > 0);
  CHECK(generated1.totalTriangles() > 0);

  const std::string tmpPath = "/tmp/test_tree_mesh.bin";
  CHECK(saveTreeMeshBinary(tmpPath, generated1));

  TreeMeshData loadedCached;
  CHECK(loadTreeMeshBinary(tmpPath, loadedCached, false));
  CHECK(generated1 == loadedCached);

  TreeMeshData loadedNoCache;
  CHECK(loadTreeMeshBinary(tmpPath, loadedNoCache, true));
  CHECK(generated1 == loadedNoCache);

  std::remove(tmpPath.c_str());
  std::cout << "test_mesh_io PASSED (vertices=" << generated1.totalVertices()
            << ", triangles=" << generated1.totalTriangles()
            << ", bytes=" << generated1.memoryBytes() << ")\n";
  return 0;
}
