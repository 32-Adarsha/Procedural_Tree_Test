#pragma once

#include <algorithm>
#include <chrono>
#include <cmath>
#include <numeric>
#include <vector>

using Clock = std::chrono::steady_clock;

// True when compiled with optimizations (-O1 or higher). Benchmarks refuse to
// run otherwise: -O0 makes generation ~35x slower and skews every comparison.
#ifdef __OPTIMIZE__
inline constexpr bool kOptimizedBuild = true;
#else
inline constexpr bool kOptimizedBuild = false;
#endif

inline constexpr const char *kUnoptimizedMessage =
    "Refusing to benchmark an unoptimized build. Configure with "
    "-DCMAKE_BUILD_TYPE=Release or pass --allow-unoptimized.\n";

struct Stats {
  double mean = 0.0;
  double stddev = 0.0;
};

inline Stats computeStats(const std::vector<double> &vals) {
  if (vals.empty())
    return {};
  double mean = std::accumulate(vals.begin(), vals.end(), 0.0) /
                static_cast<double>(vals.size());
  double sq = 0.0;
  for (double x : vals)
    sq += (x - mean) * (x - mean);
  return {mean, std::sqrt(sq / static_cast<double>(vals.size()))};
}

inline double percentile95(std::vector<double> vals) {
  if (vals.empty())
    return 0.0;
  std::sort(vals.begin(), vals.end());
  size_t idx = static_cast<size_t>(std::ceil(0.95 * vals.size())) - 1;
  if (idx >= vals.size())
    idx = vals.size() - 1;
  return vals[idx];
}

inline double elapsedMs(Clock::time_point start, Clock::time_point end) {
  return std::chrono::duration<double, std::milli>(end - start).count();
}

template <typename Fn> inline double timeMs(Fn &&fn) {
  auto t0 = Clock::now();
  fn();
  return elapsedMs(t0, Clock::now());
}
