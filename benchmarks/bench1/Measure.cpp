#include "Measure.h"

#include "common/BenchCommon.h"
#include "common/Timer.h"
#include "core/TreeGenerator.h"
#include "io/MeshFile.h"
#include "io/PageCache.h"
#include "render/GL.h"
#include "render/TreeModel.h"

#include <filesystem>
#include <iostream>
#include <limits>
#include <memory>
#include <vector>

namespace fs = std::filesystem;

namespace {

// Raw samples (one per run) before they are turned into Stats.
struct Samples {
  std::vector<double> gen, gpuUpload, alloc;
  std::vector<double> coldRead, warmRead, nocacheRead;
  std::vector<double> coldTotal, warmTotal, nocacheTotal;
};

// Writes the tree's file and checks that it loads back identical, or with
// --skip-save only checks that the file is there. Also fills in the size
// columns of the result.
bool prepareMeshFile(const TreeParams &params, const std::string &path,
                     bool skipSave, VariantResult &result) {
  TreeMeshData mesh = generateTreeMeshData(params);
  if (skipSave) {
    if (!fs::exists(path)) {
      std::cerr << "Missing mesh file (--skip-save): " << path << "\n";
      return false;
    }
  } else {
    TreeMeshData check;
    if (!saveMesh(path, mesh) || !loadMesh(path, check, false) ||
        !(mesh == check)) {
      std::cerr << "Save/verify failed: " << path << "\n";
      return false;
    }
  }
  result.vertices = mesh.totalVertices();
  result.triangles = mesh.totalTriangles();
  result.fileBytes = fs::file_size(path);
  return true;
}

// Measurements that use the page cache on purpose: a warm read and a warm
// full load, then generating the tree and uploading it to the GPU.
bool measureWarmAndGenerate(const TreeParams &params, const std::string &path,
                            TreeMeshData &buffers, bool hasGL, Samples &s) {
  // Load once so the file is in the page cache.
  TreeMeshData warmup;
  if (!loadMesh(path, warmup, false))
    return false;

  double readMs = 0.0;
  if (!readIntoAllocated(path, buffers, false, readMs))
    return false;
  s.warmRead.push_back(readMs);

  TreeMeshData fresh;
  LoadTimes times;
  if (!loadMeshTimed(path, fresh, false, times))
    return false;
  s.warmTotal.push_back(times.totalMs);
  s.alloc.push_back(times.allocationMs);

  TreeMeshData generated;
  s.gen.push_back(timeMs([&] { generated = generateTreeMeshData(params); }));

  if (!hasGL) {
    s.gpuUpload.push_back(std::numeric_limits<double>::quiet_NaN());
    return true;
  }
  // Only buffer creation and upload are timed. glFinish() waits until the
  // GPU is really done; deleting the buffers happens after the timer.
  std::unique_ptr<TreeModel> model;
  s.gpuUpload.push_back(timeMs([&] {
    model = std::make_unique<TreeModel>(generated);
    glFinish();
  }));
  model.reset();
  return true;
}

} // namespace

bool measureVariant(const TreeParams &params, const std::string &path,
                    const Options &options, bool hasGL, VariantResult &result) {
  if (!prepareMeshFile(params, path, options.skipSave, result))
    return false;

  const ModeFlags mode = flagsForMode(options.mode);
  Samples s;

  // Called right before every cold or no-cache read. The result only counts
  // as cold if the file was (almost) not in the page cache.
  auto checkCold = [&] {
    double resident = residentFraction({path});
    ++result.coldChecks;
    if (resident < 0.0 || resident > kColdResidencyMax)
      result.coldVerified = false;
  };

  // Buffers for the "read only" measurements, allocated once up front so
  // that those timings contain no allocation.
  TreeMeshData buffers;
  if (mode.coldRead || mode.nocacheRead || mode.rest) {
    double unused = 0.0;
    if (!allocateFromHeader(path, buffers, unused)) {
      std::cerr << "Preallocation failed: " << path << "\n";
      return false;
    }
  }

  for (int run = 0; run < options.runs; ++run) {
    if (mode.coldRead) {
      checkCold();
      double readMs = 0.0;
      if (!readIntoAllocated(path, buffers, false, readMs))
        return false;
      s.coldRead.push_back(readMs);
    }

    if (mode.coldTotal) {
      checkCold();
      TreeMeshData fresh;
      LoadTimes times;
      if (!loadMeshTimed(path, fresh, false, times))
        return false;
      s.coldTotal.push_back(times.totalMs);
      if (options.mode == "cold_total") {
        // In this mode allocation and read come from the same cold load.
        s.alloc.push_back(times.allocationMs);
        s.coldRead.push_back(times.readMs);
      }
    }

    // F_NOCACHE does not skip pages that are already cached, so these only
    // mean something right after `sudo purge` (checkCold verifies that).
    if (mode.nocacheRead) {
      checkCold();
      double readMs = 0.0;
      if (!readIntoAllocated(path, buffers, true, readMs))
        return false;
      s.nocacheRead.push_back(readMs);
    }

    if (mode.nocacheTotal) {
      checkCold();
      TreeMeshData fresh;
      LoadTimes times;
      if (!loadMeshTimed(path, fresh, true, times))
        return false;
      s.nocacheTotal.push_back(times.totalMs);
    }

    if (mode.rest && !measureWarmAndGenerate(params, path, buffers, hasGL, s))
      return false;
  }

  result.gen = computeStats(s.gen);
  result.gpuUpload = computeStats(s.gpuUpload);
  result.alloc = computeStats(s.alloc);
  result.coldRead = computeStats(s.coldRead);
  result.warmRead = computeStats(s.warmRead);
  result.nocacheRead = computeStats(s.nocacheRead);
  result.coldTotal = computeStats(s.coldTotal);
  result.warmTotal = computeStats(s.warmTotal);
  result.nocacheTotal = computeStats(s.nocacheTotal);
  return true;
}
