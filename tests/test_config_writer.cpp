#include "core/config/snapshot.hpp"
#include "core/config/writer.hpp"
#include "support.hpp"

#include <atomic>
#include <catch2/catch_test_macros.hpp>
#include <filesystem>
#include <string>
#include <sys/stat.h>
#include <thread>
#include <vector>

using namespace shelly::config;
using shelly::test::read_file;
using shelly::test::TempDir;
using shelly::test::write_file;

namespace {

  namespace fs = std::filesystem;

  WriteResult set(const fs::path& file, std::string key, Value value) {
    const Change change{std::move(key), std::move(value)};
    return write_changes(file, std::span<const Change>{&change, 1});
  }

  WriteResult reset(const fs::path& file, std::string key) {
    const Change change{std::move(key), std::nullopt};
    return write_changes(file, std::span<const Change>{&change, 1});
  }

  mode_t mode_of(const fs::path& path) {
    struct stat info{};
    REQUIRE(::stat(path.c_str(), &info) == 0);
    return info.st_mode & 07777;
  }

  // Names of everything in the directory, to check that no temporary file is left behind.
  std::vector<std::string> entries(const fs::path& directory) {
    std::vector<std::string> names;
    for (const fs::directory_entry& entry : fs::directory_iterator{directory}) {
      names.push_back(entry.path().filename().string());
    }
    return names;
  }

} // namespace

TEST_CASE("the first write creates the directory and the file", "[config][writer]") {
  const TempDir dir;
  const fs::path file = dir.path() / "shelly" / "config.toml";

  const WriteResult result = set(file, "bar.thickness", std::int64_t{40});
  INFO(result.error);
  REQUIRE(result.ok);

  const LoadResult loaded = load_file(file);
  CHECK(loaded.problems.empty());
  CHECK(loaded.snapshot.get_int("bar.thickness") == 40);

  // The XDG spec asks for 0700 on a directory an application creates; the file holds
  // the user's location, so it starts private too.
  CHECK(mode_of(file.parent_path()) == 0700);
  CHECK(mode_of(file) == 0600);
  CHECK(entries(file.parent_path()) == std::vector<std::string>{"config.toml"});
}

TEST_CASE("a write changes one key and keeps the rest", "[config][writer]") {
  // CFG-04: re-read the file, apply the change, write it back.
  const TempDir dir;
  const fs::path file = dir.path() / "config.toml";
  write_file(file, R"(# My bar
[bar]
thickness = 30   # slim
position = "bottom"

[widget.clock]
visible = false
)");

  REQUIRE(set(file, "bar.thickness", std::int64_t{48}).ok);

  const LoadResult loaded = load_file(file);
  CHECK(loaded.problems.empty());
  CHECK(loaded.snapshot.get_int("bar.thickness") == 48);
  CHECK(loaded.snapshot.get_string("bar.position") == "bottom");
  CHECK_FALSE(loaded.snapshot.get_bool("widget.clock.visible"));

  // CFG-05: writes from the GUI normalise the file; comments are not preserved.
  CHECK(read_file(file).find("# My bar") == std::string::npos);
}

TEST_CASE("every value type survives a write", "[config][writer]") {
  const TempDir dir;
  const fs::path file = dir.path() / "config.toml";

  REQUIRE(set(file, "widget.launcher.bold", true).ok);
  REQUIRE(set(file, "bar.font_size", std::int64_t{15}).ok);
  REQUIRE(set(file, "bar.background_opacity", 0.5).ok);
  REQUIRE(set(file, "widget.launcher.text", std::string{"Say \"hi\" \\ bye"}).ok);
  REQUIRE(set(file, "bar.color", std::string{"#1A1B26"}).ok);
  REQUIRE(set(file, "location.sunset", std::string{"18:45"}).ok);
  REQUIRE(set(file, "location.latitude", 27.7172).ok);
  REQUIRE(set(file, "bar.center", StringList{}).ok);
  REQUIRE(set(file, "widget.session.hidden_actions", StringList{"suspend", "reboot"}).ok);

  const LoadResult loaded = load_file(file);
  INFO(read_file(file));
  CHECK(loaded.parsed);
  CHECK(loaded.snapshot.get_bool("widget.launcher.bold"));
  CHECK(loaded.snapshot.get_int("bar.font_size") == 15);
  CHECK(loaded.snapshot.get_number("bar.background_opacity") == 0.5);
  CHECK(loaded.snapshot.get_string("widget.launcher.text") == "Say \"hi\" \\ bye");
  CHECK(loaded.snapshot.get_string("bar.color") == "#1A1B26");
  CHECK(loaded.snapshot.get_string("location.sunset") == "18:45");
  CHECK(loaded.snapshot.get_number("location.latitude") == 27.7172);
  CHECK(loaded.snapshot.get_list("widget.session.hidden_actions") == StringList{"suspend", "reboot"});
}

