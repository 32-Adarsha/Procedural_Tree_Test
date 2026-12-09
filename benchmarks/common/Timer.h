#pragma once

#include <chrono>

using Clock = std::chrono::steady_clock;

inline double elapsedMs(Clock::time_point start, Clock::time_point end) {
  return std::chrono::duration<double, std::milli>(end - start).count();
}

// Runs fn() and returns how long it took in milliseconds.
template <typename Fn> double timeMs(Fn &&fn) {
  auto start = Clock::now();
  fn();
  return elapsedMs(start, Clock::now());
}
