#include "support.hpp"

#include <chrono>
#include <cstdlib>
#include <fstream>
#include <glibmm/main.h>
#include <sstream>
#include <stdexcept>
#include <thread>
#include <unistd.h>

namespace shelly::test {

  TempDir::TempDir() {
    std::string pattern = (std::filesystem::temp_directory_path() / "shelly-test-XXXXXX").string();
    if (::mkdtemp(pattern.data()) == nullptr) {
      throw std::runtime_error("cannot create a temporary directory");
    }
    path_ = pattern;
  }

  TempDir::~TempDir() {
    std::error_code ignored;
    std::filesystem::remove_all(path_, ignored);
  }

  std::string read_file(const std::filesystem::path& file) {
    std::ifstream stream{file, std::ios::binary};
    std::ostringstream buffer;
    buffer << stream.rdbuf();
    return buffer.str();
  }

  void write_file(const std::filesystem::path& file, std::string_view text) {
    std::filesystem::create_directories(file.parent_path());
    std::ofstream stream{file, std::ios::binary | std::ios::trunc};
    stream << text;
  }

  bool spin_until(const std::function<bool()>& done, int timeout_ms) {
    const auto context = Glib::MainContext::get_default();
    const auto deadline = std::chrono::steady_clock::now() + std::chrono::milliseconds{timeout_ms};
    while (!done()) {
      if (std::chrono::steady_clock::now() > deadline) {
        return false;
      }
      while (context->iteration(false)) {
      }
      std::this_thread::sleep_for(std::chrono::milliseconds{2});
    }
    return true;
  }

  void spin_for(int duration_ms) {
    const auto context = Glib::MainContext::get_default();
    const auto deadline = std::chrono::steady_clock::now() + std::chrono::milliseconds{duration_ms};
    while (std::chrono::steady_clock::now() < deadline) {
      while (context->iteration(false)) {
      }
      std::this_thread::sleep_for(std::chrono::milliseconds{2});
    }
  }

  ScopedEnv::ScopedEnv(std::string name, const char* value) : name_(std::move(name)) {
    if (const char* previous = std::getenv(name_.c_str())) {
      previous_ = previous;
      had_previous_ = true;
    }
    if (value != nullptr) {
      ::setenv(name_.c_str(), value, 1);
    } else {
      ::unsetenv(name_.c_str());
    }
  }

  ScopedEnv::~ScopedEnv() {
    if (had_previous_) {
      ::setenv(name_.c_str(), previous_.c_str(), 1);
    } else {
      ::unsetenv(name_.c_str());
    }
  }

} // namespace shelly::test
