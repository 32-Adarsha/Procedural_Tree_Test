#pragma once

#include "streaming/AssetCache.h"

#include <atomic>
#include <condition_variable>
#include <cstdint>
#include <deque>
#include <mutex>
#include <string>
#include <thread>
#include <unordered_map>
#include <unordered_set>
#include <utility>
#include <vector>

// Loads meshes from disk on a background thread, so the main thread can ask
// for the next region's trees before it needs them.
//
// A mesh is "pending" from enqueue() until the worker has loaded it, then
// "ready" until the main thread takes it with waitFor() or drainReady().
class Prefetcher {
public:
  // noCache: open files with F_NOCACHE (see io/MeshFile.h).
  explicit Prefetcher(bool noCache);
  ~Prefetcher();

  Prefetcher(const Prefetcher &) = delete;
  Prefetcher &operator=(const Prefetcher &) = delete;

  // Queues a load, unless `key` is already pending or ready.
  void enqueue(const std::string &key, const std::string &filePath);

  // Takes the mesh for `key`, first waiting for it if it is still pending.
  // Returns nullptr if it was never queued or failed to load.
  MeshPtr waitFor(const std::string &key);

  // Takes all ready meshes, so the caller can put them in its own cache.
  std::vector<std::pair<std::string, MeshPtr>> drainReady();

  // Memory held by ready meshes that nobody has taken yet.
  size_t readyBytes() const;

  // Drops queued loads, waits for the one in progress, then forgets all
  // ready meshes and resets the counters. The worker keeps running.
  void reset();

  uint64_t bytesRequested() const { return bytesRequested_; }
  size_t completedCount() const { return completedCount_; }

private:
  struct Request {
    std::string key;
    std::string filePath;
  };

  void workerLoop();

  bool noCache_;
  bool stop_ = false;

  mutable std::mutex mutex_;
  std::condition_variable workAvailable_; // signalled on enqueue and stop
  std::condition_variable loadFinished_;  // signalled after every load

  std::deque<Request> queue_;
  std::unordered_set<std::string> pending_; // queued or loading
  std::unordered_map<std::string, MeshPtr> ready_;

  std::atomic<uint64_t> bytesRequested_{0}; // file bytes the worker read
  std::atomic<size_t> completedCount_{0};

  std::thread worker_; // last member, so it starts after the others exist
};
