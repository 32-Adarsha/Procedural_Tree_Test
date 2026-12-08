#pragma once

#include "TreeMeshData.h"

#include <atomic>
#include <condition_variable>
#include <cstddef>
#include <deque>
#include <list>
#include <memory>
#include <mutex>
#include <string>
#include <thread>
#include <unordered_map>
#include <unordered_set>
#include <utility>
#include <vector>

/// Memory-bounded LRU cache for loaded TreeMeshData assets.
class AssetCache {
public:
  explicit AssetCache(size_t maxBytes);

  bool get(const std::string &key, std::shared_ptr<const TreeMeshData> &out);
  void put(const std::string &key, std::shared_ptr<const TreeMeshData> data);
  bool contains(const std::string &key) const;
  void clear();

  size_t currentBytes() const { return currentBytes_; }
  size_t maxBytes() const { return maxBytes_; }
  size_t entryCount() const { return map_.size(); }
  size_t hits() const { return hits_; }
  size_t misses() const { return misses_; }
  size_t evictions() const { return evictions_; }

private:
  using ListIter =
      std::list<std::pair<std::string, std::shared_ptr<const TreeMeshData>>>::iterator;

  size_t maxBytes_;
  size_t currentBytes_ = 0;
  size_t hits_ = 0;
  size_t misses_ = 0;
  size_t evictions_ = 0;

  std::list<std::pair<std::string, std::shared_ptr<const TreeMeshData>>> lru_;
  std::unordered_map<std::string, ListIter> map_;
};

/// Background worker thread that asynchronously loads TreeMeshData from disk.
class BackgroundPrefetcher {
public:
  explicit BackgroundPrefetcher(bool noCache = true);
  ~BackgroundPrefetcher();

  BackgroundPrefetcher(const BackgroundPrefetcher &) = delete;
  BackgroundPrefetcher &operator=(const BackgroundPrefetcher &) = delete;

  /// Enqueues an asset for background loading if not already queued/ready.
  void enqueue(const std::string &key, const std::string &filePath);

  /// Takes a completed asset if ready; returns nullptr otherwise.
  std::shared_ptr<const TreeMeshData> takeReady(const std::string &key);

  /// If the asset is currently queued or loading, waits until it finishes
  /// and returns it; returns nullptr if not tracked.
  std::shared_ptr<const TreeMeshData> waitFor(const std::string &key);

  /// Clears pending/ready state (does not stop the worker thread).
  void reset();

  /// Removes and returns every completed asset, so the caller can move them
  /// into its own (budgeted) cache.
  std::vector<std::pair<std::string, std::shared_ptr<const TreeMeshData>>>
  drainReady();

  /// Bytes held by completed assets that have not been taken or drained yet.
  size_t readyBytes() const;

  uint64_t bytesRequested() const { return bytesRequested_.load(); }
  size_t completedCount() const { return completedCount_.load(); }

private:
  void workerLoop();

  struct Request {
    std::string key;
    std::string filePath;
  };

  bool noCache_;
  bool stop_ = false;
  std::thread worker_;
  mutable std::mutex mutex_;
  std::condition_variable cv_;
  std::condition_variable doneCv_;

  std::deque<Request> queue_;
  std::unordered_set<std::string> pendingOrActive_;
  std::unordered_map<std::string, std::shared_ptr<const TreeMeshData>> ready_;

  std::atomic<uint64_t> bytesRequested_{0};
  std::atomic<size_t> completedCount_{0};
};
