#include "compositor/mango/mango_backend.hpp"

#include "core/log.hpp"

#include <algorithm>
#include <cstdlib>
#include <glibmm/main.h>
#include <sys/stat.h>

namespace shelly::compositor {

  namespace {

    constexpr log::Domain kLog{"mango"};

    // The watch stream comes in bursts; the client list is asked for once the burst is
    // over. Mango drops a watcher whose socket fills up, so the stream itself is always
    // read straight away.
    constexpr unsigned int kClientsDelayMs = 30;

    ipc::RequestOptions request_options() {
      ipc::RequestOptions options;
      options.reply_end = ipc::ReplyEnd::FirstLine;
      options.timeout_ms = 500;
      return options;
    }

  } // namespace

  std::optional<std::string> MangoBackend::find_socket() {
    const char* path = std::getenv("MANGO_INSTANCE_SIGNATURE");
    if (path == nullptr || path[0] == '\0') {
      return std::nullopt;
    }
    struct stat info{};
    if (::stat(path, &info) != 0 || !S_ISSOCK(info.st_mode)) {
      return std::nullopt;
    }
    return std::string{path};
  }

  MangoBackend::MangoBackend(std::string socket_path)
      : socket_path_(std::move(socket_path)), events_(socket_path_, std::string{mango::kWatchRequest}),
        alive_(std::make_shared<bool>(true)) {
    connections_.push_back(events_.signal_line().connect(sigc::mem_fun(*this, &MangoBackend::on_line)));
    // The last picture is kept while the socket is down, as in the reference.
    connections_.push_back(events_.signal_connection_changed().connect([this](bool) {
      signal_availability_changed_.emit();
    }));
    events_.start();
  }

  MangoBackend::~MangoBackend() {
    alive_.reset();
    clients_timer_.disconnect();
    for (sigc::connection& connection : connections_) {
      connection.disconnect();
    }
  }

  Capabilities MangoBackend::capabilities() const {
    Capabilities capabilities;
    capabilities.workspaces = model_.has_monitors();
    capabilities.workspace_occupancy = true;
    capabilities.workspace_by_number = true; // Tags always exist.
    capabilities.global_workspace_numbers = false;
    capabilities.active_window = true;
    capabilities.maximize = true;
    capabilities.close = true;
    capabilities.log_out = true;
    capabilities.output_power = true;
    return capabilities;
  }

  // PWR-11: one output at a time, every output ever seen, as the reference does.
  void MangoBackend::power_outputs(bool on) {
    const auto remember = [this](const std::string& name) {
      if (!name.empty() && std::ranges::find(known_outputs_, name) == known_outputs_.end()) {
        known_outputs_.push_back(name);
      }
    };
    for (const Output& output : outputs()) {
      remember(output.name);
    }
    for (const Workspace& workspace : workspaces_) {
      remember(workspace.output);
    }
    for (const std::string& name : known_outputs_) {
      dispatch(mango::monitor_power_request(on, name));
    }
  }

  void MangoBackend::on_line(const std::string& line) {
    const bool had_monitors = model_.has_monitors();
    if (!model_.apply_monitors(line)) {
      return;
    }
    publish();
    schedule_clients();
    if (had_monitors != model_.has_monitors()) {
      signal_availability_changed_.emit();
    }
  }

  // The client list says which tags the focused window is on, which decides what counts
  // as in view while Mango's overview shows every tag.
  void MangoBackend::schedule_clients() {
    if (clients_timer_.connected()) {
      return;
    }
    clients_timer_ = Glib::signal_timeout().connect(
        [this] {
          const std::weak_ptr<bool> alive = alive_;
          ipc::request(
              socket_path_, std::string{mango::kClientsRequest}, request_options(),
              [this, alive](std::optional<std::string> reply) {
                if (!alive.expired() && reply && model_.apply_clients(*reply)) {
                  publish();
                }
              }
          );
          return false;
        },
        kClientsDelayMs
    );
  }

  void MangoBackend::publish() {
    std::vector<Workspace> workspaces = model_.workspaces();
    if (workspaces != workspaces_) {
      workspaces_ = std::move(workspaces);
      signal_workspaces_changed_.emit();
    }
    std::optional<Window> window = model_.active_window();
    if (window != active_window_) {
      active_window_ = std::move(window);
      signal_active_window_changed_.emit();
    }
  }

  void MangoBackend::dispatch(std::string command) {
    ipc::request(socket_path_, command, request_options(), [command](std::optional<std::string> reply) {
      if (!reply || !mango::reply_is_success(*reply)) {
        kLog.warning(
            "Mango did not accept \"{}\": {}", command.substr(0, command.size() - 1), reply.value_or("no reply")
        );
      }
    });
  }

  // The reference runs `mmsg dispatch quit`; this sends the same command over the socket
  // the backend already uses (docs/parity/session.md, "Log out").
  void MangoBackend::log_out(std::function<void(bool)> done) {
    ipc::request(
        socket_path_, "dispatch quit\n", request_options(), [done = std::move(done)](std::optional<std::string> reply) {
          const bool ok = reply.has_value() && mango::reply_is_success(*reply);
          if (!ok) {
            kLog.warning("Mango did not accept quit: {}", reply.value_or("no reply"));
          }
          done(ok);
        }
    );
  }

  void MangoBackend::switch_to(const Workspace& workspace) {
    if (workspace.number > 0) {
      dispatch(mango::view_tag_request(workspace.number, workspace.output));
    }
  }

  void MangoBackend::switch_to_number(int number, const std::string& output) {
    if (number > 0) {
      dispatch(mango::view_tag_request(number, output));
    }
  }

  // AW-06. These act on the focused client [UPSTREAM]; the reference sends neither.
  void MangoBackend::toggle_maximize() {
    if (active_window_) {
      dispatch("dispatch togglemaximizescreen\n");
    }
  }

  void MangoBackend::close_active_window() {
    if (active_window_) {
      dispatch("dispatch killclient\n");
    }
  }

} // namespace shelly::compositor
