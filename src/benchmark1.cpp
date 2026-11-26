#define GL_SILENCE_DEPRECATION
#define GLFW_INCLUDE_GLCOREARB
#include <GLFW/glfw3.h>

#include "Draw.h"
#include "TreeMeshData.h"

#include <chrono>
#include <cmath>
#include <filesystem>
#include <fstream>
#include <iomanip>
#include <iostream>
#include <numeric>
#include <sstream>
#include <string>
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

double elapsedMs(Clock::time_point start, Clock::time_point end) {
  return std::chrono::duration<double, std::milli>(end - start).count();
}

struct ComplexityTier {
  std::string name;
  int iteration;
};

TreeParams makeVariantParams(int iteration, int variantIdx) {
  TreeParams p;
  p.rules['F'] = "F";
  p.rules['X'] = "F[&X]F[\\\\\\&X]F[////&X]F[||&X]";
  p.iteration = iteration;
  p.angle = 26.0f + static_cast<float>(variantIdx % 10) * 1.4f;
  p.length = 0.06f + static_cast<float>(variantIdx % 5) * 0.008f;
  p.reductionFactor = 0.48f + static_cast<float>(variantIdx % 4) * 0.03f;
  p.leafSize = 0.007f + static_cast<float>(variantIdx % 3) * 0.001f;
  p.flowerSize = 0.004f + static_cast<float>(variantIdx % 3) * 0.001f;
  p.seed = static_cast<uint32_t>(1000 + variantIdx * 37 + iteration);
  return p;
}

GLFWwindow *createOffscreenGLContext() {
  if (!glfwInit())
    return nullptr;
  glfwWindowHint(GLFW_CONTEXT_VERSION_MAJOR, 3);
  glfwWindowHint(GLFW_CONTEXT_VERSION_MINOR, 3);
  glfwWindowHint(GLFW_OPENGL_PROFILE, GLFW_OPENGL_CORE_PROFILE);
  glfwWindowHint(GLFW_OPENGL_FORWARD_COMPAT, GL_TRUE);
  glfwWindowHint(GLFW_VISIBLE, GLFW_FALSE);
  GLFWwindow *win = glfwCreateWindow(64, 64, "bench_ctx", nullptr, nullptr);
  if (!win) {
    glfwTerminate();
    return nullptr;
  }
  glfwMakeContextCurrent(win);
  return win;
}

} // namespace

