#include "core/log.hpp"

#include <atomic>
#include <chrono>
#include <cstdio>
#include <mutex>
#include <set>
#include <string>

namespace shelly::log {

  namespace {

    const std::chrono::steady_clock::time_point kStart = std::chrono::steady_clock::now();

    std::atomic<bool> g_verbose{false};

    std::mutex& mutex() {
      static std::mutex instance;
      return instance;
    }

    std::set<std::string>& seen() {
      static std::set<std::string> instance;
      return instance;
    }

    constexpr std::string_view level_name(Level level) {
      switch (level) {
      case Level::Debug:
        return "debug";
      case Level::Info:
        return "info";
      case Level::Warning:
        return "warning";
      case Level::Error:
        return "error";
      }
      return "info";
    }

    void write_locked(Level level, std::string_view domain, std::string_view message) {
      const std::string line = std::format("shelly[{}] {}: {}\n", domain, level_name(level), message);
      std::fwrite(line.data(), 1, line.size(), stderr);
      std::fflush(stderr);
    }

  } // namespace

  void set_verbose(bool verbose) { g_verbose.store(verbose, std::memory_order_relaxed); }

  bool verbose() { return g_verbose.load(std::memory_order_relaxed); }

  void write(Level level, std::string_view domain, std::string_view message) {
    if (level == Level::Debug && !verbose()) {
      return;
    }
    const std::lock_guard lock{mutex()};
    write_locked(level, domain, message);
  }

  bool write_once(Level level, std::string_view domain, std::string_view key, std::string_view message) {
    const std::lock_guard lock{mutex()};
    std::string id;
    id.reserve(domain.size() + key.size() + 1);
    id.append(domain).append(1, '\0').append(key);
    if (!seen().insert(std::move(id)).second) {
      return false;
    }
    if (level == Level::Debug && !verbose()) {
      return false;
    }
    write_locked(level, domain, message);
    return true;
  }

  void reset_once() {
    const std::lock_guard lock{mutex()};
    seen().clear();
  }

  std::int64_t uptime_ms() {
    return std::chrono::duration_cast<std::chrono::milliseconds>(std::chrono::steady_clock::now() - kStart).count();
  }

} // namespace shelly::log
