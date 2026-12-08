#include "streaming/Prefetcher.h"

#include "io/MeshFile.h"

#include <filesystem>

Prefetcher::Prefetcher(bool noCache)
    : noCache_(noCache), worker_(&Prefetcher::workerLoop, this) {}

Prefetcher::~Prefetcher() {
  {
    std::lock_guard<std::mutex> lock(mutex_);
    stop_ = true;
  }
  workAvailable_.notify_all();
  worker_.join();
}

void Prefetcher::enqueue(const std::string &key, const std::string &filePath) {
  std::lock_guard<std::mutex> lock(mutex_);
  if (ready_.count(key) || pending_.count(key))
    return;
  pending_.insert(key);
  queue_.push_back({key, filePath});
  workAvailable_.notify_one();
}

MeshPtr Prefetcher::waitFor(const std::string &key) {
  std::unique_lock<std::mutex> lock(mutex_);
  loadFinished_.wait(lock, [&] { return stop_ || !pending_.count(key); });

  auto found = ready_.find(key);
  if (found == ready_.end())
    return nullptr;
  MeshPtr mesh = std::move(found->second);
  ready_.erase(found);
  return mesh;
}

std::vector<std::pair<std::string, MeshPtr>> Prefetcher::drainReady() {
  std::lock_guard<std::mutex> lock(mutex_);
  std::vector<std::pair<std::string, MeshPtr>> meshes(ready_.begin(),
                                                      ready_.end());
  ready_.clear();
  return meshes;
}

size_t Prefetcher::readyBytes() const {
  std::lock_guard<std::mutex> lock(mutex_);
  size_t total = 0;
  for (const auto &entry : ready_)
    total += entry.second->memoryBytes();
  return total;
}

void Prefetcher::reset() {
  std::unique_lock<std::mutex> lock(mutex_);
  // Queued requests will never run now, so they stop being pending. Only the
  // load that the worker is doing right now is left to wait for.
  for (const Request &request : queue_)
    pending_.erase(request.key);
  queue_.clear();
  loadFinished_.wait(lock, [&] { return pending_.empty(); });

  ready_.clear();
  bytesRequested_ = 0;
  completedCount_ = 0;
}

void Prefetcher::workerLoop() {
  while (true) {
    Request request;
    {
      std::unique_lock<std::mutex> lock(mutex_);
      workAvailable_.wait(lock, [&] { return stop_ || !queue_.empty(); });
      if (stop_ && queue_.empty())
        return;
      request = std::move(queue_.front());
      queue_.pop_front();
    }

    // Load without holding the lock, so the main thread is never blocked
    // by disk reads it did not ask to wait for.
    std::error_code error;
    uint64_t fileBytes = std::filesystem::file_size(request.filePath, error);
    if (!error)
      bytesRequested_ += fileBytes;
    auto mesh = std::make_shared<TreeMeshData>();
    bool ok = loadMesh(request.filePath, *mesh, noCache_);

    {
      std::lock_guard<std::mutex> lock(mutex_);
      pending_.erase(request.key);
      if (ok) {
        ready_[request.key] = std::move(mesh);
        ++completedCount_;
      }
    }
    loadFinished_.notify_all();
  }
}
