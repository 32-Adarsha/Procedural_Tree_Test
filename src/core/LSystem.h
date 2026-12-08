#pragma once

#include <cstddef>
#include <map>
#include <string>

// Limits that keep a bad rule (for example one typed into the viewer, like
// X -> XXXXXXXXXX) from using up all memory.
// Longest command string we will build: 64 Mi characters.
constexpr size_t kMaxLSystemLength = size_t{64} << 20;
// Most 'F'/'X' commands we will draw. One 'F' adds about 756 bytes of mesh,
// so 1 Mi commands is at most ~0.75 GB. The largest benchmark tree uses ~40 K.
constexpr size_t kMaxDrawCommands = size_t{1} << 20;

// Applies the rewrite rules to the axiom `iterations` times. Characters
// without a rule are copied unchanged. Returns "" if the result would go
// over one of the limits above.
std::string expandLSystem(const std::string &axiom,
                          const std::map<char, std::string> &rules,
                          int iterations);
