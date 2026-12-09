#pragma once

#include <string>

// Command-line options of benchmark1 (see README.md).
struct Options {
  std::string dataDir = "bench_data";
  std::string outCsv = "results/bench1_io_isolated.csv";
  std::string mode = "all";
  int variants = 20; // trees per size tier
  int runs = 5;      // repetitions per tree
  bool skipSave = false;
  bool allowUnoptimized = false;
};

// Unknown arguments are ignored.
Options parseOptions(int argc, char **argv);

bool isKnownMode(const std::string &mode);

// Which measurements a --mode runs. Cold modes are run separately, each
// right after `sudo purge`, because any read warms the cache for the next.
struct ModeFlags {
  bool coldRead = false;     // read into preallocated buffers
  bool coldTotal = false;    // full load: allocate + read
  bool nocacheRead = false;  // like coldRead, with F_NOCACHE
  bool nocacheTotal = false; // like coldTotal, with F_NOCACHE
  bool rest = false;         // generation, warm loads and GPU upload
};
ModeFlags flagsForMode(const std::string &mode);
