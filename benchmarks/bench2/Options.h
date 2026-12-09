#pragma once

#include <string>

// Command-line options of benchmark2 (see README.md).
struct Options {
  std::string dataDir = "bench_data";
  std::string outCsv = "results/bench2_io_isolated.csv";
  std::string only = "all";  // "cold", "warm" or "all"
  std::string configName;    // run only this one, e.g. "random/prefetch"
  int regions = 20;          // must be a multiple of 5 (grid width)
  int visits = 30;           // camera moves per run
  int framesPerRegion = 4;   // frames spent in each region
  int frameWorkMs = 10;      // simulated rendering work per frame
  int runs = 5;
  double budgetFrac = 0.25;  // memory budget as a fraction of the dataset
  bool allowUnoptimized = false;
  bool allowCachedCold = false;
  bool listConfigs = false;
};

// Unknown arguments are ignored.
Options parseOptions(int argc, char **argv);