TEST_CASE("numbers are written the way a person would write them", "[config][writer]") {
  // A slider at 90 % stores 1.0 - 0.1; the file says 0.9, not 0.90000000000000002.
  const TempDir dir;
  const fs::path file = dir.path() / "config.toml";
  REQUIRE(set(file, "bar.background_opacity", 1.0 - 0.1).ok);
  REQUIRE(set(file, "location.longitude", 85.324).ok);

  const std::string text = read_file(file);
  INFO(text);
  CHECK(text.find("background_opacity = 0.9\n") != std::string::npos);
  CHECK(text.find("longitude = 85.324\n") != std::string::npos);
  CHECK(load_file(file).snapshot.get_number("bar.background_opacity") == 0.9);
}

TEST_CASE("keys the schema does not know are kept", "[config][writer]") {
  // Settings of features that have not landed yet, or of a newer Shelly, must not be lost.
  const TempDir dir;
  const fs::path file = dir.path() / "config.toml";
  write_file(file, "[wallpaper]\nenabled = true\nfolder = \"~/Pictures\"\n\n[bar]\nfuture_key = 7\n");

  REQUIRE(set(file, "bar.position", std::string{"left"}).ok);

  const std::string text = read_file(file);
  INFO(text);
  CHECK(text.find("[wallpaper]") != std::string::npos);
  CHECK(text.find("folder = ") != std::string::npos);
  CHECK(text.find("future_key = 7") != std::string::npos);
  CHECK(load_file(file).snapshot.get_string("bar.position") == "left");
}

TEST_CASE("resetting removes the key, and tables that became empty", "[config][writer]") {
  // SET-12: "reset to default" leaves no trace, so a later change of the default applies.
  const TempDir dir;
  const fs::path file = dir.path() / "config.toml";
  write_file(file, "[bar]\nthickness = 30\n\n[widget.clock]\nvisible = false\n");

  REQUIRE(reset(file, "widget.clock.visible").ok);
  std::string text = read_file(file);
  INFO(text);
  CHECK(text.find("widget") == std::string::npos);
  CHECK(text.find("thickness = 30") != std::string::npos);
  CHECK(load_file(file).snapshot.get_bool("widget.clock.visible"));

  // Resetting something that is not in the file is fine.
  CHECK(reset(file, "bar.position").ok);
  CHECK(reset(file, "power.battery.suspend_after").ok);
  CHECK(load_file(file).snapshot.get_int("bar.thickness") == 30);
}

TEST_CASE("an out-of-range value is written clamped", "[config][writer]") {
  const TempDir dir;
  const fs::path file = dir.path() / "config.toml";
  REQUIRE(set(file, "bar.thickness", std::int64_t{500}).ok);
  const LoadResult loaded = load_file(file);
  CHECK(loaded.problems.empty()); // What is on disk is already valid.
  CHECK(loaded.snapshot.get_int("bar.thickness") == 64);
}

TEST_CASE("an invalid change writes nothing", "[config][writer]") {
  const TempDir dir;
  const fs::path file = dir.path() / "config.toml";
  write_file(file, "[bar]\nthickness = 30\n");
  const std::string before = read_file(file);

  WriteResult result = set(file, "bar.position", std::string{"middle"});
  CHECK_FALSE(result.ok);
  CHECK(result.error.find("bar.position") != std::string::npos);

  result = set(file, "bar.nonsense", std::int64_t{1});
  CHECK_FALSE(result.ok);
  CHECK(result.error == "'bar.nonsense' is not a config key");

  result = set(file, "bar.thickness", std::string{"tall"});
  CHECK_FALSE(result.ok);

  // One bad change fails the whole batch: the good one is not applied either.
  const std::vector<Change> batch = {
      {"bar.thickness", Value{std::int64_t{50}}},
      {"bar.autohide", Value{std::string{"sometimes"}}},
  };
  CHECK_FALSE(write_changes(file, batch).ok);

  CHECK(read_file(file) == before);
  CHECK(entries(dir.path()) == std::vector<std::string>{"config.toml"});
}

TEST_CASE("a file with a syntax error is left alone", "[config][writer]") {
  // Replacing a hand-edited file that happens to be broken would lose the user's work.
  const TempDir dir;
  const fs::path file = dir.path() / "config.toml";
  const std::string broken = "[bar]\nthickness = 30\nposition = \n# half-finished edit\n";
  write_file(file, broken);

  const WriteResult result = set(file, "bar.thickness", std::int64_t{48});
  CHECK_FALSE(result.ok);
  CHECK(result.error.find("syntax error at line 3") != std::string::npos);
  CHECK(read_file(file) == broken);
  CHECK(entries(dir.path()) == std::vector<std::string>{"config.toml"});
}

