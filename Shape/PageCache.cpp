#include "PageCache.h"

#include <fcntl.h>
#include <sys/mman.h>
#include <sys/stat.h>
#include <unistd.h>

double residentFraction(const std::vector<std::string> &paths) {
  const size_t pageSize = static_cast<size_t>(getpagesize());
  size_t totalPages = 0, residentPages = 0;

  for (const std::string &path : paths) {
    int fd = ::open(path.c_str(), O_RDONLY);
    if (fd < 0) {
      return -1.0;
    }
    struct stat st;
    if (::fstat(fd, &st) != 0) {
      ::close(fd);
      return -1.0;
    }
    const size_t bytes = static_cast<size_t>(st.st_size);
    if (bytes == 0) {
      ::close(fd);
      continue;
    }
    // Mapping without touching the pages does not load them; mincore() then
    // reports which pages the page cache already holds.
    void *addr = ::mmap(nullptr, bytes, PROT_READ, MAP_SHARED, fd, 0);
    ::close(fd);
    if (addr == MAP_FAILED) {
      return -1.0;
    }
    const size_t pages = (bytes + pageSize - 1) / pageSize;
    std::vector<char> status(pages);
    const bool ok = ::mincore(addr, bytes, status.data()) == 0;
    ::munmap(addr, bytes);
    if (!ok) {
      return -1.0;
    }
    for (char s : status) {
      residentPages += (s & MINCORE_INCORE) ? 1 : 0;
    }
    totalPages += pages;
  }
  return totalPages == 0 ? 0.0
                         : static_cast<double>(residentPages) / totalPages;
}
