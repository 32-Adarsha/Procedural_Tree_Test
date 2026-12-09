#include "check.h"
#include "core/TreeGenerator.h"
#include "io/MeshFile.h"

#include <cstdint>
#include <cstdio>
#include <iostream>

namespace {

TreeParams testParams() {
  TreeParams params;
  params.rules['F'] = "F";
  params.rules['X'] = "F[&X]F[\\\\\\&X]F[////&X]F[||&X]";
  params.iteration = 5;
  params.seed = 12345;
  return params;
}

// Writes a .tmesh header (magic "TREE", version 1) with the given six counts,
// followed by `extraBytes` zero bytes.
void writeHeader(const std::string &path, const uint64_t (&counts)[6],
                 size_t extraBytes) {
  FILE *f = std::fopen(path.c_str(), "wb");
  const uint32_t magicVersion[2] = {0x54524545, 1};
  std::fwrite(magicVersion, sizeof(magicVersion), 1, f);
  std::fwrite(counts, sizeof(counts), 1, f);
  for (size_t i = 0; i < extraBytes; ++i)
    std::fputc(0, f);
  std::fclose(f);
}

void test_round_trip() {
  TreeMeshData generated1 = generateTreeMeshData(testParams());
  TreeMeshData generated2 = generateTreeMeshData(testParams());
  CHECK(generated1 == generated2);
  CHECK(generated1.totalVertices() > 0);
  CHECK(generated1.totalTriangles() > 0);

  const std::string tmpPath = "/tmp/test_tree_mesh.bin";
  CHECK(saveMesh(tmpPath, generated1));

  TreeMeshData loadedCached;
  CHECK(loadMesh(tmpPath, loadedCached, false));
  CHECK(generated1 == loadedCached);

  TreeMeshData loadedNoCache;
  CHECK(loadMesh(tmpPath, loadedNoCache, true));
  CHECK(generated1 == loadedNoCache);

  std::remove(tmpPath.c_str());
  std::cout << "round trip OK (vertices=" << generated1.totalVertices()
            << ", triangles=" << generated1.totalTriangles()
            << ", bytes=" << generated1.memoryBytes() << ")\n";
}

// The benchmark's split loaders (allocate, then read) and the timed loader
// must give the same mesh as a plain load.
void test_split_and_timed_load() {
  TreeMeshData generated = generateTreeMeshData(testParams());
  const std::string path = "/tmp/test_tree_mesh_split.bin";
  CHECK(saveMesh(path, generated));

  size_t memoryBytes = 0;
  CHECK(readMeshSize(path, memoryBytes));
  CHECK(memoryBytes == generated.memoryBytes());

  TreeMeshData split;
  double allocationMs = -1.0, readMs = -1.0;
  CHECK(allocateFromHeader(path, split, allocationMs));
  CHECK(split.totalVertices() == generated.totalVertices());
  CHECK(readIntoAllocated(path, split, false, readMs));
  CHECK(split == generated);
  CHECK(allocationMs >= 0.0 && readMs >= 0.0);

  TreeMeshData timed;
  LoadTimes times;
  CHECK(loadMeshTimed(path, timed, true, times));
  CHECK(timed == generated);
  CHECK(times.totalMs >= times.allocationMs + times.readMs);

  // Reading into buffers of the wrong size must fail instead of overflowing.
  TreeMeshData wrongSize;
  CHECK(!readIntoAllocated(path, wrongSize, false, readMs));
  std::remove(path.c_str());
}

// A header claiming 2^40 vertices must be rejected before any allocation.
void test_huge_counts_rejected() {
  const std::string path = "/tmp/test_tree_mesh_huge.bin";
  writeHeader(path, {uint64_t{1} << 40, 0, 0, 0, 0, 0}, 0);
  TreeMeshData d;
  size_t mem = 0;
  double ms = 0.0;
  CHECK(!loadMesh(path, d, false));
  CHECK(!readMeshSize(path, mem));
  CHECK(!allocateFromHeader(path, d, ms));
  std::remove(path.c_str());
}

// Counts whose byte size overflows 64 bits must not wrap around to a match.
// (UINT64_MAX / 36 + 1) * 36 wraps to 20, so with 20 bytes after the header
// a size check without overflow protection would accept this file.
void test_overflowing_counts_rejected() {
  const std::string path = "/tmp/test_tree_mesh_overflow.bin";
  writeHeader(path, {UINT64_MAX / 36 + 1, 0, 0, 0, 0, 0}, 20);
  TreeMeshData d;
  CHECK(!loadMesh(path, d, false));
  std::remove(path.c_str());
}

void test_trailing_bytes_rejected() {
  const std::string path = "/tmp/test_tree_mesh_trailing.bin";
  CHECK(saveMesh(path, generateTreeMeshData(testParams())));
  FILE *f = std::fopen(path.c_str(), "ab");
  std::fputc(0, f);
  std::fclose(f);
  TreeMeshData d;
  CHECK(!loadMesh(path, d, false));
  std::remove(path.c_str());
}

} // namespace

int main() {
  test_round_trip();
  test_split_and_timed_load();
  test_huge_counts_rejected();
  test_overflowing_counts_rejected();
  test_trailing_bytes_rejected();
  std::cout << "test_mesh_io PASSED\n";
  return 0;
}
