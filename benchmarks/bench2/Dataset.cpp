#include "Dataset.h"

#include "common/VariantParams.h"
#include "io/MeshFile.h"
#include "io/PageCache.h"

#include <algorithm>
#include <filesystem>
#include <iostream>

namespace fs = std::filesystem;

std::vector<std::string> Dataset::allPaths() const {
  std::vector<std::string> paths;
  for (const auto &region : regions)
    for (const Asset &asset : region)
      paths.push_back(asset.path);
  return paths;
}

bool loadDataset(const std::string &dir, int numRegions, Dataset &dataset) {
  dataset.regions.assign(numRegions, {});
  dataset.totalMemoryBytes = 0;
  for (int r = 0; r < numRegions; ++r) {
    for (const Tier &tier : kTiers) {
      Asset asset;
      asset.key = meshKey(tier.name, r);
      asset.path = dir + "/" + asset.key + ".tmesh";
      if (!fs::exists(asset.path) ||
          !readMeshSize(asset.path, asset.memoryBytes)) {
        std::cerr << "Missing/invalid mesh header: " << asset.path << "\n";
        return false;
      }
      asset.fileBytes = fs::file_size(asset.path);
      dataset.totalMemoryBytes += asset.memoryBytes;
      dataset.regions[r].push_back(std::move(asset));
    }
  }
  return true;
}

void warmPageCache(const Dataset &dataset) {
  TreeMeshData mesh;
  for (const std::string &path : dataset.allPaths())
    loadMesh(path, mesh, false);
}

double worstResidency(const std::vector<std::string> &paths) {
  double worst = 0.0;
  for (const std::string &path : paths) {
    double resident = residentFraction({path});
    if (resident < 0.0)
      return -1.0;
    worst = std::max(worst, resident);
  }
  return worst;
}
