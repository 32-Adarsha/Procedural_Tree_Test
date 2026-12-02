#include "AssetStreamer.h"
#include "TreeMeshData.h"

#include <cassert>
#include <cstdio>
#include <iostream>

int main() {
  TreeParams p;
  p.rules['F'] = "F";
  p.rules['X'] = "F[&X]F[\\\\\\&X]F[////&X]F[||&X]";
  p.iteration = 4;
  p.seed = 99;

  auto m1 = std::make_shared<TreeMeshData>(generateTreeMeshData(p));
  p.seed = 100;
  auto m2 = std::make_shared<TreeMeshData>(generateTreeMeshData(p));
  p.seed = 101;
  auto m3 = std::make_shared<TreeMeshData>(generateTreeMeshData(p));

  const size_t maxOne = std::max({m1->memoryBytes(), m2->memoryBytes(), m3->memoryBytes()});
  // Budget fits 2 meshes, not 3
  AssetCache cache(maxOne * 2 + 64);
  cache.put("t1", m1);
  cache.put("t2", m2);
  assert(cache.entryCount() == 2);
  assert(cache.currentBytes() <= cache.maxBytes());

  // Touch t1 so t2 becomes LRU
  std::shared_ptr<const TreeMeshData> out;
  assert(cache.get("t1", out));
  assert(out == m1);

  // Inserting t3 must evict t2, keeping t1 and t3
  cache.put("t3", m3);
  assert(cache.entryCount() == 2);
  assert(cache.evictions() == 1);
  assert(cache.contains("t1"));
  assert(!cache.contains("t2"));
  assert(cache.contains("t3"));

  // Test BackgroundPrefetcher
  const std::string tmpPath = "/tmp/test_prefetch_mesh.bin";
  assert(saveTreeMeshBinary(tmpPath, *m1));

  {
    BackgroundPrefetcher prefetcher(true);
    prefetcher.enqueue("t1", tmpPath);
    auto loaded = prefetcher.waitFor("t1");
    assert(loaded != nullptr);
    assert(*loaded == *m1);
    assert(prefetcher.completedCount() == 1);
    assert(prefetcher.bytesRequested() > 0);
  }

  std::remove(tmpPath.c_str());
  std::cout << "test_streamer PASSED\n";
  return 0;
}
