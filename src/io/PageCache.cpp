#include "io/PageCache.h"

#include <fcntl.h>
#include <sys/mman.h>
#include <sys/stat.h>
#include <unistd.h>

namespace {

// Counts the pages of one file and how many of them are in the page cache.
// Returns false on error.
bool countResidentPages(const std::string &path, size_t &pages,
                        size_t &resident) {
  pages = resident = 0;
  int fd = ::open(path.c_str(), O_RDONLY);
  if (fd < 0)
    return false;
  struct stat info;
  if (::fstat(fd, &info) != 0) {
    ::close(fd);
    return false;
  }
  size_t bytes = static_cast<size_t>(info.st_size);
  if (bytes == 0) { // nothing to map
    ::close(fd);
    return true;
  }

  // Mapping a file does not load it. mincore() then tells us which pages
  // are already in memory.
  void *addr = ::mmap(nullptr, bytes, PROT_READ, MAP_SHARED, fd, 0);
  ::close(fd);
  if (addr == MAP_FAILED)
    return false;

  size_t pageSize = static_cast<size_t>(getpagesize());
  pages = (bytes + pageSize - 1) / pageSize;
  std::vector<char> status(pages);
  bool ok = ::mincore(addr, bytes, status.data()) == 0;
  ::munmap(addr, bytes);
  if (!ok)
    return false;

  for (char s : status)
    if (s & MINCORE_INCORE)
      ++resident;
  return true;
}

} // namespace

double residentFraction(const std::vector<std::string> &paths) {
  size_t totalPages = 0, totalResident = 0;
  for (const std::string &path : paths) {
    size_t pages, resident;
    if (!countResidentPages(path, pages, resident))
      return -1.0;
    totalPages += pages;
    totalResident += resident;
  }
  if (totalPages == 0)
    return 0.0;
  return static_cast<double>(totalResident) / totalPages;
}
