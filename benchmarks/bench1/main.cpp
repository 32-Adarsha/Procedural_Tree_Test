// Benchmark 1: is it faster to generate a tree or to load it from disk?
//
// For every tree in the dataset it measures CPU generation, loading from a
// cold SSD, from the warm page cache and with F_NOCACHE, and the GPU upload.
// Writes one CSV row per tree and prints a summary per size tier.
// See README.md for the options and run_benchmarks.sh for how it is run.

#include "Measure.h"
#include "OffscreenContext.h"
#include "Options.h"
#include "Report.h"
#include "common/BenchCommon.h"
#include "common/VariantParams.h"

#include <filesystem>
#include <fstream>
#include <iomanip>
#include <iostream>

int main(int argc, char **argv) {
  Options options = parseOptions(argc, argv);
  if (!kOptimizedBuild && !options.allowUnoptimized) {
    std::cerr << kUnoptimizedMessage;
    return 2;
  }
  if (!isKnownMode(options.mode)) {
    std::cerr << "Unknown --mode '" << options.mode
              << "'. Use one of: all, cold_read, cold_total, nocache_read, "
                 "nocache_total, rest.\n";
    return 1;
  }

  std::filesystem::create_directories(options.dataDir);
  makeParentDir(options.outCsv);

  OffscreenContext gl;
  bool needsGL = options.mode == "all" || options.mode == "rest";
  if (needsGL && !gl.ok())
    std::cerr << "Warning: no OpenGL context; GPU upload times will be NaN.\n";

  std::ofstream csv(options.outCsv);
  writeCsvHeader(csv);

  std::cout << std::fixed << std::setprecision(3)
            << "=== Benchmark 1 (" << options.mode << ") ===\n"
            << "Variants/tier: " << options.variants
            << ", Runs/config: " << options.runs
            << (options.skipSave ? " (--skip-save)\n\n" : "\n\n");

  int coldChecked = 0, coldVerified = 0; // counted per tree
  for (const Tier &tier : kTiers) {
    TierSummary summary;
    for (int v = 0; v < options.variants; ++v) {
      std::string path =
          options.dataDir + "/" + meshKey(tier.name, v) + ".tmesh";
      VariantResult result;
      if (!measureVariant(makeVariantParams(tier.iteration, v), path, options,
                          gl.ok(), result))
        return 1;

      writeCsvRow(csv, tier.name, tier.iteration, v, result);
      summary.add(result);
      if (result.coldChecks > 0) {
        ++coldChecked;
        if (result.coldVerified)
          ++coldVerified;
      }
    }
    summary.print(std::cout, tier.name, tier.iteration);
  }

  if (coldChecked > 0)
    printColdCheck(std::cout, coldVerified, coldChecked);
  std::cout << "Saved detailed CSV to " << options.outCsv << "\n";
  return 0;
}
