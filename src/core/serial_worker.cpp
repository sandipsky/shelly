#include "core/serial_worker.hpp"

#include <utility>

namespace shelly {

  SerialWorker::~SerialWorker() {
    {
      const std::lock_guard lock{mutex_};
      stopping_ = true;
    }
    wake_.notify_all();
    if (thread_.joinable()) {
      thread_.join();
    }
  }

  void SerialWorker::post(std::function<void()> job) {
    {
      const std::lock_guard lock{mutex_};
      queue_.push_back(std::move(job));
      if (!thread_.joinable()) {
        thread_ = std::thread{[this] { run(); }};
      }
    }
    wake_.notify_one();
  }

  void SerialWorker::run() {
    std::unique_lock lock{mutex_};
    while (true) {
      wake_.wait(lock, [this] { return stopping_ || !queue_.empty(); });
      if (queue_.empty()) {
        return; // Stopping, and nothing left to do.
      }
      std::function<void()> job = std::move(queue_.front());
      queue_.pop_front();
      lock.unlock();
      job();
      lock.lock();
    }
  }

} // namespace shelly
