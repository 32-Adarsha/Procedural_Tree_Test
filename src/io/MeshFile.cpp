#include "io/MeshFile.h"

#include <array>
#include <cerrno>
#include <chrono>
#include <cstdint>
#include <cstring>
#include <fcntl.h>
#include <iostream>
#include <sys/stat.h>
#include <unistd.h>

// The file is read with plain POSIX calls (open/read) instead of iostreams,
// because F_NOCACHE needs a file descriptor and the benchmarks want to time
// the raw reads without any extra buffering.

namespace {

using Clock = std::chrono::steady_clock;

double msBetween(Clock::time_point start, Clock::time_point end) {
  return std::chrono::duration<double, std::milli>(end - start).count();
}

constexpr uint32_t kMagic = 0x54524545; // "TREE"
constexpr uint32_t kVersion = 1;

struct PartCounts {
  uint64_t vertices;
  uint64_t indices;
};

struct FileHeader {
  uint32_t magic;
  uint32_t version;
  PartCounts parts[3]; // trunk, leaves, flowers
};
static_assert(sizeof(FileHeader) == 56, "the header size is part of the file format");

// The three parts of a tree in the order they are stored in the file.
std::array<MeshBuffers *, 3> partsOf(TreeMeshData &mesh) {
  return {&mesh.trunk, &mesh.leaves, &mesh.flowers};
}
std::array<const MeshBuffers *, 3> partsOf(const TreeMeshData &mesh) {
  return {&mesh.trunk, &mesh.leaves, &mesh.flowers};
}

// read() and write() may handle fewer bytes than asked, so loop until done.
bool writeAll(int fd, const void *data, size_t bytes) {
  const char *ptr = static_cast<const char *>(data);
  while (bytes > 0) {
    ssize_t n = ::write(fd, ptr, bytes);
    if (n <= 0)
      return false;
    ptr += n;
    bytes -= static_cast<size_t>(n);
  }
  return true;
}

bool readAll(int fd, void *data, size_t bytes) {
  char *ptr = static_cast<char *>(data);
  while (bytes > 0) {
    ssize_t n = ::read(fd, ptr, bytes);
    if (n <= 0)
      return false;
    ptr += n;
    bytes -= static_cast<size_t>(n);
  }
  return true;
}

// Opens the file for reading, with F_NOCACHE if asked. Returns -1 on error.
int openForReading(const std::string &path, bool noCache) {
  int fd = ::open(path.c_str(), O_RDONLY);
  if (fd < 0 || !noCache)
    return fd;
#ifdef F_NOCACHE
  if (::fcntl(fd, F_NOCACHE, 1) == 0)
    return fd;
  std::cerr << "Error: fcntl(F_NOCACHE) failed for " << path << ": "
            << std::strerror(errno) << "\n";
#else
  std::cerr << "Error: F_NOCACHE is unsupported on this platform (" << path
            << ")\n";
#endif
  ::close(fd);
  return -1;
}

// The counts in the header must describe exactly the rest of the file. This
// way a broken or malicious header can never make us allocate a huge amount
// of memory. Dividing instead of multiplying avoids integer overflow.
bool headerMatchesFileSize(const FileHeader &header, uint64_t fileSize) {
  if (fileSize < sizeof(FileHeader))
    return false;
  uint64_t remaining = fileSize - sizeof(FileHeader);
  for (const PartCounts &part : header.parts) {
    if (part.vertices > remaining / sizeof(Vertex))
      return false;
    remaining -= part.vertices * sizeof(Vertex);
    if (part.indices > remaining / sizeof(unsigned int))
      return false;
    remaining -= part.indices * sizeof(unsigned int);
  }
  return remaining == 0;
}

bool readHeader(int fd, FileHeader &header) {
  struct stat info;
  return readAll(fd, &header, sizeof(header)) && header.magic == kMagic &&
         header.version == kVersion && ::fstat(fd, &info) == 0 &&
         headerMatchesFileSize(header, static_cast<uint64_t>(info.st_size));
}

// Opens the file and reads its header. Returns -1 if either fails.
int openAndReadHeader(const std::string &path, bool noCache,
                      FileHeader &header) {
  int fd = openForReading(path, noCache);
  if (fd >= 0 && !readHeader(fd, header)) {
    ::close(fd);
    return -1;
  }
  return fd;
}

void allocateParts(const FileHeader &header, TreeMeshData &mesh) {
  auto parts = partsOf(mesh);
  for (int i = 0; i < 3; ++i) {
    parts[i]->vertices.resize(static_cast<size_t>(header.parts[i].vertices));
    parts[i]->indices.resize(static_cast<size_t>(header.parts[i].indices));
  }
}

bool readParts(int fd, TreeMeshData &mesh) {
  for (MeshBuffers *part : partsOf(mesh)) {
    if (!readAll(fd, part->vertices.data(), part->vertices.size() * sizeof(Vertex)) ||
        !readAll(fd, part->indices.data(), part->indices.size() * sizeof(unsigned int)))
      return false;
  }
  return true;
}

bool sizesMatchHeader(const TreeMeshData &mesh, const FileHeader &header) {
  auto parts = partsOf(mesh);
  for (int i = 0; i < 3; ++i) {
    if (parts[i]->vertices.size() != header.parts[i].vertices ||
        parts[i]->indices.size() != header.parts[i].indices)
      return false;
  }
  return true;
}

} // namespace

