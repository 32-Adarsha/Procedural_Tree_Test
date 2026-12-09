#include "CameraPath.h"

CameraPath::CameraPath(Movement movement, int numRegions)
    : movement_(movement), numRegions_(numRegions),
      rows_(numRegions / kGridWidth), randomRegion_(0, numRegions - 1) {}

void CameraPath::move() {
  switch (movement_) {
  case Movement::Sequential:
    region_ = (region_ + 1) % numRegions_;
    break;
  case Movement::Random:
    region_ = randomRegion_(rng_);
    break;
  case Movement::GridWalk:
    stepGridWalk();
    break;
  }
}

std::vector<int> CameraPath::predictNext(PrefetchMode mode) const {
  switch (mode) {
  case PrefetchMode::None:
    return {};
  case PrefetchMode::Neighbor4:
    return neighbors(region_);
  case PrefetchMode::Directional:
    break;
  }

  if (movement_ != Movement::GridWalk)
    return {(region_ + 1) % numRegions_}; // guess: the next one in order

  // Guess: the walk keeps going straight.
  int x = region_ % kGridWidth + dx_;
  int y = region_ / kGridWidth + dy_;
  if (onGrid(x, y))
    return {y * kGridWidth + x};
  return {};
}

bool CameraPath::onGrid(int x, int y) const {
  return x >= 0 && x < kGridWidth && y >= 0 && y < rows_;
}

// Right, left, down, up (only those inside the grid).
std::vector<int> CameraPath::neighbors(int region) const {
  const int dx[4] = {1, -1, 0, 0};
  const int dy[4] = {0, 0, 1, -1};
  int x = region % kGridWidth, y = region / kGridWidth;

  std::vector<int> result;
  for (int i = 0; i < 4; ++i) {
    if (onGrid(x + dx[i], y + dy[i]))
      result.push_back((y + dy[i]) * kGridWidth + x + dx[i]);
  }
  return result;
}

// Keeps going straight 60% of the time (if it can), otherwise turns to a
// random neighbour.
void CameraPath::stepGridWalk() {
  int x = region_ % kGridWidth, y = region_ / kGridWidth;
  std::uniform_int_distribution<int> percent(0, 99);
  if (onGrid(x + dx_, y + dy_) && percent(rng_) < 60) {
    region_ = (y + dy_) * kGridWidth + x + dx_;
    return;
  }

  std::vector<int> options = neighbors(region_);
  std::uniform_int_distribution<size_t> pick(0, options.size() - 1);
  int next = options[pick(rng_)];
  dx_ = next % kGridWidth - x;
  dy_ = next / kGridWidth - y;
  region_ = next;
}
