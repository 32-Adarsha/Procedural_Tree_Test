#pragma once

#include <filesystem>
#include <string>

// Benchmarks refuse to run from an unoptimized build: at -O0 tree generation
// is ~35x slower, which would distort every comparison.
#ifdef __OPTIMIZE__
inline constexpr bool kOptimizedBuild = true;
#else
inline constexpr bool kOptimizedBuild = false;
#endif

inline constexpr const char *kUnoptimizedMessage =
    "Refusing to benchmark an unoptimized build. Configure with "
    "-DCMAKE_BUILD_TYPE=Release or pass --allow-unoptimized.\n";

// A read only counts as "cold" if at most this fraction of the file was in
// the page cache right before it (see io/PageCache.h).
inline constexpr double kColdResidencyMax = 0.05;

// Creates the folder an output file goes into, if there is one.
inline void makeParentDir(const std::string &file) {
  std::filesystem::path parent = std::filesystem::path(file).parent_path();
  if (!parent.empty())
    std::filesystem::create_directories(parent);
}
