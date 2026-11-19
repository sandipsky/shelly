#include "compositor/hyprland/hyprland_backend.hpp"

#include "core/log.hpp"

#include <charconv>
#include <cstdlib>
#include <filesystem>
#include <glibmm/main.h>

namespace shelly::compositor {

  namespace {

    constexpr log::Domain kLog{"hyprland"};

    // Events come in bursts (a workspace switch sends several); they are answered once.
    constexpr unsigned int kRefreshDelayMs = 16;

    ipc::RequestOptions request_options() {
      ipc::RequestOptions options;
      options.reply_end = ipc::ReplyEnd::EndOfStream; // Hyprland closes when it has answered.
      options.half_close = true;
      options.timeout_ms = 500;
      return options;
    }

  } // namespace

  std::optional<HyprlandBackend::Paths> HyprlandBackend::find_paths() {
    const char* signature = std::getenv("HYPRLAND_INSTANCE_SIGNATURE");
    if (signature == nullptr || signature[0] == '\0') {
      return std::nullopt;
    }
    namespace fs = std::filesystem;
    std::error_code error;
    fs::path directory;
    if (const char* runtime = std::getenv("XDG_RUNTIME_DIR"); runtime != nullptr && runtime[0] != '\0') {
      directory = fs::path{runtime} / "hypr" / signature;
    }
    if (directory.empty() || !fs::is_directory(directory, error)) {
      directory = fs::path{"/tmp/hypr"} / signature; // Older releases.
    }
    if (!fs::is_directory(directory, error)) {
      return std::nullopt;
    }
    return Paths{(directory / ".socket.sock").string(), (directory / ".socket2.sock").string()};
  }

  HyprlandBackend::HyprlandBackend(Paths paths, std::unique_ptr<Backend> windows)
      : paths_(std::move(paths)), windows_(std::move(windows)), events_(paths_.events, ""),
        alive_(std::make_shared<bool>(true)) {
    connections_.push_back(events_.signal_line().connect(sigc::mem_fun(*this, &HyprlandBackend::on_event)));
    connections_.push_back(
        events_.signal_connection_changed().connect(sigc::mem_fun(*this, &HyprlandBackend::on_connection_changed))
    );
    connections_.push_back(windows_->signal_active_window_changed().connect([this] {
      signal_active_window_changed_.emit();
    }));
    connections_.push_back(windows_->signal_availability_changed().connect([this] {
      signal_availability_changed_.emit();
    }));
    // Hyprland sends no IPC event when a workspace's id changes, but the workspace
    // protocol notices. The reference re-reads the list on that cue; so does Shelly.
    connections_.push_back(windows_->signal_workspaces_changed().connect([this] {
      if (events_.connected()) {
        schedule_refresh();
      }
    }));

    // Which dispatcher syntax this Hyprland speaks.
    const std::weak_ptr<bool> alive = alive_;
    ipc::request(paths_.requests, "j/status", request_options(), [this, alive](std::optional<std::string> reply) {
      if (!alive.expired() && reply) {
        lua_ = hyprland::config_is_lua(*reply);
        kLog.debug("config language: {}", *lua_ ? "lua" : "hyprlang");
      }
    });

    events_.start();
  }

  HyprlandBackend::~HyprlandBackend() {
    alive_.reset();
    refresh_timer_.disconnect();
    for (sigc::connection& connection : connections_) {
      connection.disconnect();
    }
  }

  Capabilities HyprlandBackend::capabilities() const {
    Capabilities capabilities = windows_->capabilities();
    capabilities.workspaces = events_.connected();
    capabilities.workspace_occupancy = true;
    capabilities.workspace_by_number = true; // `workspace N` creates it.
    capabilities.global_workspace_numbers = true;
    capabilities.log_out = events_.connected();
    capabilities.output_power = events_.connected();
    return capabilities;
  }

  // PWR-11. Hyprland keeps them off until it is told otherwise.
  void HyprlandBackend::power_outputs(bool on) { dispatch(hyprland::dispatch_dpms(on, lua_.value_or(false))); }

  void HyprlandBackend::on_connection_changed(bool connected) {
    ++generation_;
    model_.reset();
    refreshing_ = false;
    refresh_again_ = false;
    if (connected) {
      refresh();
    } else {
      publish(); // Nothing is known while the socket is down.
    }
    signal_availability_changed_.emit();
  }

