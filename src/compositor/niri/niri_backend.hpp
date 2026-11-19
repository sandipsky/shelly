#pragma once

#include "compositor/backend.hpp"
#include "compositor/ipc/unix_socket.hpp"
#include "compositor/niri/niri_model.hpp"

#include <memory>
#include <sigc++/connection.h>
#include <string>
#include <vector>

namespace shelly::compositor {

  // niri (docs/parity/compositor-niri.md), through its IPC socket alone: one connection
  // carries the event stream, and each action goes over a short connection of its own.
  //
  // The reference takes the workspace list from ext-workspace-v1 and the focused window
  // from wlr-foreign-toplevel, and joins niri's IPC onto them. niri's event stream
  // already carries all of it, so Shelly reads it from there (docs/DECISIONS.md, D61).
  class NiriBackend final : public Backend {
  public:
    explicit NiriBackend(std::string socket_path);
    ~NiriBackend() override;

    [[nodiscard]] std::string_view name() const override { return "niri"; }
    [[nodiscard]] bool connected() const override { return events_.connected(); }
    [[nodiscard]] Capabilities capabilities() const override;
    [[nodiscard]] const std::vector<Workspace>& workspaces() const override { return workspaces_; }
    void switch_to(const Workspace& workspace) override;
    void switch_to_number(int number, const std::string& output) override;
    [[nodiscard]] const std::optional<Window>& active_window() const override { return active_window_; }
    [[nodiscard]] bool overview_open() const override { return overview_open_; }
    void toggle_maximize() override;
    void close_active_window() override;
    void log_out(std::function<void(bool)> done) override;

  private:
    void power_outputs(bool on) override;
    void on_line(const std::string& line);
    void action(std::string request);

    std::string socket_path_;
    ipc::LineStream events_;
    niri::Model model_;
    std::vector<Workspace> workspaces_;
    std::optional<Window> active_window_;
    bool overview_open_ = false;
    std::vector<sigc::connection> connections_;
  };

} // namespace shelly::compositor
