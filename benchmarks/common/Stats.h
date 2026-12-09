#pragma once

#include <algorithm>
#include <cmath>
#include <numeric>
#include <vector>

struct Stats {
  double mean = 0.0;
  double stddev = 0.0; // population standard deviation
};

// Empty input gives {0, 0}.
inline Stats computeStats(const std::vector<double> &values) {
  if (values.empty())
    return {};
  double n = static_cast<double>(values.size());
  double mean = std::accumulate(values.begin(), values.end(), 0.0) / n;
  double squares = 0.0;
  for (double x : values)
    squares += (x - mean) * (x - mean);
  return {mean, std::sqrt(squares / n)};
}

// 95th percentile, nearest-rank method (an actual sample, no interpolation).
inline double percentile95(std::vector<double> values) {
  if (values.empty())
    return 0.0;
  std::sort(values.begin(), values.end());
  size_t rank = static_cast<size_t>(std::ceil(0.95 * values.size()));
  return values[std::min(rank, values.size()) - 1];
}
