#include "AssetStreamer.h"

#include <filesystem>

namespace fs = std::filesystem;

AssetCache::AssetCache(size_t maxBytes) : maxBytes_(maxBytes) {}

bool AssetCache::contains(const std::string &key) const {
  return map_.find(key) != map_.end();
}

bool AssetCache::get(const std::string &key,
                     std::shared_ptr<const TreeMeshData> &out) {
  auto it = map_.find(key);
  if (it == map_.end()) {
    ++misses_;
    return false;
  }
  lru_.splice(lru_.begin(), lru_, it->second);
  out = it->second->second;
  ++hits_;
  return true;
}

void AssetCache::put(const std::string &key,
                     std::shared_ptr<const TreeMeshData> data) {
  if (!data)
    return;

  const size_t itemBytes = data->memoryBytes();
  if (itemBytes > maxBytes_) {
    return;
  }

  auto existing = map_.find(key);
  if (existing != map_.end()) {
    currentBytes_ -= existing->second->second->memoryBytes();
    lru_.erase(existing->second);
    map_.erase(existing);
  }

  while (currentBytes_ + itemBytes > maxBytes_ && !lru_.empty()) {
    auto last = std::prev(lru_.end());
    currentBytes_ -= last->second->memoryBytes();
    map_.erase(last->first);
    lru_.pop_back();
    ++evictions_;
  }

  lru_.emplace_front(key, data);
  map_[key] = lru_.begin();
  currentBytes_ += itemBytes;
}

void AssetCache::clear() {
  lru_.clear();
  map_.clear();
  currentBytes_ = 0;
  hits_ = 0;
  misses_ = 0;
  evictions_ = 0;
}

BackgroundPrefetcher::BackgroundPrefetcher(bool noCache) : noCache_(noCache) {
  worker_ = std::thread(&BackgroundPrefetcher::workerLoop, this);
}

BackgroundPrefetcher::~BackgroundPrefetcher() {
  {
    std::lock_guard<std::mutex> lock(mutex_);
    stop_ = true;
  }
  cv_.notify_all();
  if (worker_.joinable()) {
    worker_.join();
  }
}

void BackgroundPrefetcher::enqueue(const std::string &key,
                                   const std::string &filePath) {
  std::lock_guard<std::mutex> lock(mutex_);
  if (ready_.find(key) != ready_.end() ||
      pendingOrActive_.find(key) != pendingOrActive_.end()) {
    return;
  }
  pendingOrActive_.insert(key);
  queue_.push_back({key, filePath});
  cv_.notify_one();
}

std::shared_ptr<const TreeMeshData>
BackgroundPrefetcher::takeReady(const std::string &key) {
  std::lock_guard<std::mutex> lock(mutex_);
  auto it = ready_.find(key);
  if (it == ready_.end())
    return nullptr;
  auto ptr = std::move(it->second);
  ready_.erase(it);
  return ptr;
}

std::shared_ptr<const TreeMeshData>
BackgroundPrefetcher::waitFor(const std::string &key) {
  std::unique_lock<std::mutex> lock(mutex_);
  doneCv_.wait(lock, [&]() {
    return stop_ || ready_.find(key) != ready_.end() ||
           pendingOrActive_.find(key) == pendingOrActive_.end();
  });
  auto it = ready_.find(key);
  if (it == ready_.end())
    return nullptr;
  auto ptr = std::move(it->second);
  ready_.erase(it);
  return ptr;
}

void BackgroundPrefetcher::reset() {
  std::unique_lock<std::mutex> lock(mutex_);
  // Queued requests will never run, so they are no longer pending; only the
  // request the worker is loading right now remains to be waited for.
  for (const Request &req : queue_)
    pendingOrActive_.erase(req.key);
  queue_.clear();
  doneCv_.wait(lock, [&]() { return pendingOrActive_.empty(); });
  ready_.clear();
  bytesRequested_ = 0;
  completedCount_ = 0;
}

std::vector<std::pair<std::string, std::shared_ptr<const TreeMeshData>>>
BackgroundPrefetcher::drainReady() {
  std::lock_guard<std::mutex> lock(mutex_);
  std::vector<std::pair<std::string, std::shared_ptr<const TreeMeshData>>> out(
      std::make_move_iterator(ready_.begin()),
      std::make_move_iterator(ready_.end()));
  ready_.clear();
  return out;
}

size_t BackgroundPrefetcher::readyBytes() const {
  std::lock_guard<std::mutex> lock(mutex_);
  size_t total = 0;
  for (const auto &entry : ready_)
    total += entry.second->memoryBytes();
  return total;
}

void BackgroundPrefetcher::workerLoop() {
  while (true) {
    Request req;
    {
      std::unique_lock<std::mutex> lock(mutex_);
      cv_.wait(lock, [&]() { return stop_ || !queue_.empty(); });
      if (stop_ && queue_.empty())
        return;
      req = std::move(queue_.front());
      queue_.pop_front();
    }

    auto mesh = std::make_shared<TreeMeshData>();
    std::error_code ec;
    uint64_t fsize = fs::file_size(req.filePath, ec);
    if (!ec) {
      bytesRequested_.fetch_add(fsize);
    }
    bool ok = loadTreeMeshBinary(req.filePath, *mesh, noCache_);

    {
      std::lock_guard<std::mutex> lock(mutex_);
      pendingOrActive_.erase(req.key);
      if (ok) {
        ready_[req.key] = std::move(mesh);
        completedCount_.fetch_add(1);
      }
    }
    doneCv_.notify_all();
  }
}
