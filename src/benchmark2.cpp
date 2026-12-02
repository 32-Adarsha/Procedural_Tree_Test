#include "AssetStreamer.h"
#include "TreeMeshData.h"

#include <algorithm>
#include <chrono>
#include <cmath>
#include <filesystem>
#include <fstream>
#include <iomanip>
#include <iostream>
#include <numeric>
#include <random>
#include <string>
#include <thread>
#include <vector>

namespace fs = std::filesystem;
using Clock = std::chrono::steady_clock;

namespace {

struct Stats {
  double mean = 0.0;
  double stddev = 0.0;
};

Stats computeStats(const std::vector<double> &vals) {
  Stats s;
  if (vals.empty())
    return s;
  double sum = std::accumulate(vals.begin(), vals.end(), 0.0);
  s.mean = sum / static_cast<double>(vals.size());
  double sq = 0.0;
  for (double v : vals) {
    double d = v - s.mean;
    sq += d * d;
  }
  s.stddev = std::sqrt(sq / static_cast<double>(vals.size()));
  return s;
}

double percentile95(std::vector<double> vals) {
  if (vals.empty())
    return 0.0;
  std::sort(vals.begin(), vals.end());
  size_t idx = static_cast<size_t>(std::ceil(0.95 * vals.size())) - 1;
  if (idx >= vals.size())
    idx = vals.size() - 1;
  return vals[idx];
}

double elapsedMs(Clock::time_point start, Clock::time_point end) {
  return std::chrono::duration<double, std::milli>(end - start).count();
}

struct AssetEntry {
  std::string key;
  std::string path;
  uint64_t fileBytes = 0;
  size_t memBytes = 0;
};

struct RunMetrics {
  double totalWaitMs = 0.0;
  double avgFrameMs = 0.0;
  double p95FrameMs = 0.0;
  double stallsGt33Ms = 0.0;
  double peakCacheMB = 0.0;
  double totalRequestedMB = 0.0;
};

RunMetrics runSimulation(const std::vector<std::vector<AssetEntry>> &regions,
                         size_t cacheBudgetBytes, bool prefetchEnabled,
                         bool randomPath, bool noCache, int framesPerRegion,
                         int regionVisits, int frameWorkMs) {
  const int numRegions = static_cast<int>(regions.size());
  AssetCache cache(cacheBudgetBytes);
  BackgroundPrefetcher prefetcher(noCache);

  std::mt19937 rng(42);
  std::uniform_int_distribution<int> regionDist(0, numRegions - 1);

  std::vector<double> frameTimes;
  frameTimes.reserve(static_cast<size_t>(regionVisits * framesPerRegion));

  double totalWaitMs = 0.0;
  int stallsGt33 = 0;
  size_t peakCacheBytes = 0;
  uint64_t syncBytesRequested = 0;

  int currentRegion = 0;

  for (int visit = 0; visit < regionVisits; ++visit) {
    if (visit > 0) {
      if (randomPath) {
        currentRegion = regionDist(rng);
      } else {
        currentRegion = (currentRegion + 1) % numRegions;
      }
    }

    int predictedNext = (currentRegion + 1) % numRegions;

    for (int f = 0; f < framesPerRegion; ++f) {
      auto frameStart = Clock::now();
      double frameWaitMs = 0.0;

      // Request all trees in the current region
      for (const auto &asset : regions[currentRegion]) {
        std::shared_ptr<const TreeMeshData> mesh;
        if (cache.get(asset.key, mesh)) {
          continue;
        }

        auto waitStart = Clock::now();
        if (prefetchEnabled) {
          mesh = prefetcher.takeReady(asset.key);
          if (!mesh) {
            mesh = prefetcher.waitFor(asset.key);
          }
        }
        if (!mesh) {
          auto loaded = std::make_shared<TreeMeshData>();
          syncBytesRequested += asset.fileBytes;
          if (loadTreeMeshBinary(asset.path, *loaded, noCache)) {
            mesh = std::move(loaded);
          }
        }
        auto waitEnd = Clock::now();
        frameWaitMs += elapsedMs(waitStart, waitEnd);

        if (mesh) {
          cache.put(asset.key, mesh);
          peakCacheBytes = std::max(peakCacheBytes, cache.currentBytes());
        }
      }

      // On first frame of a region, prefetch the predicted next region
      if (prefetchEnabled && f == 0) {
        for (const auto &nextAsset : regions[predictedNext]) {
          if (!cache.contains(nextAsset.key)) {
            prefetcher.enqueue(nextAsset.key, nextAsset.path);
          }
        }
      }

      // Simulate per-frame rendering work (60 FPS budget ~10ms CPU+GPU work)
      if (frameWorkMs > 0) {
        std::this_thread::sleep_for(std::chrono::milliseconds(frameWorkMs));
      }

      auto frameEnd = Clock::now();
      double frameMs = elapsedMs(frameStart, frameEnd);
      frameTimes.push_back(frameMs);
      totalWaitMs += frameWaitMs;
      if (frameMs > 33.0) {
        ++stallsGt33;
      }
    }
  }

  RunMetrics m;
  m.totalWaitMs = totalWaitMs;
  double sumFrames = std::accumulate(frameTimes.begin(), frameTimes.end(), 0.0);
  m.avgFrameMs = sumFrames / static_cast<double>(frameTimes.size());
  m.p95FrameMs = percentile95(frameTimes);
  m.stallsGt33Ms = static_cast<double>(stallsGt33);
  m.peakCacheMB = static_cast<double>(peakCacheBytes) / (1024.0 * 1024.0);
  uint64_t totalBytes = syncBytesRequested + prefetcher.bytesRequested();
  m.totalRequestedMB = static_cast<double>(totalBytes) / (1024.0 * 1024.0);
  return m;
}

} // namespace

