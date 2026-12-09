#pragma once

#include "core/Mesh.h"

#include <string>

// Saving and loading trees as .tmesh files.
//
// File layout: a 56-byte header (magic "TREE", version, and the vertex and
// index counts of trunk, leaves and flowers), followed by the raw vertex and
// index arrays of trunk, leaves and flowers, in that order.
//
// `noCache` sets F_NOCACHE (macOS) on the file, so the read is not added to
// the OS page cache. Loading fails if F_NOCACHE cannot be set.

bool saveMesh(const std::string &path, const TreeMeshData &mesh);
bool loadMesh(const std::string &path, TreeMeshData &mesh, bool noCache = false);

// Same as loadMesh, but also reports how long each part took.
struct LoadTimes {
  double allocationMs = 0.0; // resizing the vectors
  double readMs = 0.0;       // reading the arrays from the file
  double totalMs = 0.0;      // open to close, including the header
};
bool loadMeshTimed(const std::string &path, TreeMeshData &mesh, bool noCache,
                   LoadTimes &times);

// The benchmarks use these three to time memory allocation and disk reads
// separately.

// Reads only the header and returns how many bytes the mesh needs in memory.
bool readMeshSize(const std::string &path, size_t &memoryBytes);

// Reads the header and resizes the mesh's vectors to match it.
bool allocateFromHeader(const std::string &path, TreeMeshData &mesh,
                        double &allocationMs);

// Reads the arrays into a mesh prepared by allocateFromHeader. Only the
// reads are timed. Fails if the mesh's sizes do not match the file.
bool readIntoAllocated(const std::string &path, TreeMeshData &mesh,
                       bool noCache, double &readMs);
