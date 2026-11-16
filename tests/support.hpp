#pragma once

#include <filesystem>
#include <functional>
#include <string>
#include <string_view>

namespace shelly::test {

  // A private directory under the system temp directory, removed on destruction.
  class TempDir {
  public:
    TempDir();
    ~TempDir();
    TempDir(const TempDir&) = delete;
    TempDir& operator=(const TempDir&) = delete;

    [[nodiscard]] const std::filesystem::path& path() const { return path_; }

  private:
    std::filesystem::path path_;
  };

  [[nodiscard]] std::string read_file(const std::filesystem::path& file);
  void write_file(const std::filesystem::path& file, std::string_view text);

  // Runs the default GLib main context until `done` returns true. Returns false if
  // that does not happen within `timeout_ms`.
  bool spin_until(const std::function<bool()>& done, int timeout_ms = 5000);

  // Runs the default GLib main context for a fixed time, for asserting that
  // something does NOT happen.
  void spin_for(int duration_ms);

  // Sets an environment variable for the lifetime of the object, then restores it.
  class ScopedEnv {
  public:
    ScopedEnv(std::string name, const char* value);
    ~ScopedEnv();
    ScopedEnv(const ScopedEnv&) = delete;
    ScopedEnv& operator=(const ScopedEnv&) = delete;

  private:
    std::string name_;
    std::string previous_;
    bool had_previous_ = false;
  };

} // namespace shelly::test
