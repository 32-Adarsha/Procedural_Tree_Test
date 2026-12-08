#pragma once

#include <cstdio>
#include <cstdlib>

// Like assert(), but never compiled out: tests stay meaningful in Release
// builds (where NDEBUG removes assert and any side effects inside it).
#define CHECK(expr)                                                            \
  do {                                                                         \
    if (!(expr)) {                                                             \
      std::fprintf(stderr, "CHECK failed: %s (%s:%d)\n", #expr, __FILE__,      \
                   __LINE__);                                                  \
      std::exit(1);                                                            \
    }                                                                          \
  } while (0)