  void HyprlandBackend::on_event(const std::string& line) {
    const std::optional<hyprland::Event> event = hyprland::parse_event(line);
    if (!event || !hyprland::event_changes_model(event->name)) {
      return;
    }
    if (event->name == "focusedmonv2") {
      model_.set_focused_monitor(hyprland::split_arguments(event->data, 2).front());
    } else if (event->name == "urgent") {
      model_.mark_urgent(hyprland::split_arguments(event->data, 1).front());
    }
    schedule_refresh();
  }

  void HyprlandBackend::schedule_refresh() {
    if (refresh_timer_.connected()) {
      return;
    }
    refresh_timer_ = Glib::signal_timeout().connect(
        [this] {
          refresh();
          return false;
        },
        kRefreshDelayMs
    );
  }

  // The whole picture, in the reference's order: the workspace list (and the rules that
  // add persistent workspaces), then which workspace each monitor shows, then the windows.
  void HyprlandBackend::refresh() {
    if (refreshing_) {
      refresh_again_ = true; // One more round once this one is done.
      return;
    }
    refreshing_ = true;
    const std::uint64_t generation = generation_;
    const std::weak_ptr<bool> alive = alive_;
    const auto current = [this, alive, generation] { return !alive.expired() && generation == generation_; };

    ipc::request(paths_.requests, "j/workspaces", request_options(), [this, current](std::optional<std::string> list) {
      if (!current()) {
        return;
      }
      if (!list || !model_.apply_workspaces(*list)) {
        kLog.debug("workspace list not usable; keeping the last one");
        finish_refresh();
        return;
      }
      ipc::request(
          paths_.requests, "j/workspacerules", request_options(), [this, current](std::optional<std::string> rules) {
            if (!current()) {
              return;
            }
            if (rules) {
              model_.apply_rules(*rules);
            }
            ipc::request(
                paths_.requests, "j/monitors", request_options(), [this, current](std::optional<std::string> monitors) {
                  if (!current()) {
                    return;
                  }
                  if (monitors) {
                    model_.apply_monitors(*monitors);
                  }
                  ipc::request(
                      paths_.requests, "j/clients", request_options(),
                      [this, current](std::optional<std::string> clients) {
                        if (!current()) {
                          return;
                        }
                        if (clients) {
                          model_.apply_clients(*clients);
                        }
                        finish_refresh();
                      }
                  );
                }
            );
          }
      );
    });
  }

  void HyprlandBackend::finish_refresh() {
    refreshing_ = false;
    publish();
    if (refresh_again_) {
      refresh_again_ = false;
      schedule_refresh();
    }
  }

  void HyprlandBackend::publish() {
    std::vector<Workspace> next = model_.workspaces();
    if (next != workspaces_) {
      workspaces_ = std::move(next);
      signal_workspaces_changed_.emit();
    }
  }

  void HyprlandBackend::dispatch(const std::string& command) {
    ipc::request(paths_.requests, command, request_options(), [command](std::optional<std::string> reply) {
      if (!reply) {
        kLog.warning("no answer to \"{}\"", command);
      }
    });
  }

  // As the reference: any answer counts as success (docs/parity/session.md, "Log out").
  void HyprlandBackend::log_out(std::function<void(bool)> done) {
    const std::string command = hyprland::dispatch_exit(lua_.value_or(false));
    ipc::request(
        paths_.requests, command, request_options(), [done = std::move(done)](std::optional<std::string> reply) {
          if (!reply) {
            kLog.warning("Hyprland did not answer the exit request");
          }
          done(reply.has_value());
        }
    );
  }

  void HyprlandBackend::focus_output(const std::string& output) {
    if (!output.empty()) {
      dispatch(hyprland::dispatch_focus_monitor(output, lua_.value_or(false)));
    }
  }

  void HyprlandBackend::switch_to(const Workspace& workspace) {
    std::string selector = model_.selector_for(workspace.id);
    if (selector.empty()) {
      // Not known: send the id itself, unless it is a negative id, which the
      // dispatcher would read as a relative move.
      long long value = 0;
      const auto [end, error] = std::from_chars(workspace.id.data(), workspace.id.data() + workspace.id.size(), value);
      if (workspace.id.empty()
          || (error == std::errc{} && end == workspace.id.data() + workspace.id.size() && value < 0)) {
        return;
      }
      selector = workspace.id;
    }
    dispatch(hyprland::dispatch_workspace(selector, lua_.value_or(false)));
  }

  // Hyprland numbers workspaces across all monitors, and `workspace N` creates N when it
  // does not exist (WS-10, WS-11).
  void HyprlandBackend::switch_to_number(int number, const std::string& /*output*/) {
    if (number > 0) {
      dispatch(hyprland::dispatch_workspace(std::to_string(number), lua_.value_or(false)));
    }
  }

} // namespace shelly::compositor
