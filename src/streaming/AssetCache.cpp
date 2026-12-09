#include "streaming/AssetCache.h"

AssetCache::AssetCache(size_t maxBytes) : maxBytes_(maxBytes) {}

bool AssetCache::contains(const std::string &key) const {
  return index_.count(key) > 0;
}

bool AssetCache::get(const std::string &key, MeshPtr &mesh) {
  auto found = index_.find(key);
  if (found == index_.end())
    return false;
  // Move the entry to the front of the list (most recently used).
  entries_.splice(entries_.begin(), entries_, found->second);
  mesh = found->second->second;
  return true;
}

void AssetCache::put(const std::string &key, MeshPtr mesh) {
  if (!mesh)
    return;
  size_t bytes = mesh->memoryBytes();
  if (bytes > maxBytes_)
    return;

  auto existing = index_.find(key);
  if (existing != index_.end())
    remove(existing->second);

  // Evict from the back (least recently used) until the new mesh fits.
  while (currentBytes_ + bytes > maxBytes_ && !entries_.empty()) {
    remove(std::prev(entries_.end()));
    ++evictions_;
  }

  entries_.emplace_front(key, std::move(mesh));
  index_[key] = entries_.begin();
  currentBytes_ += bytes;
}

void AssetCache::remove(std::list<Entry>::iterator it) {
  currentBytes_ -= it->second->memoryBytes();
  index_.erase(it->first);
  entries_.erase(it);
}
