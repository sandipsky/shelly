#include "core/config/store.hpp"
#include "core/config/writer.hpp"
#include "support.hpp"

#include <catch2/catch_test_macros.hpp>
#include <chrono>
#include <filesystem>
#include <giomm/init.h>
#include <string>
#include <vector>

using namespace shelly::config;
using shelly::test::read_file;
using shelly::test::spin_for;
using shelly::test::spin_until;
using shelly::test::TempDir;
using shelly::test::write_file;

namespace {

  namespace fs = std::filesystem;

  // Replaces the file the way an editor or the other process does: write a new file,
  // then rename it over the old one.
  void replace_file(const fs::path& file, std::string_view text) {
    const fs::path temporary = file.parent_path() / ".edit.tmp";
    write_file(temporary, text);
    fs::rename(temporary, file);
  }

  // What happened to a store, for assertions.
  struct Recorder {
    explicit Recorder(Store& store) {
      store.signal_changed().connect([this](const std::vector<std::string>& keys) {
        ++changed_emissions;
        changed_keys.insert(changed_keys.end(), keys.begin(), keys.end());
      });
      store.signal_problems_changed().connect([this] { ++problem_emissions; });
      store.signal_write_failed().connect([this](const std::string& error) { write_errors.push_back(error); });
    }

    int changed_emissions = 0;
    std::vector<std::string> changed_keys;
    int problem_emissions = 0;
    std::vector<std::string> write_errors;
  };

  struct GioReady {
    GioReady() { Gio::init(); }
  };
  const GioReady gio_ready;

} // namespace

TEST_CASE("a store without a file holds the defaults", "[config][store]") {
  // CFG-03: a missing file means defaults.
  const TempDir dir;
  Store store{dir.path() / "shelly" / "config.toml"};
  store.load();

  CHECK(store.snapshot() == Snapshot{});
  CHECK(store.problems().empty());
  CHECK_FALSE(store.file_is_broken());
  CHECK_FALSE(fs::exists(store.file())); // Loading writes nothing.
}

TEST_CASE("load reads the file and reports its problems", "[config][store]") {
  const TempDir dir;
  const fs::path file = dir.path() / "config.toml";
  write_file(file, "[bar]\nthickness = 100\nposition = \"left\"\n");

  Store store{file};
  Recorder recorder{store};
  store.load();

  CHECK(store.snapshot().get_int("bar.thickness") == 64); // Clamped.
  CHECK(store.snapshot().get_string("bar.position") == "left");
  REQUIRE(store.problems().size() == 1);
  CHECK(store.problems().front().line == 2);
  CHECK(recorder.problem_emissions == 1);
  // Changed keys come in schema order, whatever order the file has them in.
  CHECK(recorder.changed_keys == std::vector<std::string>{"bar.position", "bar.thickness"});
}

TEST_CASE("set takes effect at once and reaches the file", "[config][store]") {
  // CFG-06: live in this process; CFG-04: written through the lock.
  const TempDir dir;
  const fs::path file = dir.path() / "shelly" / "config.toml";
  Store store{file};
  store.load();
  Recorder recorder{store};

  int thickness_changes = 0;
  int position_changes = 0;
  store.connect("bar.thickness", [&] { ++thickness_changes; });
  store.connect("bar.position", [&] { ++position_changes; });

  REQUIRE(store.set("bar.thickness", std::int64_t{48}));

  // Before the main loop has run at all: already in effect, signals already sent.
  CHECK(store.snapshot().get_int("bar.thickness") == 48);
  CHECK(thickness_changes == 1);
  CHECK(position_changes == 0); // Only the surfaces that need it are touched.
  CHECK(recorder.changed_keys == std::vector<std::string>{"bar.thickness"});
  CHECK(store.busy());

  REQUIRE(spin_until([&] { return !store.busy(); }));
  CHECK(load_file(file).snapshot.get_int("bar.thickness") == 48);
  CHECK(recorder.write_errors.empty());

  // The reload after the write found nothing new: no second round of signals.
  CHECK(thickness_changes == 1);
  CHECK(recorder.changed_emissions == 1);
}

TEST_CASE("setting the value a setting already has changes nothing", "[config][store]") {
  const TempDir dir;
  Store store{dir.path() / "config.toml"};
  store.load();
  Recorder recorder{store};

  REQUIRE(store.set("bar.thickness", std::int64_t{34})); // The default.
  CHECK(recorder.changed_emissions == 0);
  REQUIRE(spin_until([&] { return !store.busy(); }));
  CHECK(recorder.changed_emissions == 0);
}

