#include "core/window_state.hpp"
#include "support.hpp"

#include <catch2/catch_test_macros.hpp>
#include <filesystem>

using shelly::load_window_state;
using shelly::save_window_state;
using shelly::WindowState;
using shelly::test::TempDir;
using shelly::test::write_file;

TEST_CASE("a window size survives a save and a load", "[window-state]") {
  // SET-06: the Settings window remembers its size.
  const TempDir dir;
  const std::filesystem::path file = dir.path() / "state" / "settings-window.ini";

  REQUIRE(save_window_state(file, WindowState{1024, 700, false}));
  CHECK(load_window_state(file) == WindowState{1024, 700, false});

  REQUIRE(save_window_state(file, WindowState{800, 600, true}));
  CHECK(load_window_state(file) == WindowState{800, 600, true});

  // Private to the user, like every file Shelly creates (D20).
  const auto permissions = std::filesystem::status(file).permissions();
  CHECK((permissions & std::filesystem::perms::group_all) == std::filesystem::perms::none);
  CHECK((permissions & std::filesystem::perms::others_all) == std::filesystem::perms::none);
}

TEST_CASE("a missing or unusable state file means no remembered size", "[window-state]") {
  const TempDir dir;
  CHECK_FALSE(load_window_state(dir.path() / "missing.ini").has_value());

  const std::filesystem::path broken = dir.path() / "broken.ini";
  write_file(broken, "this is not a key file");
  CHECK_FALSE(load_window_state(broken).has_value());

  const std::filesystem::path empty_size = dir.path() / "empty.ini";
  write_file(empty_size, "[window]\nwidth=0\nheight=600\n");
  CHECK_FALSE(load_window_state(empty_size).has_value());
}
