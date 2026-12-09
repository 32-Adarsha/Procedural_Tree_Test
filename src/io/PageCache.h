#pragma once

#include <string>
#include <vector>

// How much of the given files is currently in the OS page cache (RAM), as a
// fraction from 0 to 1, weighted by file size. Measured with mincore().
// Returns -1.0 if a file cannot be opened or mapped.
//
// The benchmarks use this to check that a "cold" read really starts with
// the file out of memory.
double residentFraction(const std::vector<std::string> &paths);