TEST_CASE("set refuses what the schema refuses", "[config][store]") {
  const TempDir dir;
  const fs::path file = dir.path() / "config.toml";
  Store store{file};
  store.load();
  Recorder recorder{store};

  CHECK_FALSE(store.set("bar.nonsense", std::int64_t{1}));
  CHECK_FALSE(store.set("bar.position", std::string{"middle"}));
  CHECK_FALSE(store.set("bar.thickness", std::string{"tall"}));
  CHECK_FALSE(store.busy());
  CHECK(recorder.changed_emissions == 0);
  CHECK(store.snapshot() == Snapshot{});
  CHECK_FALSE(fs::exists(file));

  // Out of range is clamped rather than refused, like a value typed into the file.
  CHECK(store.set("bar.thickness", std::int64_t{500}));
  CHECK(store.snapshot().get_int("bar.thickness") == 64);
  REQUIRE(spin_until([&] { return !store.busy(); }));
  CHECK(load_file(file).snapshot.get_int("bar.thickness") == 64);
}

TEST_CASE("reset goes back to the default and drops the key", "[config][store]") {
  // SET-12.
  const TempDir dir;
  const fs::path file = dir.path() / "config.toml";
  write_file(file, "[bar]\nthickness = 50\nposition = \"left\"\n");
  Store store{file};
  store.load();
  REQUIRE(store.snapshot().get_int("bar.thickness") == 50);

  REQUIRE(store.reset("bar.thickness"));
  CHECK(store.snapshot().get_int("bar.thickness") == 34);
  REQUIRE(spin_until([&] { return !store.busy(); }));

  const std::string text = read_file(file);
  CHECK(text.find("thickness") == std::string::npos);
  CHECK(text.find("position") != std::string::npos);
}

TEST_CASE("several keys change together", "[config][store]") {
  const TempDir dir;
  const fs::path file = dir.path() / "config.toml";
  Store store{file};
  store.load();
  Recorder recorder{store};

  // Moving the clock from Center to Start: one change, never a state where the clock
  // is in both lanes or in neither.
  REQUIRE(store.set_all({
      {"bar.start", Value{StringList{"launcher", "workspaces", "active_window", "clock"}}},
      {"bar.center", Value{StringList{}}},
  }));
  CHECK(recorder.changed_emissions == 1);
  CHECK(recorder.changed_keys == std::vector<std::string>{"bar.start", "bar.center"});
  CHECK(store.snapshot().get_list("bar.center").empty());

  REQUIRE(spin_until([&] { return !store.busy(); }));
  const LoadResult loaded = load_file(file);
  CHECK(loaded.problems.empty());
  CHECK(loaded.snapshot.get_list("bar.start") == StringList{"launcher", "workspaces", "active_window", "clock"});

  // One bad change refuses the whole set.
  CHECK_FALSE(store.set_all({
      {"bar.thickness", Value{std::int64_t{40}}},
      {"bar.position", Value{std::string{"middle"}}},
  }));
  CHECK(store.snapshot().get_int("bar.thickness") == 34);
}

TEST_CASE("a burst of sets ends at the last value", "[config][store]") {
  // A slider being dragged. Reloads that come back while writes are still queued
  // must not flick the value back to an earlier one.
  const TempDir dir;
  const fs::path file = dir.path() / "config.toml";
  Store store{file};
  store.load();
  store.watch();

  std::vector<std::int64_t> seen;
  store.connect("bar.thickness", [&] { seen.push_back(store.snapshot().get_int("bar.thickness")); });

  std::vector<std::int64_t> sent;
  for (std::int64_t value = 35; value <= 60; ++value) {
    REQUIRE(store.set("bar.thickness", value));
    sent.push_back(value);
    spin_for(3); // Let file events and reloads interleave with the writes.
  }
  REQUIRE(spin_until([&] { return !store.busy(); }));
  spin_for(static_cast<int>(Store::kDebounceMs) * 3);
  REQUIRE(spin_until([&] { return !store.busy(); }));

  CHECK(store.snapshot().get_int("bar.thickness") == 60);
  CHECK(load_file(file).snapshot.get_int("bar.thickness") == 60);
  CHECK(seen == sent); // Strictly forwards: never a step back.
}

