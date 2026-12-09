#include "Configs.h"

std::vector<BenchConfig> allConfigs() {
  struct Strategy {
    const char *movement;
    const char *method;
    Movement move;
    PrefetchMode prefetch;
  };
  const Strategy strategies[] = {
      {"sequential", "on_demand", Movement::Sequential, PrefetchMode::None},
      {"sequential", "prefetch", Movement::Sequential, PrefetchMode::Directional},
      {"random", "on_demand", Movement::Random, PrefetchMode::None},
      {"random", "prefetch", Movement::Random, PrefetchMode::Directional},
      {"grid_walk", "on_demand", Movement::GridWalk, PrefetchMode::None},
      {"grid_walk", "directional", Movement::GridWalk, PrefetchMode::Directional},
      {"grid_walk", "neighbor_4", Movement::GridWalk, PrefetchMode::Neighbor4},
  };

  std::vector<BenchConfig> configs;
  for (bool cold : {true, false})
    for (const Strategy &s : strategies)
      configs.push_back({cold, s.movement, s.method, s.move, s.prefetch});
  return configs;
}

bool isSelected(const BenchConfig &config, const Options &options) {
  if (options.only == "cold" && !config.cold)
    return false;
  if (options.only == "warm" && config.cold)
    return false;
  return options.configName.empty() || options.configName == config.name();
}
