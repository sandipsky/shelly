#include "core/ipc.hpp"

#include <array>
#include <format>

namespace shelly::ipc {

  namespace {

    struct CommandName {
      Command command;
      std::string_view text;
    };

    // IPC-01, in the order the requirements list them.
    constexpr std::array<CommandName, 6> kCommands = {{
        {Command::LauncherToggle, "launcher toggle"},
        {Command::ClipboardToggle, "clipboard toggle"},
        {Command::SessionToggle, "session toggle"},
        {Command::WallpaperToggle, "wallpaper toggle"},
        {Command::Lock, "lock"},
        {Command::Settings, "settings"},
    }};

    Invocation invalid(std::string message) {
      Invocation invocation;
      invocation.kind = Invocation::Kind::Invalid;
      invocation.error = std::move(message);
      return invocation;
    }

    std::string join(std::span<const std::string_view> words) {
      std::string out;
      for (const std::string_view word : words) {
        if (!out.empty()) {
          out.push_back(' ');
        }
        out.append(word);
      }
      return out;
    }

  } // namespace

  std::string_view to_string(Command command) {
    for (const CommandName& entry : kCommands) {
      if (entry.command == command) {
        return entry.text;
      }
    }
    return "";
  }

  std::optional<Command> parse_command(std::span<const std::string_view> words) {
    const std::string text = join(words);
    for (const CommandName& entry : kCommands) {
      if (entry.text == text) {
        return entry.command;
      }
    }
    return std::nullopt;
  }

  Invocation parse_arguments(std::span<const std::string_view> arguments) {
    Invocation invocation;
    bool kind_chosen = false;

    for (std::size_t i = 0; i < arguments.size(); ++i) {
      const std::string_view argument = arguments[i];

      if (argument == "--verbose") {
        invocation.verbose = true;
        continue;
      }

      if (argument == "--version" || argument == "--check-config") {
        if (kind_chosen) {
          return invalid(std::format("'{}' cannot be combined with another command", argument));
        }
        invocation.kind = argument == "--version" ? Invocation::Kind::Version : Invocation::Kind::CheckConfig;
        kind_chosen = true;
        continue;
      }

      if (argument == "msg") {
        if (kind_chosen) {
          return invalid("'msg' cannot be combined with another command");
        }
        const std::span<const std::string_view> words = arguments.subspan(i + 1);
        if (words.empty()) {
          return invalid("'msg' needs a command");
        }
        const std::optional<Command> command = parse_command(words);
        if (!command) {
          return invalid(std::format("unknown command 'msg {}'", join(words)));
        }
        invocation.kind = Invocation::Kind::Message;
        invocation.command = *command;
        return invocation;
      }

      return invalid(std::format("unknown argument '{}'", argument));
    }

    return invocation;
  }

  std::string_view usage() {
    return "Usage:\n"
           "  shelly [--verbose]             Start the shell\n"
           "  shelly msg launcher toggle     Open or close the launcher\n"
           "  shelly msg clipboard toggle    Open or close the clipboard panel\n"
           "  shelly msg session toggle      Open or close the session panel\n"
           "  shelly msg wallpaper toggle    Open or close the wallpaper picker\n"
           "  shelly msg lock                Lock the session\n"
           "  shelly msg settings            Open the Settings app, or focus it\n"
           "  shelly --version               Print the version\n"
           "  shelly --check-config          Validate config.toml\n";
  }

} // namespace shelly::ipc
