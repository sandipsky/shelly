// shelly: the shell, and its command line (ARCH-01, IPC-01).

#include "app/shell_application.hpp"
#include "core/config/snapshot.hpp"
#include "core/ipc.hpp"
#include "core/log.hpp"
#include "core/paths.hpp"
#include "shelly_build_config.hpp"
#include "ui/components/stylesheet.hpp"

#include <cstdio>
#include <giomm/application.h>
#include <glibmm/error.h>
#include <iostream>
#include <string_view>
#include <vector>

namespace {

  using shelly::ipc::Invocation;

  // CFG-07: validate config.toml and print every problem with its line number.
  // Exit status 0 when the file is clean or absent, 1 when it has problems.
  int check_config() {
    const std::filesystem::path file = shelly::paths::config_file();
    const shelly::config::LoadResult result = shelly::config::load_file(file);

    if (result.file_missing) {
      std::cout << file.string() << ": not found; Shelly uses its defaults\n";
      return 0;
    }
    for (const shelly::config::Problem& problem : result.problems) {
      std::cout << shelly::config::format_problem(problem, file) << "\n";
    }
    if (result.problems.empty()) {
      std::cout << file.string() << ": OK\n";
      return 0;
    }
    if (!result.parsed) {
      std::cout << file.string() << ": cannot be used; Shelly keeps its last good configuration\n";
    } else {
      const std::size_t count = result.problems.size();
      std::cout << file.string() << ": " << count << (count == 1 ? " problem\n" : " problems\n");
    }
    return 1;
  }

  // `shelly msg ...`: hand the command line to the running shell through GApplication,
  // without becoming a shell ourselves when none is running.
  int send_message(int argc, char** argv) {
    const auto launcher = Gio::Application::create(
        SHELLY_APP_ID_SHELL, Gio::Application::Flags::IS_LAUNCHER | Gio::Application::Flags::HANDLES_COMMAND_LINE
    );
    bool running = false;
    try {
      // With a session bus but no shell on it, registering as a launcher fails.
      launcher->register_application();
      // With no session bus at all, GApplication quietly carries on as a stand-alone
      // instance instead. That is not a running shell either.
      running = launcher->is_remote();
    } catch (const Glib::Error&) {
      running = false;
    }
    if (!running) {
      std::cerr << "shelly: Shelly is not running\n";
      return 1;
    }
    return launcher->run(argc, argv);
  }

} // namespace

int main(int argc, char** argv) {
  const std::vector<std::string_view> arguments(argv + 1, argv + argc);
  const Invocation invocation = shelly::ipc::parse_arguments(arguments);
  shelly::log::set_verbose(invocation.verbose);

  switch (invocation.kind) {
  case Invocation::Kind::Invalid:
    std::cerr << "shelly: " << invocation.error << "\n\n" << shelly::ipc::usage();
    return 2;

  case Invocation::Kind::Version:
    std::cout << "shelly " << SHELLY_VERSION << "\n";
    return 0;

  case Invocation::Kind::CheckConfig:
    return check_config();

  case Invocation::Kind::Message:
    return send_message(argc, argv);

  case Invocation::Kind::Start:
    break;
  }

  shelly::ui::prepare_environment();
  const auto application = shelly::ShellApplication::create();
  return application->run(argc, argv);
}
