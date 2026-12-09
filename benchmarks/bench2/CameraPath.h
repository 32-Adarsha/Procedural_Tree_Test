#pragma once

#include "Configs.h"

#include <random>
#include <vector>

// Moves a simulated camera through the regions and guesses where it will go
// next (for prefetching).
//
// The regions are laid out on a grid 5 wide: region i is at column i % 5,
// row i / 5 (20 regions = 5 x 4). The camera starts in region 0 heading in
// the +x direction. A fixed random seed makes every run take the same path.
class CameraPath {
public:
  static constexpr int kGridWidth = 5;

  // numRegions must be a positive multiple of kGridWidth.
  CameraPath(Movement movement, int numRegions);

  int region() const { return region_; }

  // Moves to the next region.
  void move();

  // Regions to load ahead of time with the given prefetch mode.
  std::vector<int> predictNext(PrefetchMode mode) const;

private:
  std::vector<int> neighbors(int region) const;
  bool onGrid(int x, int y) const;
  void stepGridWalk();

  Movement movement_;
  int numRegions_;
  int rows_;
  int region_ = 0;
  int dx_ = 1, dy_ = 0; // grid walk direction

  std::mt19937 rng_{42};
  std::uniform_int_distribution<int> randomRegion_;
};
