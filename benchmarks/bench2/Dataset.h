#pragma once

#include <cstddef>
#include <cstdint>
#include <string>
#include <vector>

// One tree file of the world.
struct Asset {
  std::string key;  // e.g. "large_v7"
  std::string path;
  uint64_t fileBytes = 0;
  size_t memoryBytes = 0; // size once loaded
};

// The world is split into regions; region N holds small_vN, medium_vN and
// large_vN (the files written by benchmark1).
struct Dataset {
  std::vector<std::vector<Asset>> regions;
  size_t totalMemoryBytes = 0;

  std::vector<std::string> allPaths() const;
};

// Reads only the file headers, so nothing is loaded into the page cache
// beyond the first page of each file.
bool loadDataset(const std::string &dir, int numRegions, Dataset &dataset);

// Loads every file once, so the warm runs read from the page cache.
void warmPageCache(const Dataset &dataset);

// Largest page-cache residency of any single file, or -1 on error.
double worstResidency(const std::vector<std::string> &paths);
