#pragma once

#include <string>
#include <vector>

/// A read only counts as "cold" if at most this fraction of the file's pages
/// was in the OS page cache just before it.
constexpr double kColdResidencyMax = 0.05;

/// Fraction (0..1, weighted by bytes across all files) of the files' pages that
/// are currently resident in the OS page cache, measured with mincore().
/// Returns -1.0 if any file cannot be opened or mapped.
double residentFraction(const std::vector<std::string> &paths);
