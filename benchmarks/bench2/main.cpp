// Benchmark 2: streaming trees while a camera moves through the world.
//
// Compares loading trees on demand with prefetching them in the background,
// for three camera movements, from a cold SSD and from the warm page cache.
// Writes one CSV row per configuration. See README.md for the options and
// run_benchmarks.sh for how it is run.

#include "Configs.h"
#include "Dataset.h"
#include "Options.h"
#include "Report.h"
#include "Simulation.h"
#include "common/BenchCommon.h"

#include <algorithm>
#include <fstream>
#include <iomanip>
#include <iostream>

namespace {

const double kBytesPerMB = 1024.0 * 1024.0;

// Returns an error message, or "" if the options are fine.
std::string checkOptions(const Options &options) {
  if (!(options.budgetFrac > 0.0 && options.budgetFrac <= 1.0))
    return "--budget-frac must be in (0, 1]\n";
  if (options.regions <= 0 || options.regions % 5 != 0)
    return "--regions must be a positive multiple of 5 (the grid is 5 "
           "columns wide)\n";
  return "";
}

} // namespace

int main(int argc, char **argv) {
  Options options = parseOptions(argc, argv);
  if (!kOptimizedBuild && !options.allowUnoptimized) {
    std::cerr << kUnoptimizedMessage;
    return 2;
  }
  std::string error = checkOptions(options);
  if (!error.empty()) {
    std::cerr << error;
    return 1;
  }

  std::vector<BenchConfig> configs = allConfigs();
  auto selected = [&](const BenchConfig &c) { return isSelected(c, options); };
  if (options.listConfigs) {
    for (const BenchConfig &config : configs)
      if (selected(config))
        std::cout << config.name() << "\n";
    return 0;
  }
  if (std::none_of(configs.begin(), configs.end(), selected)) {
    std::cerr << "No configuration matches --config '" << options.configName
              << "'. Use --list-configs to see the names.\n";
    return 1;
  }

  Dataset dataset;
  if (!loadDataset(options.dataDir, options.regions, dataset))
    return 1;
  // One memory budget shared by the LRU cache and prefetched meshes.
  const size_t budget =
      static_cast<size_t>(dataset.totalMemoryBytes * options.budgetFrac);
  const std::vector<std::string> paths = dataset.allPaths();

  makeParentDir(options.outCsv);
  std::ofstream csv(options.outCsv);
  writeCsvHeader(csv);

  std::cout << std::fixed << std::setprecision(2)
            << "=== Benchmark 2: On-Demand vs. Prefetching ===\n"
            << "Total Dataset: " << dataset.totalMemoryBytes / kBytesPerMB
            << " MB | Cache Budget (" << options.budgetFrac * 100
            << "%): " << budget / kBytesPerMB << " MB | Runs: " << options.runs
            << "\n\n";

  bool warmed = false;
  for (const BenchConfig &config : configs) {
    if (!selected(config))
      continue;
    if (!config.cold && !warmed) {
      warmPageCache(dataset);
      warmed = true;
    }

    std::vector<RunMetrics> runs;
    bool coldVerified = true;
    for (int r = 0; r < options.runs; ++r) {
      if (config.cold) {
        // F_NOCACHE does not skip pages that are already cached, and macOS
        // still caches much of a medium/large file read with it. So every
        // cold run must start right after `sudo purge`: check each file.
        double worst = worstResidency(paths);
        if (worst < 0.0 || worst > kColdResidencyMax) {
          if (!options.allowCachedCold) {
            std::cerr << "Before run " << r + 1 << " of " << config.name()
                      << ", a data file is " << worst * 100
                      << "% in the page cache, so this cold run would really "
                         "be warm. Run `sudo purge` right before every cold "
                         "run (run_benchmarks.sh does), or pass "
                         "--allow-cached-cold to record it with "
                         "cold_verified=0.\n";
            return 3;
          }
          coldVerified = false;
        }
      }

      RunMetrics m = runSimulation(dataset, budget, config, options);
      if (!m.failedPath.empty()) {
        std::cerr << "Failed to load " << m.failedPath
                  << " during the run; results would be invalid.\n";
        return 1;
      }
      runs.push_back(m);
    }

    ConfigSummary summary = summarize(runs);
    writeCsvRow(csv, config, summary, budget / kBytesPerMB, coldVerified);
    printSummary(std::cout, config, summary);
  }

  std::cout << "Saved Benchmark 2 CSV to " << options.outCsv << "\n";
  return 0;
}
