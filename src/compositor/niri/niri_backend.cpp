#include "compositor/niri/niri_backend.hpp"

#include "core/log.hpp"

#include <algorithm>

namespace shelly::compositor {

  namespace {

    constexpr log::Domain kLog{"niri"};

    ipc::RequestOptions request_options() {
      ipc::RequestOptions options;
      options.reply_end = ipc::ReplyEnd::FirstLine; // One JSON line per reply.
      options.timeout_ms = 500;
      return options;
    }

  } // namespace

  NiriBackend::NiriBackend(std::string socket_path)
      : socket_path_(std::move(socket_path)), events_(socket_path_, std::string{niri::kEventStreamRequest}) {
    connections_.push_back(events_.signal_line().connect(sigc::mem_fun(*this, &NiriBackend::on_line)));
    // The cached state is kept across a reconnect, as in the reference: the new stream
    // starts with a full snapshot that replaces it.
    connections_.push_back(events_.signal_connection_changed().connect([this](bool) {
      signal_availability_changed_.emit();
    }));
    events_.start();
  }

  NiriBackend::~NiriBackend() {
    for (sigc::connection& connection : connections_) {
      connection.disconnect();
    }
  }

  Capabilities NiriBackend::capabilities() const {
    Capabilities capabilities;
    capabilities.workspaces = model_.has_workspaces();
    capabilities.workspace_occupancy = true;
    // Each output counts its own workspaces, and niri makes them as they fill up: an
    // arbitrary number cannot be asked for.
    capabilities.workspace_by_number = false;
    capabilities.global_workspace_numbers = false;
    capabilities.active_window = true;
    capabilities.maximize = true;
    capabilities.close = true;
    capabilities.overview = true;
    capabilities.log_out = true;
    capabilities.output_power = true;
    return capabilities;
  }

  // PWR-11. niri also wakes its monitors by itself at the next input.
  void NiriBackend::power_outputs(bool on) { action(niri::power_monitors_request(on)); }

  void NiriBackend::on_line(const std::string& line) {
    const bool had_workspaces = model_.has_workspaces();
    const niri::Model::Result result = model_.apply(line);
    if (result == niri::Model::Result::Error) {
      kLog.warning_once("stream-error", "niri refused the event stream: " + line);
      return;
    }
    if (result == niri::Model::Result::Unchanged) {
      return;
    }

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
    // BAR-15: Smart auto-hide shows the bar while the overview is open.
    const bool overview = model_.overview_open().value_or(false);
    if (overview != overview_open_) {
      overview_open_ = overview;
      signal_overview_changed_.emit();
    }
    if (had_workspaces != model_.has_workspaces()) {
      signal_availability_changed_.emit();
    }
  }

  void NiriBackend::action(std::string request) {
    ipc::request(socket_path_, request, request_options(), [request](std::optional<std::string> reply) {
      if (!reply || !niri::reply_is_ok(*reply)) {
        kLog.warning("niri did not accept {}: {}", request.substr(0, request.size() - 1), reply.value_or("no reply"));
      }
    });
  }

  void NiriBackend::switch_to(const Workspace& workspace) {
    if (const std::optional<std::uint64_t> id = model_.workspace_id(workspace.id)) {
      action(niri::focus_workspace_request(*id));
    }
  }

  // niri keeps one empty workspace after the last used one on every output. A Fixed slot
  // past the workspaces that exist leads there: that is where a new one starts (WS-11).
  void NiriBackend::switch_to_number(int number, const std::string& output) {
    const Workspace* last = nullptr;
    for (const Workspace& workspace : workspaces_) {
      if (!output.empty() && workspace.output != output) {
        continue;
      }
      if (workspace.number == number) {
        switch_to(workspace);
        return;
      }
      if (last == nullptr || workspace.number > last->number) {
        last = &workspace;
      }
    }
    if (last != nullptr && !last->occupied && number > last->number) {
      switch_to(*last);
    }
  }

  // AW-06: niri's maximize is the column's, and it toggles.
  void NiriBackend::toggle_maximize() {
    if (active_window_) {
      action(niri::maximize_column_request());
    }
  }

  // niri may exit before it answers, so no answer is success, as in the reference; only
  // an error it sends back is a failure (docs/parity/session.md, "Log out").
  void NiriBackend::log_out(std::function<void(bool)> done) {
    ipc::request(
        socket_path_, niri::quit_request(), request_options(),
        [done = std::move(done)](std::optional<std::string> reply) {
          const bool refused = reply.has_value() && !niri::reply_is_ok(*reply);
          if (refused) {
            kLog.warning("niri refused to quit: {}", *reply);
          }
          done(!refused);
        }
    );
  }

  void NiriBackend::close_active_window() {
    if (active_window_) {
      action(niri::close_window_request());
    }
  }

} // namespace shelly::compositor
