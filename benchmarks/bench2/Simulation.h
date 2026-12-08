#pragma once

#include "Configs.h"
#include "Dataset.h"
#include "Options.h"

#include <cstddef>
#include <string>

// Results of one simulated camera run.
struct RunMetrics {
  double waitMs = 0;      // total time frames spent waiting for trees
  double avgFrameMs = 0;
  double p95FrameMs = 0;
  double stalls = 0;      // frames longer than 33 ms
  double peakMemMB = 0;   // LRU cache + prefetched meshes not yet cached
  double requestedMB = 0; // file bytes read (on demand + prefetch)
  std::string failedPath; // set if a tree could not be loaded
};

// Moves the camera through `options.visits` regions. Each frame needs the
// region's three trees: from the LRU cache, from the prefetcher, or loaded
// right away. Then it "renders" for options.frameWorkMs.
// Cache and prefetched meshes share one memory budget of `budgetBytes`.
RunMetrics runSimulation(const Dataset &dataset, size_t budgetBytes,
                         const BenchConfig &config, const Options &options);
