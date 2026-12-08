#include "AssetStreamer.h"
#include "TreeMeshData.h"
#include "helper.h"

#include <algorithm>
#include <filesystem>
#include <fstream>
#include <iomanip>
#include <iostream>
#include <numeric>
#include <random>
#include <string>
#include <thread>
#include <utility>
#include <vector>

namespace fs = std::filesystem;

namespace {

enum class Movement { Sequential, Random, GridWalk };
enum class PrefetchMode { None, Directional, Neighbor4 };

struct AssetEntry {
  std::string key, path;
  uint64_t fileBytes = 0;
  size_t memBytes = 0;
};

struct RunMetrics {
  double waitMs = 0, avgFrameMs = 0, p95FrameMs = 0;
  double stallsGt33 = 0, peakCacheMB = 0, requestedMB = 0;
};

struct BenchConfig {
  std::string cacheMode, movementName, methodName;
  bool noCache;
  Movement movement;
  PrefetchMode prefetch;
};

// 1. Load metadata for all 20 regions using header-only inspection (no full load)
bool loadRegions(const std::string &dir, int numRegions,
                 std::vector<std::vector<AssetEntry>> &regions,
                 size_t &totalBytes) {
  regions.assign(numRegions, {});
  totalBytes = 0;
  for (int r = 0; r < numRegions; ++r) {
    for (const char *tier : {"small", "medium", "large"}) {
      AssetEntry e{std::string(tier) + "_v" + std::to_string(r), ""};
      e.path = dir + "/" + e.key + ".tmesh";
      if (!fs::exists(e.path) || !inspectTreeMeshHeader(e.path, e.memBytes)) {
        std::cerr << "Missing/invalid mesh header: " << e.path << "\n";
        return false;
      }
      e.fileBytes = fs::file_size(e.path);
      totalBytes += e.memBytes;
      regions[r].push_back(std::move(e));
    }
  }
  return true;
}

void warmDataset(const std::vector<std::vector<AssetEntry>> &regions) {
  TreeMeshData tmp;
  for (const auto &reg : regions) {
    for (const auto &asset : reg) {
      loadTreeMeshBinary(asset.path, tmp, false);
    }
  }
}

// 2. 2D Grid helpers (5 x 4 = 20 regions)
std::vector<int> gridNeighbors(int region, int cols, int rows) {
  int x = region % cols, y = region / cols;
  std::vector<int> out;
  const int dx[4] = {1, -1, 0, 0}, dy[4] = {0, 0, 1, -1};
  for (int i = 0; i < 4; ++i) {
    int nx = x + dx[i], ny = y + dy[i];
    if (nx >= 0 && nx < cols && ny >= 0 && ny < rows)
      out.push_back(ny * cols + nx);
  }
  return out;
}

int stepGridWalk(int region, int &dx, int &dy, int cols, int rows,
                 std::mt19937 &rng) {
  int x = region % cols, y = region / cols;
  int nx = x + dx, ny = y + dy;
  bool canContinue = (nx >= 0 && nx < cols && ny >= 0 && ny < rows);
  std::uniform_int_distribution<int> pct(0, 99);

  // Continue straight ~60% of the time if in bounds; otherwise turn to a neighbor
  if (canContinue && pct(rng) < 60) {
    return ny * cols + nx;
  }

  auto neighbors = gridNeighbors(region, cols, rows);
  std::uniform_int_distribution<size_t> pick(0, neighbors.size() - 1);
  int next = neighbors[pick(rng)];
  dx = (next % cols) - x;
  dy = (next / cols) - y;
  return next;
}

std::vector<int> predictRegions(const BenchConfig &cfg, int region, int dx,
                                int dy, int cols, int rows, int nRegions) {
  if (cfg.prefetch == PrefetchMode::None)
    return {};
  if (cfg.prefetch == PrefetchMode::Neighbor4)
    return gridNeighbors(region, cols, rows);

  // Directional prefetch
  if (cfg.movement == Movement::GridWalk) {
    int nx = (region % cols) + dx, ny = (region / cols) + dy;
    if (nx >= 0 && nx < cols && ny >= 0 && ny < rows)
      return {ny * cols + nx};
    return {};
  }
  return {(region + 1) % nRegions};
}

// 3. Acquire one asset from cache, prefetcher, or synchronous SSD load
std::shared_ptr<const TreeMeshData>
acquireAsset(const AssetEntry &asset, AssetCache &cache,
             BackgroundPrefetcher &prefetcher, bool usePrefetch, bool noCache,
             double &waitMs, uint64_t &syncBytes) {
  std::shared_ptr<const TreeMeshData> mesh;
  if (cache.get(asset.key, mesh))
    return mesh;

  waitMs += timeMs([&] {
    if (usePrefetch) {
      mesh = prefetcher.takeReady(asset.key);
      if (!mesh)
        mesh = prefetcher.waitFor(asset.key);
    }
    if (!mesh) {
      auto loaded = std::make_shared<TreeMeshData>();
      syncBytes += asset.fileBytes;
      if (loadTreeMeshBinary(asset.path, *loaded, noCache))
        mesh = std::move(loaded);
    }
  });
  return mesh;
}

// 4. Run one full camera-streaming simulation
RunMetrics runSimulation(const std::vector<std::vector<AssetEntry>> &regions,
                         size_t cacheBudget, const BenchConfig &cfg,
                         int framesPerRegion, int visits, int frameWorkMs) {
  const int nRegions = static_cast<int>(regions.size());
  const int cols = 5, rows = std::max(1, nRegions / cols);
  AssetCache cache(cacheBudget);
  BackgroundPrefetcher prefetcher(cfg.noCache);
  std::mt19937 rng(42);
  std::uniform_int_distribution<int> dist(0, nRegions - 1);

  std::vector<double> frameTimes;
  frameTimes.reserve(visits * framesPerRegion);
  double totalWait = 0.0;
  int stalls = 0, region = 0, dx = 1, dy = 0;
  size_t peakCache = 0;
  uint64_t syncBytes = 0;
  const bool usePrefetch = (cfg.prefetch != PrefetchMode::None);

  for (int v = 0; v < visits; ++v) {
    if (v > 0) {
      if (cfg.movement == Movement::Sequential)
        region = (region + 1) % nRegions;
      else if (cfg.movement == Movement::Random)
        region = dist(rng);
      else
        region = stepGridWalk(region, dx, dy, cols, rows, rng);
    }

    auto predicted = predictRegions(cfg, region, dx, dy, cols, rows, nRegions);

    for (int f = 0; f < framesPerRegion; ++f) {
      double frameWait = 0.0;
      double frameMs = timeMs([&] {
        for (const auto &asset : regions[region]) {
          if (auto mesh = acquireAsset(asset, cache, prefetcher, usePrefetch,
                                       cfg.noCache, frameWait, syncBytes)) {
            cache.put(asset.key, mesh);
            peakCache = std::max(peakCache, cache.currentBytes());
          }
        }
        if (usePrefetch && f == 0) {
          for (int nextReg : predicted)
            for (const auto &next : regions[nextReg])
              if (!cache.contains(next.key))
                prefetcher.enqueue(next.key, next.path);
        }
        if (frameWorkMs > 0)
          std::this_thread::sleep_for(std::chrono::milliseconds(frameWorkMs));
      });

      frameTimes.push_back(frameMs);
      totalWait += frameWait;
      if (frameMs > 33.0)
        ++stalls;
    }
  }

  double avg = std::accumulate(frameTimes.begin(), frameTimes.end(), 0.0) /
               frameTimes.size();
  return {totalWait,
          avg,
          percentile95(frameTimes),
          static_cast<double>(stalls),
          static_cast<double>(peakCache) / (1024.0 * 1024.0),
          static_cast<double>(syncBytes + prefetcher.bytesRequested()) /
              (1024.0 * 1024.0)};
}

} // namespace

