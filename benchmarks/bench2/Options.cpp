#include "Options.h"

Options parseOptions(int argc, char **argv) {
  Options options;
  for (int i = 1; i < argc; ++i) {
    std::string arg = argv[i];
    bool hasValue = i + 1 < argc;
    if (arg == "--allow-unoptimized")
      options.allowUnoptimized = true;
    else if (arg == "--allow-cached-cold")
      options.allowCachedCold = true;
    else if (arg == "--list-configs")
      options.listConfigs = true;
    else if (arg == "--config" && hasValue)
      options.configName = argv[++i];
    else if (arg == "--budget-frac" && hasValue)
      options.budgetFrac = std::stod(argv[++i]);
    else if (arg == "--data-dir" && hasValue)
      options.dataDir = argv[++i];
    else if (arg == "--out" && hasValue)
      options.outCsv = argv[++i];
    else if (arg == "--only" && hasValue)
      options.only = argv[++i];
    else if (arg == "--regions" && hasValue)
      options.regions = std::stoi(argv[++i]);
    else if (arg == "--visits" && hasValue)
      options.visits = std::stoi(argv[++i]);
    else if (arg == "--frames-per-region" && hasValue)
      options.framesPerRegion = std::stoi(argv[++i]);
    else if (arg == "--frame-work-ms" && hasValue)
      options.frameWorkMs = std::stoi(argv[++i]);
    else if (arg == "--runs" && hasValue)
      options.runs = std::stoi(argv[++i]);
  }
  return options;
}
