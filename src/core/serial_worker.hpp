#pragma once

#include <condition_variable>
#include <deque>
#include <functional>
#include <mutex>
#include <thread>

namespace shelly {

  // Runs jobs one at a time, in the order they were posted, on a single background
  // thread. For blocking work that must stay off the main loop but also stay ordered
  // (NFR-01), such as config file writes.
  //
  // The thread starts with the first job. The destructor runs every job still queued
  // before it returns, so work that was accepted is never dropped.
  class SerialWorker {
  public:
    SerialWorker() = default;
    ~SerialWorker();
    SerialWorker(const SerialWorker&) = delete;
    SerialWorker& operator=(const SerialWorker&) = delete;

    void post(std::function<void()> job);

  private:
    void run();

    std::mutex mutex_;
    std::condition_variable wake_;
    std::deque<std::function<void()>> queue_;
    bool stopping_ = false;
    std::thread thread_;
  };

} // namespace shelly