TEST_CASE("a change made outside is picked up", "[config][store]") {
  // CFG-05: both processes watch the file; hand edits arrive the same way.
  const TempDir dir;
  const fs::path file = dir.path() / "shelly" / "config.toml";
  Store store{file};
  store.load();
  store.watch();
  CHECK(fs::is_directory(file.parent_path())); // Created so that it can be watched.

  int position_changes = 0;
  store.connect("bar.position", [&] { ++position_changes; });
  spin_for(50); // Let the monitor settle.

  SECTION("the file appears") {
    write_file(file, "[bar]\nposition = \"bottom\"\n");
    REQUIRE(spin_until([&] { return position_changes == 1; }));
    CHECK(store.snapshot().get_string("bar.position") == "bottom");
  }

  SECTION("the file is replaced by a rename") {
    write_file(file, "[bar]\nposition = \"bottom\"\n");
    REQUIRE(spin_until([&] { return position_changes == 1; }));

    replace_file(file, "[bar]\nposition = \"right\"\n");
    REQUIRE(spin_until([&] { return position_changes == 2; }));
    CHECK(store.snapshot().get_string("bar.position") == "right");

    // And again: the watch survives the file's inode being replaced.
    replace_file(file, "[bar]\nposition = \"left\"\n");
    REQUIRE(spin_until([&] { return position_changes == 3; }));
    CHECK(store.snapshot().get_string("bar.position") == "left");
  }

  SECTION("the other process writes through the lock") {
    const Change change{"bar.position", Value{std::string{"left"}}};
    REQUIRE(write_changes(file, std::span<const Change>{&change, 1}).ok);
    REQUIRE(spin_until([&] { return position_changes == 1; }));
    CHECK(store.snapshot().get_string("bar.position") == "left");
  }

  SECTION("the file is deleted") {
    write_file(file, "[bar]\nposition = \"bottom\"\n");
    REQUIRE(spin_until([&] { return position_changes == 1; }));
    fs::remove(file);
    REQUIRE(spin_until([&] { return position_changes == 2; }));
    CHECK(store.snapshot().get_string("bar.position") == "top"); // Back to the default.
  }
}

TEST_CASE("a burst of outside changes causes one reload", "[config][store]") {
  // CFG-05: debounced, so an editor's several events for one save are one reload.
  const TempDir dir;
  const fs::path file = dir.path() / "config.toml";
  write_file(file, "[bar]\nthickness = 30\n");
  Store store{file};
  store.load();
  store.watch();
  Recorder recorder{store};
  spin_for(50);

  for (int thickness = 31; thickness <= 40; ++thickness) {
    replace_file(file, "[bar]\nthickness = " + std::to_string(thickness) + "\n");
  }
  REQUIRE(spin_until([&] { return store.snapshot().get_int("bar.thickness") == 40; }));
  REQUIRE(spin_until([&] { return !store.busy(); }));
  CHECK(recorder.changed_emissions == 1);
}

TEST_CASE("a change arrives within the time CFG-06 allows", "[config][store]") {
  // "Visibly within about 200 ms." Measured from the write to the signal, with slack
  // for a loaded test machine.
  const TempDir dir;
  const fs::path file = dir.path() / "config.toml";
  write_file(file, "[bar]\nthickness = 30\n");
  Store store{file};
  store.load();
  store.watch();
  spin_for(50);

  bool changed = false;
  store.connect("bar.thickness", [&] { changed = true; });

  const auto start = std::chrono::steady_clock::now();
  replace_file(file, "[bar]\nthickness = 44\n");
  REQUIRE(spin_until([&] { return changed; }));
  const auto elapsed =
      std::chrono::duration_cast<std::chrono::milliseconds>(std::chrono::steady_clock::now() - start).count();

  INFO("elapsed: " << elapsed << " ms");
  CHECK(elapsed >= static_cast<long>(Store::kDebounceMs) - 10); // The debounce really waits.
  CHECK(elapsed < 400);
}