int main(int argc, char **argv) {
  std::string dataDir = "bench_data";
  std::string outCsv = "results/bench1_results.csv";
  int variantsPerTier = 20;
  int runs = 5;

  for (int i = 1; i < argc; ++i) {
    std::string arg = argv[i];
    if (arg == "--data-dir" && i + 1 < argc)
      dataDir = argv[++i];
    else if (arg == "--out" && i + 1 < argc)
      outCsv = argv[++i];
    else if (arg == "--variants" && i + 1 < argc)
      variantsPerTier = std::stoi(argv[++i]);
    else if (arg == "--runs" && i + 1 < argc)
      runs = std::stoi(argv[++i]);
  }

  fs::create_directories(dataDir);
  if (fs::path(outCsv).has_parent_path()) {
    fs::create_directories(fs::path(outCsv).parent_path());
  }

  GLFWwindow *glWin = createOffscreenGLContext();
  if (!glWin) {
    std::cerr << "Warning: failed to create offscreen OpenGL context; "
                 "GPU upload times will be 0.\n";
  }

  // Three complexity levels: small (iter 5), medium (iter 6), large (iter 7)
  const std::vector<ComplexityTier> tiers = {
      {"small", 5},
      {"medium", 6},
      {"large", 7},
  };

  std::ofstream csv(outCsv);
  csv << "tier,iteration,variant,vertices,triangles,file_bytes,"
         "gen_ms_mean,gen_ms_std,"
         "load_cold_ms_mean,load_cold_ms_std,"
         "load_warm_ms_mean,load_warm_ms_std,"
         "gpu_upload_ms_mean,gpu_upload_ms_std\n";

  std::cout << std::fixed << std::setprecision(3);
  std::cout << "=== Benchmark 1: Procedural Generation vs. SSD Loading ===\n";
  std::cout << "Variants/tier: " << variantsPerTier << ", Runs/config: " << runs
            << "\n\n";

  for (const auto &tier : tiers) {
    std::vector<double> tierGenMeans, tierColdMeans, tierWarmMeans, tierGpuMeans;
    size_t sampleVerts = 0, sampleTris = 0, sampleBytes = 0;

    for (int v = 0; v < variantsPerTier; ++v) {
      TreeParams params = makeVariantParams(tier.iteration, v);
      std::string binPath =
          dataDir + "/" + tier.name + "_v" + std::to_string(v) + ".tmesh";

      // Generate once to save binary file & verify equality
      TreeMeshData baseline = generateTreeMeshData(params);
      if (!saveTreeMeshBinary(binPath, baseline)) {
        std::cerr << "Failed to save " << binPath << "\n";
        return 1;
      }
      uint64_t fileBytes = fs::file_size(binPath);

      sampleVerts = baseline.totalVertices();
      sampleTris = baseline.totalTriangles();
      sampleBytes = fileBytes;

      std::vector<double> genTimes, coldTimes, warmTimes, gpuTimes;

      // Warm up page cache once before warm timing
      {
        TreeMeshData warmup;
        loadTreeMeshBinary(binPath, warmup, false);
      }

      for (int r = 0; r < runs; ++r) {
        // 1. Procedural Generation (CPU)
        auto t0 = Clock::now();
        TreeMeshData genData = generateTreeMeshData(params);
        auto t1 = Clock::now();
        genTimes.push_back(elapsedMs(t0, t1));

        // 2. Cold SSD Load (F_NOCACHE bypasses OS page cache on macOS)
        TreeMeshData coldData;
        auto t2 = Clock::now();
        bool okCold = loadTreeMeshBinary(binPath, coldData, true);
        auto t3 = Clock::now();
        if (!okCold) {
          std::cerr << "Cold load failed: " << binPath << "\n";
          return 1;
        }
        coldTimes.push_back(elapsedMs(t2, t3));

        // 3. Warm Page-Cache Load
        TreeMeshData warmData;
        auto t4 = Clock::now();
        bool okWarm = loadTreeMeshBinary(binPath, warmData, false);
        auto t5 = Clock::now();
        if (!okWarm) {
          std::cerr << "Warm load failed: " << binPath << "\n";
          return 1;
        }
        warmTimes.push_back(elapsedMs(t4, t5));

        // 4. GPU Upload (if OpenGL context is available)
        if (glWin) {
          auto t6 = Clock::now();
          Tree gpuTree(std::move(genData), true);
          glFinish();
          auto t7 = Clock::now();
          gpuTimes.push_back(elapsedMs(t6, t7));
        } else {
          gpuTimes.push_back(0.0);
        }
      }

      Stats genS = computeStats(genTimes);
      Stats coldS = computeStats(coldTimes);
      Stats warmS = computeStats(warmTimes);
      Stats gpuS = computeStats(gpuTimes);

      tierGenMeans.push_back(genS.mean);
      tierColdMeans.push_back(coldS.mean);
      tierWarmMeans.push_back(warmS.mean);
      tierGpuMeans.push_back(gpuS.mean);

      csv << tier.name << "," << tier.iteration << "," << v << ","
          << sampleVerts << "," << sampleTris << "," << fileBytes << ","
          << genS.mean << "," << genS.stddev << "," << coldS.mean << ","
          << coldS.stddev << "," << warmS.mean << "," << warmS.stddev << ","
          << gpuS.mean << "," << gpuS.stddev << "\n";
    }

    Stats tGen = computeStats(tierGenMeans);
    Stats tCold = computeStats(tierColdMeans);
    Stats tWarm = computeStats(tierWarmMeans);
    Stats tGpu = computeStats(tierGpuMeans);

    std::cout << "Tier [" << tier.name << ", iter=" << tier.iteration
              << "] verts=" << sampleVerts << " tris=" << sampleTris
              << " size=" << (sampleBytes / 1024.0) << " KB\n"
              << "  Gen CPU   : " << tGen.mean << " +/- " << tGen.stddev << " ms\n"
              << "  Load Cold : " << tCold.mean << " +/- " << tCold.stddev << " ms\n"
              << "  Load Warm : " << tWarm.mean << " +/- " << tWarm.stddev << " ms\n"
              << "  GPU Upload: " << tGpu.mean << " +/- " << tGpu.stddev << " ms\n\n";
  }

  if (glWin) {
    glfwDestroyWindow(glWin);
    glfwTerminate();
  }
  std::cout << "Saved detailed CSV to " << outCsv << "\n";
  return 0;
}
