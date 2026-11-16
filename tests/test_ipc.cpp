#include "core/ipc.hpp"

#include <catch2/catch_test_macros.hpp>
#include <initializer_list>
#include <string_view>
#include <vector>

namespace ipc = shelly::ipc;
using Kind = ipc::Invocation::Kind;

namespace {

  ipc::Invocation parse(std::initializer_list<std::string_view> arguments) {
    const std::vector<std::string_view> list{arguments};
    return ipc::parse_arguments(list);
  }

} // namespace

TEST_CASE("no arguments starts the shell", "[ipc]") {
  const ipc::Invocation invocation = parse({});
  CHECK(invocation.kind == Kind::Start);
  CHECK_FALSE(invocation.verbose);
}

TEST_CASE("the six commands of IPC-01 parse", "[ipc]") {
  struct Case {
    std::initializer_list<std::string_view> arguments;
    ipc::Command command;
  };
  const Case cases[] = {
      {{"msg", "launcher", "toggle"}, ipc::Command::LauncherToggle},
      {{"msg", "clipboard", "toggle"}, ipc::Command::ClipboardToggle},
      {{"msg", "session", "toggle"}, ipc::Command::SessionToggle},
      {{"msg", "wallpaper", "toggle"}, ipc::Command::WallpaperToggle},
      {{"msg", "lock"}, ipc::Command::Lock},
      {{"msg", "settings"}, ipc::Command::Settings},
  };
  for (const Case& entry : cases) {
    const ipc::Invocation invocation = parse(entry.arguments);
    INFO(ipc::to_string(entry.command));
    CHECK(invocation.kind == Kind::Message);
    CHECK(invocation.command == entry.command);
  }
}

TEST_CASE("command names round-trip", "[ipc]") {
  for (const ipc::Command command :
       {ipc::Command::LauncherToggle, ipc::Command::ClipboardToggle, ipc::Command::SessionToggle,
        ipc::Command::WallpaperToggle, ipc::Command::Lock, ipc::Command::Settings}) {
    const std::string_view text = ipc::to_string(command);
    REQUIRE_FALSE(text.empty());

    std::vector<std::string_view> words;
    std::size_t start = 0;
    while (start <= text.size()) {
      const std::size_t space = text.find(' ', start);
      const std::size_t end = space == std::string_view::npos ? text.size() : space;
      words.push_back(text.substr(start, end - start));
      start = end + 1;
    }
    CHECK(ipc::parse_command(words) == command);
  }
}

TEST_CASE("the informational flags parse", "[ipc]") {
  CHECK(parse({"--version"}).kind == Kind::Version);
  CHECK(parse({"--check-config"}).kind == Kind::CheckConfig);
}

TEST_CASE("--verbose combines with starting and with commands", "[ipc]") {
  const ipc::Invocation start = parse({"--verbose"});
  CHECK(start.kind == Kind::Start);
  CHECK(start.verbose);

  const ipc::Invocation message = parse({"--verbose", "msg", "lock"});
  CHECK(message.kind == Kind::Message);
  CHECK(message.command == ipc::Command::Lock);
  CHECK(message.verbose);

  CHECK(parse({"--check-config", "--verbose"}).verbose);
}

TEST_CASE("anything outside IPC-01 is refused with a reason", "[ipc]") {
  // SCOPE-01: the command set is closed.
  const std::initializer_list<std::string_view> rejected[] = {
      {"msg"},
      {"msg", "launcher"},
      {"msg", "launcher", "open"},
      {"msg", "launcher", "toggle", "now"},
      {"msg", "lock", "now"},
      {"msg", "control-center", "toggle"},
      {"msg", "Lock"},
      {"launcher", "toggle"},
      {"--help"},
      {"--version", "--check-config"},
      {"--version", "msg", "lock"},
      {"-v"},
  };
  for (const auto& arguments : rejected) {
    const ipc::Invocation invocation = parse(arguments);
    INFO(invocation.error);
    CHECK(invocation.kind == Kind::Invalid);
    CHECK_FALSE(invocation.error.empty());
  }
}

TEST_CASE("usage lists every command", "[ipc]") {
  const std::string_view usage = ipc::usage();
  for (const ipc::Command command :
       {ipc::Command::LauncherToggle, ipc::Command::ClipboardToggle, ipc::Command::SessionToggle,
        ipc::Command::WallpaperToggle, ipc::Command::Lock, ipc::Command::Settings}) {
    INFO(ipc::to_string(command));
    CHECK(usage.find(ipc::to_string(command)) != std::string_view::npos);
  }
  CHECK(usage.find("--version") != std::string_view::npos);
  CHECK(usage.find("--check-config") != std::string_view::npos);
}
