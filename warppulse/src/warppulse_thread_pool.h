#pragma once
#include <algorithm>
#include <atomic>
#include <condition_variable>
#include <cstddef>
#include <cstdint>
#include <functional>
#include <mutex>
#include <thread>
#include <vector>
namespace warppulse::wrapper {
namespace pool_detail {
struct WorkerPoolState {
 std::mutex mtx;
 std::condition_variable cvWork;
 std::condition_variable cvDone;
 std::vector<std::thread> workers;
 std::function<void(uint32_t, uint32_t)> taskFn;
 uint32_t rowCount = 0u;
 uint32_t numParticipants = 1u;
 uint32_t remaining = 0u;
 uint64_t generation = 0u;
 bool stopping = false;
 bool started = false;
 uint32_t refCount = 0u;
 void EnsureStartedLocked() {
  if (started) return;
  const uint32_t hw = std::min<uint32_t>(8u, std::max<uint32_t>(1u, std::thread::hardware_concurrency()));
  const uint32_t workerCount = (hw > 1u) ? (hw - 1u) : 0u;
  numParticipants = workerCount + 1u;
  stopping = false;
  workers.reserve(workerCount);
  for (uint32_t w = 0u; w < workerCount; ++w) {
   workers.emplace_back([this, w]() {
    uint64_t myGen = 0u;
    for (;;) {
     std::function<void(uint32_t, uint32_t)> fn;
     uint32_t rows = 0u;
     uint32_t parts = 1u;
     {
      std::unique_lock<std::mutex> lk(mtx);
      cvWork.wait(lk, [this, myGen]() { return stopping || generation != myGen; });
      if (stopping) return;
      myGen = generation;
      fn = taskFn;
      rows = rowCount;
      parts = numParticipants;
     }
     const uint32_t chunk = (rows + parts - 1u) / parts;
     const uint32_t idx = w + 1u;
     const uint32_t y0 = idx * chunk;
     const uint32_t y1 = std::min(rows, y0 + chunk);
     if (y0 < y1 && fn) {
      fn(y0, y1);
     }
     {
      std::lock_guard<std::mutex> lk(mtx);
      if (--remaining == 0u) {
       cvDone.notify_one();
      }
     }
    }
   });
  }
  started = true;
 }
 void ShutdownLocked(std::unique_lock<std::mutex>& lk) {
  if (!started) return;
  stopping = true;
  ++generation;
  cvWork.notify_all();
  std::vector<std::thread> toJoin = std::move(workers);
  started = false;
  numParticipants = 1u;
  lk.unlock();
  for (auto& t : toJoin) {
   if (t.joinable()) t.join();
  }
  lk.lock();
  stopping = false;
 }
};
inline WorkerPoolState& GetPoolState() {
 static WorkerPoolState s_state;
 return s_state;
}
}
inline void AcquireThreadPool() {
 auto& s = pool_detail::GetPoolState();
 std::lock_guard<std::mutex> lk(s.mtx);
 ++s.refCount;
}
inline void ReleaseThreadPool() {
 auto& s = pool_detail::GetPoolState();
 std::unique_lock<std::mutex> lk(s.mtx);
 if (s.refCount > 0u && --s.refCount == 0u) {
  s.ShutdownLocked(lk);
 }
}
inline void ShutdownThreadPool() {
 auto& s = pool_detail::GetPoolState();
 std::unique_lock<std::mutex> lk(s.mtx);
 s.ShutdownLocked(lk);
}
template <typename Fn>
inline void ParallelForRows(uint32_t rowCount, size_t totalPixels, Fn&& fn) {
 if (totalPixels < 262144u || rowCount < 4u) {
  if (rowCount > 0u) fn(0u, rowCount);
  return;
 }
 auto& s = pool_detail::GetPoolState();
 uint32_t parts = 1u;
 {
  std::lock_guard<std::mutex> lk(s.mtx);
  s.EnsureStartedLocked();
  if (s.numParticipants <= 1u) {
   fn(0u, rowCount);
   return;
  }
  parts = s.numParticipants;
  s.taskFn = [&](uint32_t y0, uint32_t y1) { fn(y0, y1); };
  s.rowCount = rowCount;
  s.remaining = parts - 1u;
  ++s.generation;
  s.cvWork.notify_all();
 }
 const uint32_t chunk = (rowCount + parts - 1u) / parts;
 const uint32_t y1 = std::min(rowCount, chunk);
 if (0u < y1) {
  fn(0u, y1);
 }
 {
  std::unique_lock<std::mutex> lk(s.mtx);
  s.cvDone.wait(lk, [&s]() { return s.remaining == 0u; });
  s.taskFn = nullptr;
 }
}
}
