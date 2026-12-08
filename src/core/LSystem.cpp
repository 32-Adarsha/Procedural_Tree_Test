#include "core/LSystem.h"

#include <algorithm>

namespace {

// 'F' (branch segment) and 'X' (leaf or flower) are the commands that
// produce geometry.
size_t countDrawCommands(const std::string &commands) {
  return std::count(commands.begin(), commands.end(), 'F') +
         std::count(commands.begin(), commands.end(), 'X');
}

} // namespace

std::string expandLSystem(const std::string &axiom,
                          const std::map<char, std::string> &rules,
                          int iterations) {
  std::string current = axiom;
  for (int i = 0; i < iterations; ++i) {
    std::string next;
    next.reserve(std::min(current.size() * 4, kMaxLSystemLength));
    for (char c : current) {
      auto rule = rules.find(c);
      if (rule != rules.end())
        next += rule->second;
      else
        next += c;

      // Checked per character so a runaway rule stops before it allocates.
      if (next.size() > kMaxLSystemLength)
        return "";
    }
    if (countDrawCommands(next) > kMaxDrawCommands)
      return "";
    current = std::move(next);
  }
  return current;
}