// 5. CLI, 14-config sweep, and CSV/console output
int main(int argc, char **argv) {
  std::string dataDir = "bench_data", outCsv = "results/bench2_io_isolated.csv";
  std::string onlyMode = "all";
  int numRegions = 20, visits = 30, framesPerRegion = 4, frameWorkMs = 10, runs = 5;
  bool allowUnoptimized = false;
  for (int i = 1; i < argc; ++i) {
    std::string a = argv[i];
    bool hasValue = i + 1 < argc;
    if (a == "--allow-unoptimized")
      allowUnoptimized = true;
    else if (a == "--data-dir" && hasValue)
      dataDir = argv[++i];
    else if (a == "--out" && hasValue)
      outCsv = argv[++i];
    else if (a == "--only" && hasValue)
      onlyMode = argv[++i];
    else if (a == "--regions" && hasValue)
      numRegions = std::stoi(argv[++i]);
    else if (a == "--visits" && hasValue)
      visits = std::stoi(argv[++i]);
    else if (a == "--frames-per-region" && hasValue)
      framesPerRegion = std::stoi(argv[++i]);
    else if (a == "--frame-work-ms" && hasValue)
      frameWorkMs = std::stoi(argv[++i]);
    else if (a == "--runs" && hasValue)
      runs = std::stoi(argv[++i]);
  }

  if (!kOptimizedBuild && !allowUnoptimized) {
    std::cerr << kUnoptimizedMessage;
    return 2;
  }

  std::vector<std::vector<AssetEntry>> regions;
  size_t totalBytes = 0;
  if (!loadRegions(dataDir, numRegions, regions, totalBytes))
    return 1;
  const size_t cacheBudget = totalBytes / 4; // 25% dataset cache budget

  if (fs::path(outCsv).has_parent_path())
    fs::create_directories(fs::path(outCsv).parent_path());

  std::ofstream csv(outCsv);
  csv << "cache_mode,movement,method,wait_ms_mean,wait_ms_std,"
         "avg_frame_ms_mean,avg_frame_ms_std,p95_frame_ms_mean,p95_frame_ms_std,"
         "stalls_gt33ms_mean,stalls_gt33ms_std,peak_cache_mb_mean,bytes_requested_mb_mean\n";

  std::cout << std::fixed << std::setprecision(2)
            << "=== Benchmark 2: On-Demand vs. Prefetching ===\n"
            << "Total Dataset: " << (totalBytes / (1024.0 * 1024.0))
            << " MB | Cache Budget (25%): " << (cacheBudget / (1024.0 * 1024.0))
            << " MB | Runs: " << runs << "\n\n";

  const std::vector<BenchConfig> configs = {
      // Original Sequential vs. Random
      {"cold_nocache", "sequential", "on_demand", true, Movement::Sequential, PrefetchMode::None},
      {"cold_nocache", "sequential", "prefetch", true, Movement::Sequential, PrefetchMode::Directional},
      {"cold_nocache", "random", "on_demand", true, Movement::Random, PrefetchMode::None},
      {"cold_nocache", "random", "prefetch", true, Movement::Random, PrefetchMode::Directional},
      {"warm_pagecache", "sequential", "on_demand", false, Movement::Sequential, PrefetchMode::None},
      {"warm_pagecache", "sequential", "prefetch", false, Movement::Sequential, PrefetchMode::Directional},
      {"warm_pagecache", "random", "on_demand", false, Movement::Random, PrefetchMode::None},
      {"warm_pagecache", "random", "prefetch", false, Movement::Random, PrefetchMode::Directional},
      // 2D Grid Walk (5x4): On-Demand vs. Directional vs. 4-Neighbor Prefetch
      {"cold_nocache", "grid_walk", "on_demand", true, Movement::GridWalk, PrefetchMode::None},
      {"cold_nocache", "grid_walk", "directional", true, Movement::GridWalk, PrefetchMode::Directional},
      {"cold_nocache", "grid_walk", "neighbor_4", true, Movement::GridWalk, PrefetchMode::Neighbor4},
      {"warm_pagecache", "grid_walk", "on_demand", false, Movement::GridWalk, PrefetchMode::None},
      {"warm_pagecache", "grid_walk", "directional", false, Movement::GridWalk, PrefetchMode::Directional},
      {"warm_pagecache", "grid_walk", "neighbor_4", false, Movement::GridWalk, PrefetchMode::Neighbor4},
  };

  bool warmed = false;
  for (const auto &cfg : configs) {
    if (onlyMode == "cold" && !cfg.noCache)
      continue;
    if (onlyMode == "warm" && cfg.noCache)
      continue;
    if (!cfg.noCache && !warmed) {
      warmDataset(regions);
      warmed = true;
    }

    std::vector<double> waits, avgs, p95s, stalls, caches, reqs;
    for (int r = 0; r < runs; ++r) {
      auto m = runSimulation(regions, cacheBudget, cfg, framesPerRegion, visits,
                             frameWorkMs);
      waits.push_back(m.waitMs);
      avgs.push_back(m.avgFrameMs);
      p95s.push_back(m.p95FrameMs);
      stalls.push_back(m.stallsGt33);
      caches.push_back(m.peakCacheMB);
      reqs.push_back(m.requestedMB);
    }

    auto w = computeStats(waits), a = computeStats(avgs), p = computeStats(p95s),
         s = computeStats(stalls), c = computeStats(caches), q = computeStats(reqs);

    csv << cfg.cacheMode << "," << cfg.movementName << "," << cfg.methodName << ","
        << w.mean << "," << w.stddev << "," << a.mean << "," << a.stddev << ","
        << p.mean << "," << p.stddev << "," << s.mean << "," << s.stddev << ","
        << c.mean << "," << q.mean << "\n";

    std::cout << "[" << cfg.cacheMode << " | " << cfg.movementName << " | " << cfg.methodName << "]\n"
              << "  Wait Time    : " << w.mean << " +/- " << w.stddev << " ms\n"
              << "  Avg Frame    : " << a.mean << " +/- " << a.stddev << " ms\n"
              << "  P95 Frame    : " << p.mean << " +/- " << p.stddev << " ms\n"
              << "  Stalls >33ms : " << s.mean << " +/- " << s.stddev << "\n"
              << "  Peak Cache   : " << c.mean << " MB | Requested: " << q.mean << " MB\n\n";
  }

  std::cout << "Saved Benchmark 2 CSV to " << outCsv << "\n";
  return 0;
}
