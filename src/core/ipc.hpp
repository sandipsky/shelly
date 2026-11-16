#pragma once

#include <optional>
#include <span>
#include <string>
#include <string_view>

// The command line of `shelly` (IPC-01). The set below is complete: adding a
// command is a scope change (SCOPE-01).
namespace shelly::ipc {

  enum class Command {
    LauncherToggle,
    ClipboardToggle,
    SessionToggle,
    WallpaperToggle,
    Lock,
    Settings,
  };

  // "launcher toggle", "lock", ... as typed after `shelly msg`.
  [[nodiscard]] std::string_view to_string(Command command);

  // The words after `msg`. Returns nothing for anything outside IPC-01.
  [[nodiscard]] std::optional<Command> parse_command(std::span<const std::string_view> words);

  struct Invocation {
    enum class Kind {
      Start,       // `shelly`: start the shell.
      Version,     // `shelly --version`
      CheckConfig, // `shelly --check-config`
      Message,     // `shelly msg <command>`
      Invalid,     // Anything else; `error` says why.
    };

    Kind kind = Kind::Start;
    bool verbose = false; // `--verbose` (NFR-07)
    Command command{};    // Valid when kind == Message.
    std::string error;    // Set when kind == Invalid.
  };

  // Parses the arguments after the program name.
  [[nodiscard]] Invocation parse_arguments(std::span<const std::string_view> arguments);

  [[nodiscard]] std::string_view usage();

} // namespace shelly::ipc
