#pragma once

#include "core/Mesh.h"

#include <cstddef>
#include <list>
#include <memory>
#include <string>
#include <unordered_map>
#include <utility>

// Loaded meshes are shared between the cache, the prefetcher and the caller.
using MeshPtr = std::shared_ptr<const TreeMeshData>;

// Least-recently-used cache of loaded meshes with a memory limit in bytes.
// When a new mesh does not fit, the meshes used longest ago are removed.
// Not thread-safe: only the main (frame) thread uses it.
class AssetCache {
public:
  explicit AssetCache(size_t maxBytes);

  // Returns true and sets `mesh` if `key` is cached. Marks it as just used.
  bool get(const std::string &key, MeshPtr &mesh);
  // Adds or replaces `key`. A mesh larger than the whole budget is not added.
  void put(const std::string &key, MeshPtr mesh);
  bool contains(const std::string &key) const;

  size_t currentBytes() const { return currentBytes_; }
  size_t maxBytes() const { return maxBytes_; }
  size_t entryCount() const { return index_.size(); }
  size_t evictions() const { return evictions_; }

private:
  using Entry = std::pair<std::string, MeshPtr>;

  void remove(std::list<Entry>::iterator it);

  size_t maxBytes_;
  size_t currentBytes_ = 0;
  size_t evictions_ = 0;

  std::list<Entry> entries_; // most recently used first
  std::unordered_map<std::string, std::list<Entry>::iterator> index_;
};