int main(int argc, char **argv) {
  std::string dataDir = "bench_data";
  std::string outCsv = "results/bench2_results.csv";
  int numRegions = 20;
  int regionVisits = 30;
  int framesPerRegion = 4;
  int frameWorkMs = 10;
  int runs = 5;

  for (int i = 1; i < argc; ++i) {
    std::string arg = argv[i];
    if (arg == "--data-dir" && i + 1 < argc)
      dataDir = argv[++i];
    else if (arg == "--out" && i + 1 < argc)
      outCsv = argv[++i];
    else if (arg == "--regions" && i + 1 < argc)
      numRegions = std::stoi(argv[++i]);
    else if (arg == "--visits" && i + 1 < argc)
      regionVisits = std::stoi(argv[++i]);
    else if (arg == "--frames-per-region" && i + 1 < argc)
      framesPerRegion = std::stoi(argv[++i]);
    else if (arg == "--frame-work-ms" && i + 1 < argc)
      frameWorkMs = std::stoi(argv[++i]);
    else if (arg == "--runs" && i + 1 < argc)
      runs = std::stoi(argv[++i]);
  }

  // Build regions from the saved Benchmark 1 meshes (small, medium, large per region)
  const std::vector<std::string> tiers = {"small", "medium", "large"};
  std::vector<std::vector<AssetEntry>> regions(numRegions);
  size_t totalDatasetBytes = 0;

  for (int r = 0; r < numRegions; ++r) {
    for (const auto &tier : tiers) {
      AssetEntry e;
      e.key = tier + "_v" + std::to_string(r);
      e.path = dataDir + "/" + e.key + ".tmesh";
      if (!fs::exists(e.path)) {
        std::cerr << "Missing mesh file: " << e.path
                  << " (run benchmark1 first)\n";
        return 1;
      }
      e.fileBytes = fs::file_size(e.path);
      TreeMeshData tmp;
      if (!loadTreeMeshBinary(e.path, tmp, false)) {
        std::cerr << "Failed to inspect " << e.path << "\n";
        return 1;
      }
      e.memBytes = tmp.memoryBytes();
      totalDatasetBytes += e.memBytes;
      regions[r].push_back(std::move(e));
    }
  }

  // Cache limited to 25% of total saved mesh dataset size
  const size_t cacheBudgetBytes = totalDatasetBytes / 4;

  if (fs::path(outCsv).has_parent_path()) {
    fs::create_directories(fs::path(outCsv).parent_path());
  }

  std::ofstream csv(outCsv);
  csv << "cache_mode,movement,method,"
         "wait_ms_mean,wait_ms_std,"
         "avg_frame_ms_mean,avg_frame_ms_std,"
         "p95_frame_ms_mean,p95_frame_ms_std,"
         "stalls_gt33ms_mean,stalls_gt33ms_std,"
         "peak_cache_mb_mean,bytes_requested_mb_mean\n";

  std::cout << std::fixed << std::setprecision(2);
  std::cout << "=== Benchmark 2: On-Demand vs. Background Prefetching ===\n";
  std::cout << "Total Dataset: "
            << (static_cast<double>(totalDatasetBytes) / (1024.0 * 1024.0))
            << " MB | Cache Budget (25%): "
            << (static_cast<double>(cacheBudgetBytes) / (1024.0 * 1024.0))
            << " MB | Runs: " << runs << "\n\n";

  struct Config {
    std::string cacheMode;
    bool noCache;
    std::string movement;
    bool randomPath;
    std::string method;
    bool prefetch;
  };

  const std::vector<Config> configs = {
      {"cold_nocache", true, "sequential", false, "on_demand", false},
      {"cold_nocache", true, "sequential", false, "prefetch", true},
      {"cold_nocache", true, "random", true, "on_demand", false},
      {"cold_nocache", true, "random", true, "prefetch", true},
      {"warm_pagecache", false, "sequential", false, "on_demand", false},
      {"warm_pagecache", false, "sequential", false, "prefetch", true},
      {"warm_pagecache", false, "random", true, "on_demand", false},
      {"warm_pagecache", false, "random", true, "prefetch", true},
  };

  for (const auto &cfg : configs) {
    std::vector<double> waits, avgs, p95s, stalls, caches, reqs;
    for (int r = 0; r < runs; ++r) {
      RunMetrics m = runSimulation(regions, cacheBudgetBytes, cfg.prefetch,
                                   cfg.randomPath, cfg.noCache, framesPerRegion,
                                   regionVisits, frameWorkMs);
      waits.push_back(m.totalWaitMs);
      avgs.push_back(m.avgFrameMs);
      p95s.push_back(m.p95FrameMs);
      stalls.push_back(m.stallsGt33Ms);
      caches.push_back(m.peakCacheMB);
      reqs.push_back(m.totalRequestedMB);
    }

    Stats sWait = computeStats(waits);
    Stats sAvg = computeStats(avgs);
    Stats sP95 = computeStats(p95s);
    Stats sStalls = computeStats(stalls);
    Stats sCache = computeStats(caches);
    Stats sReq = computeStats(reqs);

    csv << cfg.cacheMode << "," << cfg.movement << "," << cfg.method << ","
        << sWait.mean << "," << sWait.stddev << "," << sAvg.mean << ","
        << sAvg.stddev << "," << sP95.mean << "," << sP95.stddev << ","
        << sStalls.mean << "," << sStalls.stddev << "," << sCache.mean << ","
        << sReq.mean << "\n";

    std::cout << "[" << cfg.cacheMode << " | " << cfg.movement << " | "
              << cfg.method << "]\n"
              << "  Wait Time    : " << sWait.mean << " +/- " << sWait.stddev
              << " ms\n"
              << "  Avg Frame    : " << sAvg.mean << " +/- " << sAvg.stddev
              << " ms\n"
              << "  P95 Frame    : " << sP95.mean << " +/- " << sP95.stddev
              << " ms\n"
              << "  Stalls >33ms : " << sStalls.mean << " +/- "
              << sStalls.stddev << "\n"
              << "  Peak Cache   : " << sCache.mean << " MB | Requested: "
              << sReq.mean << " MB\n\n";
  }

  std::cout << "Saved Benchmark 2 CSV to " << outCsv << "\n";
  return 0;
}
