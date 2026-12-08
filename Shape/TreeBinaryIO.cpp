#include "TreeMeshData.h"

#include <cerrno>
#include <chrono>
#include <cstring>
#include <fcntl.h>
#include <sys/stat.h>
#include <iostream>
#include <unistd.h>

namespace {

using Clock = std::chrono::steady_clock;

double elapsedMs(Clock::time_point start, Clock::time_point end) {
  return std::chrono::duration<double, std::milli>(end - start).count();
}

// ============================================================================
// Section 1: Binary .tmesh File Header
// ============================================================================

constexpr uint32_t kTreeMeshMagic = 0x54524545; // "TREE"
constexpr uint32_t kTreeMeshVersion = 1;

struct BinaryHeader {
  uint32_t magic;
  uint32_t version;
  uint64_t trunkVertCount;
  uint64_t trunkIdxCount;
  uint64_t leafVertCount;
  uint64_t leafIdxCount;
  uint64_t flowerVertCount;
  uint64_t flowerIdxCount;
};

static_assert(std::is_trivially_copyable_v<BinaryHeader>,
              "BinaryHeader must be trivially copyable");

// ============================================================================
// Section 2: Low-Level POSIX Read / Write & Cache-Control Helpers
// ============================================================================

bool writeExact(int fd, const void *buf, size_t bytes) {
  const uint8_t *ptr = static_cast<const uint8_t *>(buf);
  size_t remaining = bytes;
  while (remaining > 0) {
    ssize_t written = ::write(fd, ptr, remaining);
    if (written <= 0) {
      return false;
    }
    ptr += written;
    remaining -= static_cast<size_t>(written);
  }
  return true;
}

bool readExact(int fd, void *buf, size_t bytes) {
  uint8_t *ptr = static_cast<uint8_t *>(buf);
  size_t remaining = bytes;
  while (remaining > 0) {
    ssize_t nread = ::read(fd, ptr, remaining);
    if (nread <= 0) {
      return false;
    }
    ptr += nread;
    remaining -= static_cast<size_t>(nread);
  }
  return true;
}

bool enableNoCacheIfRequested(int fd, bool noCache, const std::string &path) {
  if (!noCache) {
    return true;
  }
#ifdef F_NOCACHE
  if (::fcntl(fd, F_NOCACHE, 1) != 0) {
    std::cerr << "Error: fcntl(F_NOCACHE) failed for " << path << ": "
              << std::strerror(errno) << "\n";
    return false;
  }
  return true;
#else
  std::cerr << "Error: F_NOCACHE is unsupported on this platform (" << path
            << ")\n";
  return false;
#endif
}

// Total file size implied by the header; false if it overflows 64 bits.
bool expectedFileSize(const BinaryHeader &hdr, uint64_t &outBytes) {
  const uint64_t verts[3] = {hdr.trunkVertCount, hdr.leafVertCount,
                             hdr.flowerVertCount};
  const uint64_t idx[3] = {hdr.trunkIdxCount, hdr.leafIdxCount,
                           hdr.flowerIdxCount};
  uint64_t total = sizeof(BinaryHeader);
  for (int i = 0; i < 3; ++i) {
    uint64_t vBytes = 0, iBytes = 0;
    if (__builtin_mul_overflow(verts[i], sizeof(Vertex), &vBytes) ||
        __builtin_mul_overflow(idx[i], sizeof(unsigned int), &iBytes) ||
        __builtin_add_overflow(total, vBytes, &total) ||
        __builtin_add_overflow(total, iBytes, &total)) {
      return false;
    }
  }
  outBytes = total;
  return true;
}

// Reads and validates the header. Counts must match the actual file size, so
// a corrupt or hostile header can never trigger a huge allocation.
bool readHeader(int fd, BinaryHeader &hdr) {
  if (!readExact(fd, &hdr, sizeof(hdr)) || hdr.magic != kTreeMeshMagic ||
      hdr.version != kTreeMeshVersion) {
    return false;
  }
  struct stat st;
  uint64_t expected = 0;
  return ::fstat(fd, &st) == 0 && expectedFileSize(hdr, expected) &&
         expected == static_cast<uint64_t>(st.st_size);
}

bool writeMeshBuffers(int fd, const MeshBuffers &mb) {
  if (!mb.vertices.empty() &&
      !writeExact(fd, mb.vertices.data(),
                  mb.vertices.size() * sizeof(Vertex))) {
    return false;
  }
  if (!mb.indices.empty() &&
      !writeExact(fd, mb.indices.data(),
                  mb.indices.size() * sizeof(unsigned int))) {
    return false;
  }
  return true;
}

void allocateMeshBuffers(MeshBuffers &mb, uint64_t vertCount,
                         uint64_t idxCount) {
  mb.vertices.resize(static_cast<size_t>(vertCount));
  mb.indices.resize(static_cast<size_t>(idxCount));
}

bool readAllocatedMeshBuffers(int fd, MeshBuffers &mb) {
  if (!mb.vertices.empty() &&
      !readExact(fd, mb.vertices.data(),
                 mb.vertices.size() * sizeof(Vertex))) {
    return false;
  }
  if (!mb.indices.empty() &&
      !readExact(fd, mb.indices.data(),
                 mb.indices.size() * sizeof(unsigned int))) {
    return false;
  }
  return true;
}

bool buffersMatchHeader(const TreeMeshData &data, const BinaryHeader &hdr) {
  return data.trunk.vertices.size() == hdr.trunkVertCount &&
         data.trunk.indices.size() == hdr.trunkIdxCount &&
         data.leaves.vertices.size() == hdr.leafVertCount &&
         data.leaves.indices.size() == hdr.leafIdxCount &&
         data.flowers.vertices.size() == hdr.flowerVertCount &&
         data.flowers.indices.size() == hdr.flowerIdxCount;
}

} // namespace

