#include "check.h"
#include "common/VariantParams.h"
#include "core/TreeGenerator.h"
#include "io/MeshFile.h"
#include "streaming/AssetCache.h"
#include "streaming/Prefetcher.h"

#include <algorithm>
#include <chrono>
#include <cstdio>
#include <future>
#include <iostream>
#include <unistd.h>

namespace {

TreeParams smallParams(uint32_t seed) {
  TreeParams p;
  p.rules['F'] = "F";
  p.rules['X'] = "F[&X]F[\\\\\\&X]F[////&X]F[||&X]";
  p.iteration = 4;
  p.seed = seed;
  return p;
}

void test_lru_cache() {
  auto m1 = std::make_shared<TreeMeshData>(generateTreeMeshData(smallParams(99)));
  auto m2 = std::make_shared<TreeMeshData>(generateTreeMeshData(smallParams(100)));
  auto m3 = std::make_shared<TreeMeshData>(generateTreeMeshData(smallParams(101)));

  const size_t maxOne = std::max({m1->memoryBytes(), m2->memoryBytes(), m3->memoryBytes()});
  // Budget fits 2 meshes, not 3
  AssetCache cache(maxOne * 2 + 64);
  cache.put("t1", m1);
  cache.put("t2", m2);
  CHECK(cache.entryCount() == 2);
  CHECK(cache.currentBytes() <= cache.maxBytes());

  // Touch t1 so t2 becomes LRU
  MeshPtr out;
  CHECK(cache.get("t1", out));
  CHECK(out == m1);

  // Inserting t3 must evict t2, keeping t1 and t3
  cache.put("t3", m3);
  CHECK(cache.entryCount() == 2);
  CHECK(cache.evictions() == 1);
  CHECK(cache.contains("t1"));
  CHECK(!cache.contains("t2"));
  CHECK(cache.contains("t3"));
}

void test_prefetch_load() {
  TreeMeshData m1 = generateTreeMeshData(smallParams(99));
  const std::string tmpPath = "/tmp/test_prefetch_mesh.bin";
  CHECK(saveMesh(tmpPath, m1));
  {
    Prefetcher prefetcher(true);
    prefetcher.enqueue("t1", tmpPath);
    auto loaded = prefetcher.waitFor("t1");
    CHECK(loaded != nullptr);
    CHECK(*loaded == m1);
    CHECK(prefetcher.completedCount() == 1);
    CHECK(prefetcher.bytesRequested() > 0);
    // Never requested: returns at once instead of waiting.
    CHECK(prefetcher.waitFor("never-requested") == nullptr);
  }
  std::remove(tmpPath.c_str());
}

std::string largeMeshPath(int i) {
  return "/tmp/test_prefetch_large_" + std::to_string(i) + ".bin";
}

// reset() while requests are still queued must return, not deadlock.
void test_reset_with_queued_items() {
  for (int i = 0; i < 6; ++i)
    CHECK(saveMesh(largeMeshPath(i),
                             generateTreeMeshData(makeVariantParams(7, i))));
  Prefetcher pf(false);
  for (int i = 0; i < 6; ++i)
    pf.enqueue("k" + std::to_string(i), largeMeshPath(i));
  auto fut = std::async(std::launch::async, [&] { pf.reset(); });
  if (fut.wait_for(std::chrono::seconds(5)) != std::future_status::ready) {
    std::fprintf(stderr, "CHECK failed: reset() did not return within 5 s "
                         "(deadlock)\n");
    _exit(1); // the deadlocked worker cannot be joined
  }
  CHECK(pf.completedCount() == 0);
  for (int i = 0; i < 6; ++i)
    CHECK(pf.waitFor("k" + std::to_string(i)) == nullptr);
  for (int i = 0; i < 6; ++i)
    std::remove(largeMeshPath(i).c_str());
}

// Finished loads can be drained (so the caller can account for them), and
// readyBytes() reports the memory they hold until then.
void test_drain_ready() {
  TreeMeshData ma = generateTreeMeshData(smallParams(7));
  TreeMeshData mb = generateTreeMeshData(smallParams(8));
  CHECK(saveMesh("/tmp/test_drain_a.bin", ma));
  CHECK(saveMesh("/tmp/test_drain_b.bin", mb));
  Prefetcher pf(false);
  pf.enqueue("a", "/tmp/test_drain_a.bin");
  pf.enqueue("b", "/tmp/test_drain_b.bin");
  auto deadline = std::chrono::steady_clock::now() + std::chrono::seconds(5);
  while (pf.completedCount() < 2 && std::chrono::steady_clock::now() < deadline)
    std::this_thread::sleep_for(std::chrono::milliseconds(1));
  CHECK(pf.completedCount() == 2);
  CHECK(pf.readyBytes() == ma.memoryBytes() + mb.memoryBytes());

  auto items = pf.drainReady();
  CHECK(items.size() == 2);
  for (const auto &[key, mesh] : items) {
    CHECK(key == "a" || key == "b");
    CHECK(*mesh == (key == "a" ? ma : mb));
  }
  CHECK(pf.readyBytes() == 0);
  CHECK(pf.drainReady().empty());
  std::remove("/tmp/test_drain_a.bin");
  std::remove("/tmp/test_drain_b.bin");
}

} // namespace

int main() {
  test_lru_cache();
  test_prefetch_load();
  test_reset_with_queued_items();
  test_drain_ready();
  std::cout << "test_streamer PASSED\n";
  return 0;
}
