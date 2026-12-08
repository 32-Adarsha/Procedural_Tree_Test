#include "check.h"
#include "common/VariantParams.h"
#include "core/LSystem.h"
#include "core/TreeGenerator.h"

#include <cmath>
#include <iostream>

namespace {

bool finite(const glm::vec3 &v) {
  return std::isfinite(v.x) && std::isfinite(v.y) && std::isfinite(v.z);
}

void test_expand_lsystem() {
  std::map<char, std::string> rules = {{'X', "F[X]"}};
  CHECK(expandLSystem("X", rules, 0) == "X");
  CHECK(expandLSystem("X", rules, 2) == "F[F[X]]");
  CHECK(expandLSystem("+X-", rules, 1) == "+F[X]-"); // no rule: copied
  // Over the draw-command cap (2^21 'F's) the result is empty.
  CHECK(expandLSystem("F", {{'F', "FF"}}, 21).empty());
}

// A branch that opens before any 'F' has no ring to continue from; the first
// 'F' after ']' must start a fresh base ring instead of reading an empty one.
void test_branch_before_first_forward() {
  TreeParams p;
  p.axiom = "[X]F";
  p.rules['X'] = "+X";
  p.iteration = 1;
  TreeMeshData m = generateTreeMeshData(p);
  CHECK(m.trunk.vertices.size() == 26); // fresh base ring + next ring
  CHECK(m.trunk.indices.size() == 72);  // 12 segments * 6
  for (unsigned i : m.trunk.indices)
    CHECK(i < 26);
}

// Values from results/bench1_io_verified.csv: fixes must not change the
// benchmark geometry, or old and new results stop being comparable.
void test_benchmark_geometry_unchanged() {
  CHECK(generateTreeMeshData(makeVariantParams(5, 0)).totalVertices() == 21555);
  CHECK(generateTreeMeshData(makeVariantParams(5, 0)).totalTriangles() == 35146);
  CHECK(generateTreeMeshData(makeVariantParams(6, 0)).totalVertices() == 86345);
  CHECK(generateTreeMeshData(makeVariantParams(6, 0)).totalTriangles() == 140646);
  CHECK(generateTreeMeshData(makeVariantParams(7, 19)).totalVertices() == 347047);
  CHECK(generateTreeMeshData(makeVariantParams(7, 19)).totalTriangles() == 564122);
}

void test_mesh_valid() {
  for (int iter : {5, 6}) {
    for (int v : {0, 7, 19}) {
      TreeMeshData m = generateTreeMeshData(makeVariantParams(iter, v));
      for (const MeshBuffers *mb : {&m.trunk, &m.leaves, &m.flowers}) {
        CHECK(mb->indices.size() % 3 == 0);
        for (unsigned i : mb->indices)
          CHECK(i < mb->vertices.size());
        for (const Vertex &vx : mb->vertices)
          CHECK(finite(vx.position) && finite(vx.normal) && finite(vx.color));
      }
    }
  }
}

// Without a cap this expands to 10^12 characters and exhausts memory.
void test_expansion_cap() {
  TreeParams p;
  p.rules['X'] = "XXXXXXXXXX";
  p.iteration = 12;
  CHECK(generateTreeMeshData(p).totalVertices() == 0);
}

// A short string can still describe enormous geometry: "F" -> "FF" doubles the
// branch count each step (2^21 segments, ~1.6 GB of mesh, from 2 MB of text).
void test_geometry_cap() {
  TreeParams p;
  p.axiom = "F";
  p.rules['F'] = "FF";
  p.iteration = 21;
  CHECK(generateTreeMeshData(p).totalVertices() == 0);
}

} // namespace

int main() {
  test_expand_lsystem();
  test_branch_before_first_forward();
  test_benchmark_geometry_unchanged();
  test_mesh_valid();
  test_expansion_cap();
  test_geometry_cap();
  std::cout << "test_generator PASSED\n";
  return 0;
}
