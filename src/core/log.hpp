#pragma once

#include <cstdint>
#include <format>
#include <string_view>
#include <utility>

// Diagnostics (NFR-07): one log domain per service, debug output behind --verbose,
// and a "once" variant so a repeating failure is reported a single time.
namespace shelly::log {

  enum class Level { Debug, Info, Warning, Error };

  // Debug messages are dropped unless verbose logging is on.
  void set_verbose(bool verbose);
  [[nodiscard]] bool verbose();

  // Writes one line to stderr: "shelly[domain] level: message". Thread-safe.
  void write(Level level, std::string_view domain, std::string_view message);

  // Like write(), but a given (domain, key) pair is only ever written once.
  // Returns true when the message was written.
  bool write_once(Level level, std::string_view domain, std::string_view key, std::string_view message);

  // Forgets every "once" key. For tests.
  void reset_once();

  // Milliseconds since the program started (since this library's static initialisation,
  // which runs before main), for timing the startup in debug messages (NFR-03).
  [[nodiscard]] std::int64_t uptime_ms();

  class Domain {
  public:
    constexpr explicit Domain(std::string_view name) : name_(name) {}

    [[nodiscard]] constexpr std::string_view name() const { return name_; }

    template <typename... Args> void debug(std::format_string<Args...> format, Args&&... args) const {
      if (verbose()) {
        write(Level::Debug, name_, std::format(format, std::forward<Args>(args)...));
      }
    }

    template <typename... Args> void info(std::format_string<Args...> format, Args&&... args) const {
      write(Level::Info, name_, std::format(format, std::forward<Args>(args)...));
    }

    template <typename... Args> void warning(std::format_string<Args...> format, Args&&... args) const {
      write(Level::Warning, name_, std::format(format, std::forward<Args>(args)...));
    }

    template <typename... Args> void error(std::format_string<Args...> format, Args&&... args) const {
      write(Level::Error, name_, std::format(format, std::forward<Args>(args)...));
    }

    // For errors that would otherwise repeat on every poll or reload.
    void warning_once(std::string_view key, std::string_view message) const {
      write_once(Level::Warning, name_, key, message);
    }

    void error_once(std::string_view key, std::string_view message) const {
      write_once(Level::Error, name_, key, message);
    }

  private:
    std::string_view name_;
  };

} // namespace shelly::log
