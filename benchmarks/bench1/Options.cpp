#include "Options.h"

#include <algorithm>
#include <vector>

Options parseOptions(int argc, char **argv) {
  Options options;
  for (int i = 1; i < argc; ++i) {
    std::string arg = argv[i];
    bool hasValue = i + 1 < argc;
    if (arg == "--data-dir" && hasValue)
      options.dataDir = argv[++i];
    else if (arg == "--out" && hasValue)
      options.outCsv = argv[++i];
    else if (arg == "--mode" && hasValue)
      options.mode = argv[++i];
    else if (arg == "--variants" && hasValue)
      options.variants = std::stoi(argv[++i]);
    else if (arg == "--runs" && hasValue)
      options.runs = std::stoi(argv[++i]);
    else if (arg == "--skip-save")
      options.skipSave = true;
    else if (arg == "--allow-unoptimized")
      options.allowUnoptimized = true;
  }
  return options;
}

bool isKnownMode(const std::string &mode) {
  const std::vector<std::string> modes = {
      "all", "cold_read", "cold_total", "nocache_read", "nocache_total", "rest"};
  return std::find(modes.begin(), modes.end(), mode) != modes.end();
}

ModeFlags flagsForMode(const std::string &mode) {
  bool all = mode == "all";
  ModeFlags flags;
  flags.coldRead = all || mode == "cold_read";
  flags.coldTotal = all || mode == "cold_total";
  flags.nocacheRead = all || mode == "nocache_read";
  flags.nocacheTotal = all || mode == "nocache_total";
  flags.rest = all || mode == "rest";
  return flags;
}