// ============================================================================
// Section 3: Public Save, Inspect & Load API
// ============================================================================

bool saveTreeMeshBinary(const std::string &path, const TreeMeshData &data) {
  int fd = ::open(path.c_str(), O_WRONLY | O_CREAT | O_TRUNC, 0644);
  if (fd < 0) {
    return false;
  }

  BinaryHeader hdr{};
  hdr.magic = kTreeMeshMagic;
  hdr.version = kTreeMeshVersion;
  hdr.trunkVertCount = data.trunk.vertices.size();
  hdr.trunkIdxCount = data.trunk.indices.size();
  hdr.leafVertCount = data.leaves.vertices.size();
  hdr.leafIdxCount = data.leaves.indices.size();
  hdr.flowerVertCount = data.flowers.vertices.size();
  hdr.flowerIdxCount = data.flowers.indices.size();

  bool ok = writeExact(fd, &hdr, sizeof(hdr)) &&
            writeMeshBuffers(fd, data.trunk) &&
            writeMeshBuffers(fd, data.leaves) &&
            writeMeshBuffers(fd, data.flowers);

  ::close(fd);
  return ok;
}

bool inspectTreeMeshHeader(const std::string &path, size_t &outMemoryBytes) {
  int fd = ::open(path.c_str(), O_RDONLY);
  if (fd < 0) {
    return false;
  }

  BinaryHeader hdr{};
  bool ok = readHeader(fd, hdr);
  ::close(fd);
  if (!ok) {
    return false;
  }

  size_t totalVerts = static_cast<size_t>(
      hdr.trunkVertCount + hdr.leafVertCount + hdr.flowerVertCount);
  size_t totalIdx = static_cast<size_t>(
      hdr.trunkIdxCount + hdr.leafIdxCount + hdr.flowerIdxCount);
  outMemoryBytes =
      totalVerts * sizeof(Vertex) + totalIdx * sizeof(unsigned int);
  return true;
}

bool preallocateTreeMeshBuffers(const std::string &path, TreeMeshData &outData,
                                double &outAllocationMs) {
  int fd = ::open(path.c_str(), O_RDONLY);
  if (fd < 0) {
    return false;
  }

  BinaryHeader hdr{};
  bool ok = readHeader(fd, hdr);
  ::close(fd);
  if (!ok) {
    return false;
  }

  auto t0 = Clock::now();
  allocateMeshBuffers(outData.trunk, hdr.trunkVertCount, hdr.trunkIdxCount);
  allocateMeshBuffers(outData.leaves, hdr.leafVertCount, hdr.leafIdxCount);
  allocateMeshBuffers(outData.flowers, hdr.flowerVertCount, hdr.flowerIdxCount);
  outAllocationMs = elapsedMs(t0, Clock::now());
  return true;
}

bool readTreeMeshPreallocated(const std::string &path, TreeMeshData &outData,
                              bool noCache, double &outReadMs) {
  int fd = ::open(path.c_str(), O_RDONLY);
  if (fd < 0) {
    return false;
  }

  if (!enableNoCacheIfRequested(fd, noCache, path)) {
    ::close(fd);
    return false;
  }

  BinaryHeader hdr{};
  if (!readHeader(fd, hdr) || !buffersMatchHeader(outData, hdr)) {
    ::close(fd);
    return false;
  }

  auto t0 = Clock::now();
  bool ok = readAllocatedMeshBuffers(fd, outData.trunk) &&
            readAllocatedMeshBuffers(fd, outData.leaves) &&
            readAllocatedMeshBuffers(fd, outData.flowers);
  outReadMs = elapsedMs(t0, Clock::now());

  ::close(fd);
  return ok;
}

bool loadTreeMeshBinaryTimed(const std::string &path, TreeMeshData &outData,
                             bool noCache, LoadTimingBreakdown &outTiming) {
  auto totalStart = Clock::now();
  int fd = ::open(path.c_str(), O_RDONLY);
  if (fd < 0) {
    return false;
  }

  if (!enableNoCacheIfRequested(fd, noCache, path)) {
    ::close(fd);
    return false;
  }

  BinaryHeader hdr{};
  if (!readHeader(fd, hdr)) {
    ::close(fd);
    return false;
  }

  auto allocStart = Clock::now();
  allocateMeshBuffers(outData.trunk, hdr.trunkVertCount, hdr.trunkIdxCount);
  allocateMeshBuffers(outData.leaves, hdr.leafVertCount, hdr.leafIdxCount);
  allocateMeshBuffers(outData.flowers, hdr.flowerVertCount, hdr.flowerIdxCount);
  auto allocEnd = Clock::now();

  bool ok = readAllocatedMeshBuffers(fd, outData.trunk) &&
            readAllocatedMeshBuffers(fd, outData.leaves) &&
            readAllocatedMeshBuffers(fd, outData.flowers);
  auto readEnd = Clock::now();

  ::close(fd);

  outTiming.allocationMs = elapsedMs(allocStart, allocEnd);
  outTiming.readMs = elapsedMs(allocEnd, readEnd);
  outTiming.totalMs = elapsedMs(totalStart, Clock::now());
  return ok;
}

bool loadTreeMeshBinary(const std::string &path, TreeMeshData &outData,
                        bool noCache) {
  LoadTimingBreakdown unused;
  return loadTreeMeshBinaryTimed(path, outData, noCache, unused);
}
