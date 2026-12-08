#pragma once

#include "core/TreeParams.h"

#include <cstdint>
#include <string>

// The benchmark dataset: three size tiers, each grown to a different
// L-system depth, with several slightly different trees ("variants") each.
struct Tier {
  const char *name;
  int iteration;
};
inline constexpr Tier kTiers[] = {{"small", 5}, {"medium", 6}, {"large", 7}};

// File name (without folder and ".tmesh") of one tree, e.g. "medium_v3".
inline std::string meshKey(const char *tier, int variant) {
  return std::string(tier) + "_v" + std::to_string(variant);
}

// Parameters of benchmark tree number `variant` at L-system depth
// `iteration`. The benchmarks and the tests both use this, so they always
// work on exactly the same trees.
inline TreeParams makeVariantParams(int iteration, int variant) {
  TreeParams p;
  p.rules['F'] = "F";
  p.rules['X'] = "F[&X]F[\\\\\\&X]F[////&X]F[||&X]";
  p.iteration = iteration;
  p.angle = 26.0f + (variant % 10) * 1.4f;
  p.length = 0.06f + (variant % 5) * 0.008f;
  p.reductionFactor = 0.48f + (variant % 4) * 0.03f;
  p.leafSize = 0.007f + (variant % 3) * 0.001f;
  p.flowerSize = 0.004f + (variant % 3) * 0.001f;
  p.seed = static_cast<uint32_t>(1000 + variant * 37 + iteration);
  return p;
}
