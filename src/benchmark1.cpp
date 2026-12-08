#define GL_SILENCE_DEPRECATION
#define GLFW_INCLUDE_GLCOREARB
#include <GLFW/glfw3.h>

#include "BenchParams.h"
#include "Draw.h"
#include "PageCache.h"
#include "TreeMeshData.h"
#include "helper.h"

#include <algorithm>
#include <filesystem>
#include <fstream>
#include <iomanip>
#include <iostream>
#include <limits>
#include <memory>
#include <string>
#include <vector>

namespace fs = std::filesystem;

namespace {

struct OffscreenGL {
  GLFWwindow *win = nullptr;
  OffscreenGL() {
    if (!glfwInit())
      return;
    glfwWindowHint(GLFW_CONTEXT_VERSION_MAJOR, 3);
    glfwWindowHint(GLFW_CONTEXT_VERSION_MINOR, 3);
    glfwWindowHint(GLFW_OPENGL_PROFILE, GLFW_OPENGL_CORE_PROFILE);
    glfwWindowHint(GLFW_OPENGL_FORWARD_COMPAT, GL_TRUE);
    glfwWindowHint(GLFW_VISIBLE, GLFW_FALSE);
    win = glfwCreateWindow(64, 64, "bench_ctx", nullptr, nullptr);
    if (win)
      glfwMakeContextCurrent(win);
    else
      glfwTerminate();
  }
  ~OffscreenGL() {
    if (win) {
      glfwDestroyWindow(win);
      glfwTerminate();
    }
  }
};

struct VariantResult {
  size_t vertices = 0, triangles = 0;
  uint64_t fileBytes = 0;
  Stats gen, gpuUpload;
  Stats alloc, coldRead, warmRead, nocacheRead;
  Stats coldTotal, warmTotal, nocacheTotal;
  // Cold/no-cache reads checked for page-cache residency, and whether every
  // one of them really started cold (<= kColdResidencyMax resident).
  int coldChecks = 0;
  bool coldVerified = true;
};

const std::vector<std::string> kModes = {"all",          "cold_read",
                                         "cold_total",   "nocache_read",
                                         "nocache_total", "rest"};

bool ensureMeshFile(const TreeParams &params, const std::string &path,
                    bool skipSave, size_t &verts, size_t &tris,
                    uint64_t &bytes) {
  if (!skipSave) {
    TreeMeshData baseline = generateTreeMeshData(params), check;
    if (!saveTreeMeshBinary(path, baseline) ||
        !loadTreeMeshBinary(path, check, false) || !(baseline == check)) {
      std::cerr << "Save/verify failed: " << path << "\n";
      return false;
    }
    verts = baseline.totalVertices();
    tris = baseline.totalTriangles();
  } else {
    if (!fs::exists(path)) {
      std::cerr << "Missing mesh file (--skip-save): " << path << "\n";
      return false;
    }
    TreeMeshData meta = generateTreeMeshData(params);
    verts = meta.totalVertices();
    tris = meta.totalTriangles();
  }
  bytes = fs::file_size(path);
  return true;
}

bool runVariant(const TreeParams &params, const std::string &path, int runs,
                bool skipSave, const std::string &mode, bool hasGL,
                VariantResult &out) {
  if (!ensureMeshFile(params, path, skipSave, out.vertices, out.triangles,
                      out.fileBytes)) {
    return false;
  }

  std::vector<double> gens, gpus, allocs;
  std::vector<double> coldReads, warmReads, nocacheReads;
  std::vector<double> coldTotals, warmTotals, nocacheTotals;

  const bool doColdRead = (mode == "all" || mode == "cold_read");
  const bool doColdTotal = (mode == "all" || mode == "cold_total");
  const bool doNocacheRead = (mode == "all" || mode == "nocache_read");
  const bool doNocacheTotal = (mode == "all" || mode == "nocache_total");
  const bool doRest = (mode == "all" || mode == "rest");

  // Called right before every timed cold / no-cache read: the result only
  // counts as cold if the file was (almost) absent from the page cache.
  auto checkCold = [&] {
    double resident = residentFraction({path});
    ++out.coldChecks;
    if (resident < 0.0 || resident > kColdResidencyMax)
      out.coldVerified = false;
  };

  TreeMeshData preallocBuf;
  if (doColdRead || doNocacheRead || doRest) {
    double unusedAlloc = 0.0;
    if (!preallocateTreeMeshBuffers(path, preallocBuf, unusedAlloc)) {
      std::cerr << "Preallocation failed: " << path << "\n";
      return false;
    }
  }

  for (int r = 0; r < runs; ++r) {
    if (doColdRead) {
      checkCold();
      double coldReadMs = 0.0;
      if (!readTreeMeshPreallocated(path, preallocBuf, false, coldReadMs))
        return false;
      coldReads.push_back(coldReadMs);
    }

    if (doColdTotal) {
      checkCold();
      TreeMeshData freshCold;
      LoadTimingBreakdown coldB;
      if (!loadTreeMeshBinaryTimed(path, freshCold, false, coldB))
        return false;
      coldTotals.push_back(coldB.totalMs);
      if (mode == "cold_total") {
        // Record allocation & read from the exact same operation
        allocs.push_back(coldB.allocationMs);
        coldReads.push_back(coldB.readMs);
      }
    }

    // F_NOCACHE does not bypass pages that are already cached, so these modes
    // are only meaningful right after `sudo purge` (checkCold verifies it).
    if (doNocacheRead) {
      checkCold();
      double nocacheReadMs = 0.0;
      if (!readTreeMeshPreallocated(path, preallocBuf, true, nocacheReadMs))
        return false;
      nocacheReads.push_back(nocacheReadMs);
    }

    if (doNocacheTotal) {
      checkCold();
      TreeMeshData freshNocache;
      LoadTimingBreakdown nocacheB;
      if (!loadTreeMeshBinaryTimed(path, freshNocache, true, nocacheB))
        return false;
      nocacheTotals.push_back(nocacheB.totalMs);
    }

    if (doRest) {
      // Warm page-cache read: populate cache once, close, then measure
      TreeMeshData warmup;
      if (!loadTreeMeshBinary(path, warmup, false))
        return false;

      double warmReadMs = 0.0;
      if (!readTreeMeshPreallocated(path, preallocBuf, false, warmReadMs))
        return false;
      warmReads.push_back(warmReadMs);

      TreeMeshData freshWarm;
      LoadTimingBreakdown warmB;
      if (!loadTreeMeshBinaryTimed(path, freshWarm, false, warmB))
        return false;
      warmTotals.push_back(warmB.totalMs);
      allocs.push_back(warmB.allocationMs);

      // Procedural Generation (CPU) + OpenGL GPU Upload
      TreeMeshData genData;
      gens.push_back(timeMs([&] { genData = generateTreeMeshData(params); }));

      if (hasGL) {
        // Time buffer creation + upload only; the Tree (and its GL buffers)
        // is destroyed after the timer stops.
        std::unique_ptr<Tree> gpuTree;
        gpus.push_back(timeMs([&] {
          gpuTree = std::make_unique<Tree>(std::move(genData), true);
          glFinish();
        }));
        gpuTree.reset();
      } else {
        gpus.push_back(std::numeric_limits<double>::quiet_NaN());
      }
    }
  }

  out.gen = computeStats(gens);
  out.gpuUpload = computeStats(gpus);
  out.alloc = computeStats(allocs);
  out.coldRead = computeStats(coldReads);
  out.warmRead = computeStats(warmReads);
  out.nocacheRead = computeStats(nocacheReads);
  out.coldTotal = computeStats(coldTotals);
  out.warmTotal = computeStats(warmTotals);
  out.nocacheTotal = computeStats(nocacheTotals);
  return true;
}

} // namespace

