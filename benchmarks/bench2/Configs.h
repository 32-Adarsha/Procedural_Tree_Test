#pragma once

#include "Options.h"

#include <string>
#include <vector>

// How the camera moves from region to region.
enum class Movement { Sequential, Random, GridWalk };

// Which regions get loaded in the background before the camera arrives.
enum class PrefetchMode {
  None,        // on demand: load only when needed
  Directional, // the region the camera is most likely to visit next
  Neighbor4,   // all four grid neighbours
};

// One combination that is simulated and gets its own CSV row.
struct BenchConfig {
  bool cold; // read with F_NOCACHE right after `sudo purge`, else warm cache
  std::string movementName;
  std::string methodName;
  Movement movement;
  PrefetchMode prefetch;

  std::string cacheMode() const { return cold ? "cold_nocache" : "warm_pagecache"; }
  std::string name() const { return movementName + "/" + methodName; }
};

// All 14 configurations: the cold ones first, so they run before anything
// has warmed the page cache.
std::vector<BenchConfig> allConfigs();

// Whether --only and --config select this configuration.
bool isSelected(const BenchConfig &config, const Options &options);
