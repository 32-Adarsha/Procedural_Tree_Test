#include "check.h"
#include "io/PageCache.h"

#include <cstdio>
#include <cstdlib>
#include <fcntl.h>
#include <fstream>
#include <iostream>
#include <unistd.h>
#include <vector>

namespace {

const std::string kCachedPath = "/tmp/test_pagecache_cached.bin";
const std::string kUncachedPath = "/tmp/test_pagecache_uncached.bin";

// Copies src -> dst with F_NOCACHE on both descriptors and page-aligned
// buffers, so dst's pages are not left in the page cache.
void uncachedCopy(const std::string &src, const std::string &dst) {
  int in = open(src.c_str(), O_RDONLY);
  int out = open(dst.c_str(), O_WRONLY | O_CREAT | O_TRUNC, 0644);
  CHECK(in >= 0 && out >= 0);
  CHECK(fcntl(in, F_NOCACHE, 1) == 0 && fcntl(out, F_NOCACHE, 1) == 0);
  const size_t chunk = size_t{1} << 20;
  void *buf = nullptr;
  CHECK(posix_memalign(&buf, 16384, chunk) == 0);
  ssize_t n;
  while ((n = read(in, buf, chunk)) > 0)
    CHECK(write(out, buf, static_cast<size_t>(n)) == n);
  fsync(out);
  close(in);
  close(out);
  free(buf);
}

void test_cached_file_is_resident() {
  std::vector<char> data(size_t{8} << 20, 'x');
  std::ofstream(kCachedPath, std::ios::binary).write(data.data(), data.size());
  std::ifstream(kCachedPath, std::ios::binary).read(data.data(), data.size());
  CHECK(residentFraction({kCachedPath}) >= 0.9);
}

void test_uncached_copy_is_not_resident() {
  uncachedCopy(kCachedPath, kUncachedPath);
  CHECK(residentFraction({kUncachedPath}) <= 0.05);
  // Byte-weighted across files: one cached + one uncached of equal size.
  double both = residentFraction({kCachedPath, kUncachedPath});
  CHECK(both > 0.4 && both < 0.6);
}

void test_missing_file() {
  CHECK(residentFraction({"/nonexistent/x"}) == -1.0);
}

} // namespace

int main() {
  test_cached_file_is_resident();
  test_uncached_copy_is_not_resident();
  test_missing_file();
  std::remove(kCachedPath.c_str());
  std::remove(kUncachedPath.c_str());
  std::cout << "test_pagecache PASSED\n";
  return 0;
}
