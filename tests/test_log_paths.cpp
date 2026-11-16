#include "core/log.hpp"
#include "core/paths.hpp"
#include "support.hpp"

#include <catch2/catch_test_macros.hpp>

namespace slog = shelly::log;
namespace paths = shelly::paths;
using shelly::test::ScopedEnv;

TEST_CASE("a repeating problem is logged once", "[log]") {
  // NFR-07: repeating errors are logged once, not on every poll.
  slog::reset_once();
  CHECK(slog::write_once(slog::Level::Warning, "test", "peer-missing", "the peer is missing"));
  CHECK_FALSE(slog::write_once(slog::Level::Warning, "test", "peer-missing", "the peer is missing"));
  CHECK_FALSE(slog::write_once(slog::Level::Error, "test", "peer-missing", "still missing"));

  // The same key in another domain is another problem.
  CHECK(slog::write_once(slog::Level::Warning, "other", "peer-missing", "the peer is missing"));
  CHECK(slog::write_once(slog::Level::Warning, "test", "another-key", "something else"));

  slog::reset_once();
  CHECK(slog::write_once(slog::Level::Warning, "test", "peer-missing", "the peer is missing"));
  slog::reset_once();
}

TEST_CASE("debug output needs --verbose", "[log]") {
  slog::reset_once();
  const bool was_verbose = slog::verbose();

  slog::set_verbose(false);
  CHECK_FALSE(slog::write_once(slog::Level::Debug, "test", "quiet", "not shown"));

  slog::set_verbose(true);
  CHECK(slog::verbose());
  CHECK(slog::write_once(slog::Level::Debug, "test", "loud", "shown"));

  slog::set_verbose(was_verbose);
  slog::reset_once();
}

TEST_CASE("directories follow the XDG variables", "[paths]") {
  // CFG-01.
  const ScopedEnv config{"XDG_CONFIG_HOME", "/tmp/xdg/config"};
  const ScopedEnv state{"XDG_STATE_HOME", "/tmp/xdg/state"};
  const ScopedEnv cache{"XDG_CACHE_HOME", "/tmp/xdg/cache"};
  const ScopedEnv runtime{"XDG_RUNTIME_DIR", "/run/user/1234"};

  CHECK(paths::config_dir() == "/tmp/xdg/config/shelly");
  CHECK(paths::config_file() == "/tmp/xdg/config/shelly/config.toml");
  CHECK(paths::state_dir() == "/tmp/xdg/state/shelly");
  CHECK(paths::cache_dir() == "/tmp/xdg/cache/shelly");
  CHECK(paths::runtime_dir() == "/run/user/1234");
}

TEST_CASE("directories fall back to the home directory", "[paths]") {
  const ScopedEnv home{"HOME", "/home/someone"};
  const ScopedEnv config{"XDG_CONFIG_HOME", nullptr};
  const ScopedEnv state{"XDG_STATE_HOME", nullptr};
  const ScopedEnv cache{"XDG_CACHE_HOME", nullptr};
  const ScopedEnv runtime{"XDG_RUNTIME_DIR", nullptr};

  CHECK(paths::config_file() == "/home/someone/.config/shelly/config.toml");
  CHECK(paths::state_dir() == "/home/someone/.local/state/shelly");
  CHECK(paths::cache_dir() == "/home/someone/.cache/shelly");
  CHECK(paths::runtime_dir().empty());
}

TEST_CASE("relative XDG values are ignored, as the spec requires", "[paths]") {
  const ScopedEnv home{"HOME", "/home/someone"};
  const ScopedEnv config{"XDG_CONFIG_HOME", "relative/config"};
  CHECK(paths::config_dir() == "/home/someone/.config/shelly");
}

TEST_CASE("the data directory can be overridden", "[paths]") {
  // BLD-02: both executables run from the build tree.
  {
    const ScopedEnv data{paths::kDataDirEnv, "/somewhere/build/data"};
    CHECK(paths::data_dir() == "/somewhere/build/data");
    CHECK(paths::css_dir() == "/somewhere/build/data/css");
    // DS-30 names this path.
    CHECK(paths::icon_font_file() == "/somewhere/build/data/fonts/tabler-icons.ttf");
  }
  {
    const ScopedEnv data{paths::kDataDirEnv, nullptr};
    CHECK(paths::data_dir().is_absolute()); // The install location chosen at build time.
    CHECK(paths::data_dir().filename() == "shelly");
  }
  {
    // An empty value is not an override.
    const ScopedEnv data{paths::kDataDirEnv, ""};
    CHECK(paths::data_dir().filename() == "shelly");
  }
}