TEST_CASE("several changes land in one replacement", "[config][writer]") {
  // Moving a widget from one lane to another changes two lists. Written separately,
  // the file would for a moment hold the widget in both lanes or in none.
  const TempDir dir;
  const fs::path file = dir.path() / "config.toml";

  const std::vector<Change> move = {
      {"bar.start", Value{StringList{"launcher", "workspaces", "active_window", "clock"}}},
      {"bar.center", Value{StringList{}}},
  };
  REQUIRE(write_changes(file, move).ok);

  const LoadResult loaded = load_file(file);
  CHECK(loaded.problems.empty());
  CHECK(loaded.snapshot.get_list("bar.start") == StringList{"launcher", "workspaces", "active_window", "clock"});
  CHECK(loaded.snapshot.get_list("bar.center").empty());

  CHECK(write_changes(file, std::span<const Change>{}).ok); // Nothing to do is not an error.
}

TEST_CASE("the file keeps its permissions", "[config][writer]") {
  const TempDir dir;
  const fs::path file = dir.path() / "config.toml";
  write_file(file, "[bar]\nthickness = 30\n");
  fs::permissions(
      file, fs::perms::owner_read | fs::perms::owner_write | fs::perms::group_read | fs::perms::others_read
  );
  REQUIRE(mode_of(file) == 0644);

  REQUIRE(set(file, "bar.thickness", std::int64_t{40}).ok);
  CHECK(mode_of(file) == 0644);
}

TEST_CASE("a symlinked config is written through the link", "[config][writer]") {
  // Dotfile managers link ~/.config/shelly/config.toml into a repository. Renaming a
  // new file over the link would cut that connection.
  const TempDir dir;
  const fs::path real = dir.path() / "dotfiles" / "shelly.toml";
  const fs::path link = dir.path() / "config" / "config.toml";
  write_file(real, "[bar]\nthickness = 30\n");
  fs::create_directories(link.parent_path());
  fs::create_symlink(real, link);

  REQUIRE(set(link, "bar.thickness", std::int64_t{44}).ok);

  CHECK(fs::is_symlink(link));
  CHECK(load_file(real).snapshot.get_int("bar.thickness") == 44);
  CHECK(load_file(link).snapshot.get_int("bar.thickness") == 44);
}

TEST_CASE("concurrent writers do not lose each other's changes", "[config][writer]") {
  // CFG-04: both processes may write. The advisory lock makes each write start from
  // what the other just wrote.
  const TempDir dir;
  const fs::path file = dir.path() / "config.toml";

  struct Job {
    const char* key;
    std::vector<Value> values;
  };
  const std::vector<Job> jobs = {
      {"bar.thickness", {std::int64_t{30}, std::int64_t{40}, std::int64_t{50}}},
      {"bar.font_size", {std::int64_t{10}, std::int64_t{12}, std::int64_t{14}}},
      {"widget.workspaces.count", {std::int64_t{3}, std::int64_t{5}, std::int64_t{9}}},
      {"bar.position", {std::string{"left"}, std::string{"right"}, std::string{"bottom"}}},
  };

  constexpr int kRounds = 25;
  std::atomic<int> failures{0};
  std::atomic<bool> stop_reading{false};
  std::atomic<int> unreadable{0};

  // A reader running alongside must never see a half-written file: the rename is atomic.
  std::thread reader{[&] {
    while (!stop_reading.load()) {
      if (fs::exists(file) && !load_file(file).parsed) {
        ++unreadable;
      }
    }
  }};

  std::vector<std::thread> writers;
  for (const Job& job : jobs) {
    writers.emplace_back([&file, &failures, &job] {
      for (int round = 0; round < kRounds; ++round) {
        for (const Value& value : job.values) {
          if (!set(file, job.key, value).ok) {
            ++failures;
          }
        }
      }
    });
  }
  for (std::thread& writer : writers) {
    writer.join();
  }
  stop_reading = true;
  reader.join();

  CHECK(failures == 0);
  CHECK(unreadable == 0);

  // Each writer's last value is there: no write was overwritten by a stale copy.
  const LoadResult loaded = load_file(file);
  CHECK(loaded.problems.empty());
  CHECK(loaded.snapshot.get_int("bar.thickness") == 50);
  CHECK(loaded.snapshot.get_int("bar.font_size") == 14);
  CHECK(loaded.snapshot.get_int("widget.workspaces.count") == 9);
  CHECK(loaded.snapshot.get_string("bar.position") == "bottom");
  CHECK(entries(dir.path()) == std::vector<std::string>{"config.toml"});
}
