#pragma once

#include "TreeMeshData.h"

#include <cstdint>

/// Parameter set for benchmark tree `variant` at L-system depth `iteration`.
/// Tiers: small = 5, medium = 6, large = 7. Shared by benchmarks and tests so
/// the generated geometry stays identical everywhere.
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
