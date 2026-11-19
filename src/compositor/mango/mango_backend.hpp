#pragma once

#include "compositor/backend.hpp"
#include "compositor/ipc/unix_socket.hpp"
#include "compositor/mango/mango_model.hpp"

#include <memory>
#include <sigc++/connection.h>
#include <string>
#include <vector>

namespace shelly::compositor {

  // MangoWM (docs/parity/compositor-mango.md), through its IPC socket: `watch
  // all-monitors` on one connection pushes the monitor table; commands go over short
  // connections of their own, plain text, one JSON line back.
  class MangoBackend final : public Backend {
  public:
    // The socket path is the value of MANGO_INSTANCE_SIGNATURE, when that is a socket.
    [[nodiscard]] static std::optional<std::string> find_socket();

    explicit MangoBackend(std::string socket_path);
    ~MangoBackend() override;

    [[nodiscard]] std::string_view name() const override { return "mango"; }
    [[nodiscard]] bool connected() const override { return events_.connected(); }
    [[nodiscard]] Capabilities capabilities() const override;
    [[nodiscard]] const std::vector<Workspace>& workspaces() const override { return workspaces_; }
    void switch_to(const Workspace& workspace) override;
    void switch_to_number(int number, const std::string& output) override;
    [[nodiscard]] const std::optional<Window>& active_window() const override { return active_window_; }
    void toggle_maximize() override;
    void close_active_window() override;
    void log_out(std::function<void(bool)> done) override;

  private:
    void power_outputs(bool on) override;
    void on_line(const std::string& line);
    void schedule_clients();
    void publish();
    void dispatch(std::string command);

    std::string socket_path_;
    // Every output ever seen: one that sleeps may leave the lists, and must still wake.
    std::vector<std::string> known_outputs_;
    ipc::LineStream events_;
    mango::Model model_;
    std::vector<Workspace> workspaces_;
    std::optional<Window> active_window_;
    sigc::connection clients_timer_;
    std::vector<sigc::connection> connections_;
    std::shared_ptr<bool> alive_;
  };

} // namespace shelly::compositor
