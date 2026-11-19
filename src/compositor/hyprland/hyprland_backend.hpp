#pragma once

#include "compositor/backend.hpp"
#include "compositor/hyprland/hyprland_model.hpp"
#include "compositor/ipc/unix_socket.hpp"

#include <memory>
#include <optional>
#include <sigc++/connection.h>
#include <string>

namespace shelly::compositor {

  // Hyprland (docs/parity/compositor-hyprland.md).
  //
  //   workspaces       Hyprland's IPC: the event socket (.socket2.sock) says that
  //                    something changed, the request socket (.socket.sock) says what
  //   active window    wlr-foreign-toplevel-management, as in the reference; also
  //   maximize, close  through that protocol (its set_maximized and close requests)
  //
  // Every request is asynchronous (NFR-01). A burst of events is answered by one
  // refresh of the workspace list.
  class HyprlandBackend final : public Backend {
  public:
    struct Paths {
      std::string requests; // .socket.sock
      std::string events;   // .socket2.sock
    };

    // Where this session's sockets are, from HYPRLAND_INSTANCE_SIGNATURE: under
    // $XDG_RUNTIME_DIR/hypr, or /tmp/hypr on older releases. Nothing without a signature.
    [[nodiscard]] static std::optional<Paths> find_paths();

    // `windows` supplies the active window and the window actions.
    HyprlandBackend(Paths paths, std::unique_ptr<Backend> windows);
    ~HyprlandBackend() override;

    [[nodiscard]] std::string_view name() const override { return "hyprland"; }
    [[nodiscard]] bool connected() const override { return events_.connected(); }
    [[nodiscard]] Capabilities capabilities() const override;
    [[nodiscard]] const std::vector<Workspace>& workspaces() const override { return workspaces_; }
    void switch_to(const Workspace& workspace) override;
    void switch_to_number(int number, const std::string& output) override;
    [[nodiscard]] const std::optional<Window>& active_window() const override { return windows_->active_window(); }
    void toggle_maximize() override { windows_->toggle_maximize(); }
    void close_active_window() override { windows_->close_active_window(); }
    void log_out(std::function<void(bool)> done) override;
    void focus_output(const std::string& output) override;

  private:
    void power_outputs(bool on) override;
    void on_event(const std::string& line);
    void on_connection_changed(bool connected);
    void schedule_refresh();
    void refresh();
    void finish_refresh();
    void publish();
    void dispatch(const std::string& command);

    Paths paths_;
    std::unique_ptr<Backend> windows_;
    ipc::LineStream events_;
    hyprland::Model model_;
    std::vector<Workspace> workspaces_;

    std::optional<bool> lua_; // Whether the config is Lua; asked once per process.
    bool refreshing_ = false;
    bool refresh_again_ = false;
    std::uint64_t generation_ = 0; // Bumped on every reconnect: late replies are dropped.
    sigc::connection refresh_timer_;
    std::vector<sigc::connection> connections_;
    std::shared_ptr<bool> alive_;
  };

} // namespace shelly::compositor