bool saveMesh(const std::string &path, const TreeMeshData &mesh) {
  int fd = ::open(path.c_str(), O_WRONLY | O_CREAT | O_TRUNC, 0644);
  if (fd < 0)
    return false;

  FileHeader header{};
  header.magic = kMagic;
  header.version = kVersion;
  auto parts = partsOf(mesh);
  for (int i = 0; i < 3; ++i)
    header.parts[i] = {parts[i]->vertices.size(), parts[i]->indices.size()};

  bool ok = writeAll(fd, &header, sizeof(header));
  for (const MeshBuffers *part : parts) {
    ok = ok &&
         writeAll(fd, part->vertices.data(), part->vertices.size() * sizeof(Vertex)) &&
         writeAll(fd, part->indices.data(), part->indices.size() * sizeof(unsigned int));
  }
  ::close(fd);
  return ok;
}

bool loadMeshTimed(const std::string &path, TreeMeshData &mesh, bool noCache,
                   LoadTimes &times) {
  auto start = Clock::now();
  FileHeader header;
  int fd = openAndReadHeader(path, noCache, header);
  if (fd < 0)
    return false;

  auto allocStart = Clock::now();
  allocateParts(header, mesh);
  auto readStart = Clock::now();
  bool ok = readParts(fd, mesh);
  auto readEnd = Clock::now();
  ::close(fd);

  times.allocationMs = msBetween(allocStart, readStart);
  times.readMs = msBetween(readStart, readEnd);
  times.totalMs = msBetween(start, Clock::now());
  return ok;
}

bool loadMesh(const std::string &path, TreeMeshData &mesh, bool noCache) {
  LoadTimes unused;
  return loadMeshTimed(path, mesh, noCache, unused);
}

bool readMeshSize(const std::string &path, size_t &memoryBytes) {
  FileHeader header;
  int fd = openAndReadHeader(path, false, header);
  if (fd < 0)
    return false;
  ::close(fd);

  memoryBytes = 0;
  for (const PartCounts &part : header.parts)
    memoryBytes += part.vertices * sizeof(Vertex) + part.indices * sizeof(unsigned int);
  return true;
}

bool allocateFromHeader(const std::string &path, TreeMeshData &mesh,
                        double &allocationMs) {
  FileHeader header;
  int fd = openAndReadHeader(path, false, header);
  if (fd < 0)
    return false;
  ::close(fd);

  auto start = Clock::now();
  allocateParts(header, mesh);
  allocationMs = msBetween(start, Clock::now());
  return true;
}

bool readIntoAllocated(const std::string &path, TreeMeshData &mesh,
                       bool noCache, double &readMs) {
  FileHeader header;
  int fd = openAndReadHeader(path, noCache, header);
  if (fd < 0)
    return false;
  if (!sizesMatchHeader(mesh, header)) {
    ::close(fd);
    return false;
  }

  auto start = Clock::now();
  bool ok = readParts(fd, mesh);
  readMs = msBetween(start, Clock::now());
  ::close(fd);
  return ok;
}