int main(int argc, char **argv) {
  std::string dataDir = "bench_data";
  std::string outCsv = "results/bench1_io_isolated.csv";
  std::string mode = "all";
  int variants = 20, runs = 5;
  bool skipSave = false, allowUnoptimized = false;

  for (int i = 1; i < argc; ++i) {
    std::string a = argv[i];
    if (a == "--data-dir" && i + 1 < argc)
      dataDir = argv[++i];
    else if (a == "--out" && i + 1 < argc)
      outCsv = argv[++i];
    else if (a == "--mode" && i + 1 < argc)
      mode = argv[++i];
    else if (a == "--variants" && i + 1 < argc)
      variants = std::stoi(argv[++i]);
    else if (a == "--runs" && i + 1 < argc)
      runs = std::stoi(argv[++i]);
    else if (a == "--skip-save")
      skipSave = true;
    else if (a == "--allow-unoptimized")
      allowUnoptimized = true;
  }

  if (!kOptimizedBuild && !allowUnoptimized) {
    std::cerr << kUnoptimizedMessage;
    return 2;
  }
  if (std::find(kModes.begin(), kModes.end(), mode) == kModes.end()) {
    std::cerr << "Unknown --mode '" << mode << "'. Use one of: all, cold_read, "
                 "cold_total, nocache_read, nocache_total, rest.\n";
    return 1;
  }

  fs::create_directories(dataDir);
  if (fs::path(outCsv).has_parent_path())
    fs::create_directories(fs::path(outCsv).parent_path());

  bool needGL = (mode == "all" || mode == "rest");
  OffscreenGL gl;
  if (needGL && !gl.win)
    std::cerr << "Warning: no OpenGL context; GPU upload times will be NaN.\n";

  std::ofstream csv(outCsv);
  csv << "tier,iteration,variant,vertices,triangles,file_bytes,"
         "gen_ms_mean,gen_ms_std,gpu_upload_ms_mean,gpu_upload_ms_std,"
         "allocation_ms_mean,allocation_ms_std,"
         "cold_read_ms_mean,cold_read_ms_std,"
         "warm_read_ms_mean,warm_read_ms_std,"
         "nocache_read_ms_mean,nocache_read_ms_std,"
         "cold_total_load_ms_mean,warm_total_load_ms_mean,"
         "nocache_total_load_ms_mean,cold_verified\n";

  int checkedVariants = 0, verifiedVariants = 0;
  std::cout << std::fixed << std::setprecision(3)
            << "=== Benchmark 1 (" << mode << ") ===\n"
            << "Variants/tier: " << variants << ", Runs/config: " << runs
            << (skipSave ? " (--skip-save)\n\n" : "\n\n");

  for (auto [name, iter] : std::vector<std::pair<std::string, int>>{
           {"small", 5}, {"medium", 6}, {"large", 7}}) {
    std::vector<double> gens, gpus, allocs, colds, warms, nocaches;
    std::vector<double> coldTots, warmTots, nocacheTots;
    double avgVerts = 0, avgTris = 0, avgBytes = 0;

    for (int v = 0; v < variants; ++v) {
      VariantResult res;
      std::string path =
          dataDir + "/" + name + "_v" + std::to_string(v) + ".tmesh";
      if (!runVariant(makeVariantParams(iter, v), path, runs, skipSave, mode,
                      gl.win != nullptr, res))
        return 1;

      csv << name << "," << iter << "," << v << "," << res.vertices << ","
          << res.triangles << "," << res.fileBytes << "," << res.gen.mean << ","
          << res.gen.stddev << "," << res.gpuUpload.mean << ","
          << res.gpuUpload.stddev << "," << res.alloc.mean << ","
          << res.alloc.stddev << "," << res.coldRead.mean << ","
          << res.coldRead.stddev << "," << res.warmRead.mean << ","
          << res.warmRead.stddev << "," << res.nocacheRead.mean << ","
          << res.nocacheRead.stddev << "," << res.coldTotal.mean << ","
          << res.warmTotal.mean << "," << res.nocacheTotal.mean << ","
          << (res.coldChecks == 0 ? "" : (res.coldVerified ? "1" : "0"))
          << "\n";
      if (res.coldChecks > 0) {
        ++checkedVariants;
        verifiedVariants += res.coldVerified ? 1 : 0;
      }

      gens.push_back(res.gen.mean);
      gpus.push_back(res.gpuUpload.mean);
      allocs.push_back(res.alloc.mean);
      colds.push_back(res.coldRead.mean);
      warms.push_back(res.warmRead.mean);
      nocaches.push_back(res.nocacheRead.mean);
      coldTots.push_back(res.coldTotal.mean);
      warmTots.push_back(res.warmTotal.mean);
      nocacheTots.push_back(res.nocacheTotal.mean);
      avgVerts += res.vertices;
      avgTris += res.triangles;
      avgBytes += res.fileBytes;
    }

    auto sGen = computeStats(gens), sGpu = computeStats(gpus),
         sAlloc = computeStats(allocs), sCold = computeStats(colds),
         sWarm = computeStats(warms), sNo = computeStats(nocaches),
         sCT = computeStats(coldTots), sWT = computeStats(warmTots),
         sNT = computeStats(nocacheTots);

    std::cout << "Tier [" << name << ", iter=" << iter
              << "] avg verts=" << static_cast<size_t>(avgVerts / variants)
              << " avg tris=" << static_cast<size_t>(avgTris / variants)
              << " avg size=" << (avgBytes / variants / 1024.0) << " KB\n"
              << "  Gen CPU      : " << sGen.mean << " +/- " << sGen.stddev << " ms\n"
              << "  Alloc Only   : " << sAlloc.mean << " +/- " << sAlloc.stddev << " ms\n"
              << "  Read Cold    : " << sCold.mean << " +/- " << sCold.stddev << " ms\n"
              << "  Read Warm    : " << sWarm.mean << " +/- " << sWarm.stddev << " ms\n"
              << "  Read NoCache : " << sNo.mean << " +/- " << sNo.stddev << " ms\n"
              << "  Total Load (Cold/Warm/NoCache): " << sCT.mean << " / "
              << sWT.mean << " / " << sNT.mean << " ms\n"
              << "  GPU Upload   : " << sGpu.mean << " +/- " << sGpu.stddev << " ms\n\n";
  }

  if (checkedVariants > 0) {
    std::cout << "Cold check: " << verifiedVariants << "/" << checkedVariants
              << " variants started with <= " << kColdResidencyMax * 100
              << "% of the file in the page cache"
              << (verifiedVariants == checkedVariants
                      ? "\n"
                      : " -- cold/no-cache numbers are NOT cold; run "
                        "`sudo purge` right before this mode\n");
  }
  std::cout << "Saved detailed CSV to " << outCsv << "\n";
  return 0;
}