TEST_CASE("a broken file keeps the last good configuration", "[config][store]") {
  // CFG-03: a file that fails to parse keeps the last good configuration in effect.
  const TempDir dir;
  const fs::path file = dir.path() / "config.toml";
  write_file(file, "[bar]\nthickness = 44\nposition = \"left\"\n");
  Store store{file};
  store.load();
  store.watch();
  Recorder recorder{store};
  spin_for(50);

  replace_file(file, "[bar]\nthickness = 50\nposition = \n");
  REQUIRE(spin_until([&] { return store.file_is_broken(); }));

  CHECK(store.snapshot().get_int("bar.thickness") == 44); // Not 50, and not the default.
  CHECK(store.snapshot().get_string("bar.position") == "left");
  CHECK(recorder.changed_emissions == 0);
  REQUIRE(store.problems().size() == 1);
  CHECK(store.problems().front().severity == Problem::Severity::Error);
  CHECK(store.problems().front().line == 3);
  CHECK(recorder.problem_emissions == 1);

  SECTION("fixing the file brings it back") {
    replace_file(file, "[bar]\nthickness = 50\nposition = \"right\"\n");
    REQUIRE(spin_until([&] { return !store.file_is_broken(); }));
    CHECK(store.snapshot().get_int("bar.thickness") == 50);
    CHECK(store.snapshot().get_string("bar.position") == "right");
    CHECK(store.problems().empty());
    CHECK(recorder.problem_emissions == 2);
  }

  SECTION("a setting changed while the file is broken is not saved, and says so") {
    // The writer will not replace a file it cannot parse.
    REQUIRE(store.set("bar.thickness", std::int64_t{60}));
    CHECK(store.snapshot().get_int("bar.thickness") == 60); // Optimistic.
    REQUIRE(spin_until([&] { return !recorder.write_errors.empty(); }));
    CHECK(recorder.write_errors.front().find("syntax error at line 3") != std::string::npos);
    CHECK(read_file(file) == "[bar]\nthickness = 50\nposition = \n");
  }
}

TEST_CASE("starting with a broken file means defaults and an error", "[config][store]") {
  const TempDir dir;
  const fs::path file = dir.path() / "config.toml";
  write_file(file, "this is not toml\n");
  Store store{file};
  store.load();

  CHECK(store.file_is_broken());
  CHECK(store.snapshot() == Snapshot{}); // There is no last good configuration yet.
  REQUIRE(store.problems().size() == 1);
  CHECK(store.problems().front().severity == Problem::Severity::Error);
}

TEST_CASE("a symlinked config is watched where it really lives", "[config][store]") {
  const TempDir dir;
  const fs::path real = dir.path() / "dotfiles" / "shelly.toml";
  const fs::path link = dir.path() / "config" / "config.toml";
  write_file(real, "[bar]\nthickness = 30\n");
  fs::create_directories(link.parent_path());
  fs::create_symlink(real, link);

  Store store{link};
  store.load();
  store.watch();
  REQUIRE(store.snapshot().get_int("bar.thickness") == 30);
  spin_for(50);

  // An edit in the repository the link points into.
  replace_file(real, "[bar]\nthickness = 52\n");
  REQUIRE(spin_until([&] { return store.snapshot().get_int("bar.thickness") == 52; }));

  // A change from Shelly goes through the link and leaves it a link.
  REQUIRE(store.set("bar.thickness", std::int64_t{26}));
  REQUIRE(spin_until([&] { return !store.busy(); }));
  CHECK(fs::is_symlink(link));
  CHECK(load_file(real).snapshot.get_int("bar.thickness") == 26);
}

TEST_CASE("connecting to an unknown key is refused", "[config][store]") {
  const TempDir dir;
  Store store{dir.path() / "config.toml"};
  const sigc::connection connection = store.connect("bar.nonsense", [] {});
  CHECK_FALSE(connection.connected());
}

TEST_CASE("writes still queued when the store goes away are finished", "[config][store]") {
  // Closing Settings right after a change must not lose the change.
  const TempDir dir;
  const fs::path file = dir.path() / "config.toml";
  {
    Store store{file};
    store.load();
    REQUIRE(store.set("bar.thickness", std::int64_t{42}));
    REQUIRE(store.set("bar.position", std::string{"right"}));
    // Destroyed without the main loop ever running.
  }
  const LoadResult loaded = load_file(file);
  CHECK(loaded.snapshot.get_int("bar.thickness") == 42);
  CHECK(loaded.snapshot.get_string("bar.position") == "right");

  // Results that arrive after the store is gone are dropped quietly.
  spin_for(50);
}
