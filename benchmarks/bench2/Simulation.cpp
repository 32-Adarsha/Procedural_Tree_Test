#include "Simulation.h"

#include "CameraPath.h"
#include "common/Stats.h"
#include "common/Timer.h"
#include "io/MeshFile.h"
#include "streaming/AssetCache.h"
#include "streaming/Prefetcher.h"

#include <algorithm>
#include <numeric>
#include <thread>
#include <vector>

namespace {

const double kStallMs = 33.0; // slower than ~30 FPS
const double kBytesPerMB = 1024.0 * 1024.0;

// Gets one tree for the current frame: from the cache if possible, else
// from the prefetcher (waiting if it is still loading), else loads it now.
// Time spent waiting is added to waitMs; bytes loaded here to syncBytes.
MeshPtr acquireAsset(const Asset &asset, AssetCache &cache,
                     Prefetcher &prefetcher, bool usePrefetch, bool noCache,
                     double &waitMs, uint64_t &syncBytes) {
  MeshPtr mesh;
  if (cache.get(asset.key, mesh))
    return mesh;

  waitMs += timeMs([&] {
    if (usePrefetch)
      mesh = prefetcher.waitFor(asset.key);
    if (!mesh) {
      auto loaded = std::make_shared<TreeMeshData>();
      syncBytes += asset.fileBytes;
      if (loadMesh(asset.path, *loaded, noCache))
        mesh = std::move(loaded);
    }
  });
  return mesh;
}

} // namespace

RunMetrics runSimulation(const Dataset &dataset, size_t budgetBytes,
                         const BenchConfig &config, const Options &options) {
  const auto &regions = dataset.regions;
  const bool usePrefetch = config.prefetch != PrefetchMode::None;

  AssetCache cache(budgetBytes);
  Prefetcher prefetcher(config.cold);
  CameraPath camera(config.movement, static_cast<int>(regions.size()));

  std::vector<double> frameTimes;
  double totalWait = 0.0;
  int stalls = 0;
  size_t peakMemory = 0;
  uint64_t syncBytes = 0;
  std::string failedPath;

  for (int visit = 0; visit < options.visits; ++visit) {
    if (visit > 0)
      camera.move();
    const auto &region = regions[camera.region()];
    std::vector<int> predicted = camera.predictNext(config.prefetch);

    for (int frame = 0; frame < options.framesPerRegion; ++frame) {
      double frameWait = 0.0;
      double frameMs = timeMs([&] {
        // Finished prefetches join the LRU cache, so prefetching competes
        // for the same memory budget as on-demand loading.
        for (auto &[key, mesh] : prefetcher.drainReady())
          cache.put(key, mesh);

        for (const Asset &asset : region) {
          MeshPtr mesh = acquireAsset(asset, cache, prefetcher, usePrefetch,
                                      config.cold, frameWait, syncBytes);
          if (!mesh) {
            failedPath = asset.path;
            return;
          }
          cache.put(asset.key, mesh);
        }

        // Ask for the next region's trees once, on the first frame here.
        if (frame == 0) {
          for (int next : predicted)
            for (const Asset &asset : regions[next])
              if (!cache.contains(asset.key))
                prefetcher.enqueue(asset.key, asset.path);
        }

        if (options.frameWorkMs > 0)
          std::this_thread::sleep_for(
              std::chrono::milliseconds(options.frameWorkMs));
      });

      if (!failedPath.empty()) {
        RunMetrics failed;
        failed.failedPath = failedPath;
        return failed;
      }
      // Meshes that finished during the frame wait outside the cache until
      // the next frame, so they count towards the peak too.
      peakMemory = std::max(peakMemory,
                            cache.currentBytes() + prefetcher.readyBytes());
      frameTimes.push_back(frameMs);
      totalWait += frameWait;
      if (frameMs > kStallMs)
        ++stalls;
    }
  }

  RunMetrics m;
  m.waitMs = totalWait;
  m.avgFrameMs = std::accumulate(frameTimes.begin(), frameTimes.end(), 0.0) /
                 frameTimes.size();
  m.p95FrameMs = percentile95(frameTimes);
  m.stalls = stalls;
  m.peakMemMB = peakMemory / kBytesPerMB;
  m.requestedMB = (syncBytes + prefetcher.bytesRequested()) / kBytesPerMB;
  return m;
}
