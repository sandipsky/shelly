#pragma once

#include "compositor/fullscreen_watch.hpp"
#include "compositor/output_management.hpp"
#include "compositor/output_power.hpp"

#include <functional>
#include <memory>
#include <optional>
#include <sigc++/signal.h>
#include <string>
#include <string_view>
#include <vector>

// The compositor layer (ARCH-11 to ARCH-13).
//
// One interface, four implementations: hyprland, niri, mango and generic. Services
// and widgets talk to the compositor only through it. A capability that a compositor
// does not offer is reported as missing, and the UI that depends on it disables
// itself instead of failing (ARCH-12).
namespace shelly::compositor {

  // One workspace as the compositor reports it.
  struct Workspace {
    std::string id;        // The backend's own stable identifier; opaque to callers.
    int number = 0;        // The workspace's number, 1-based, when it has one; 0 otherwise.
    std::string name;      // The workspace's name; empty when it has none.
    std::string output;    // Connector name of the output it is on ("DP-1"); empty when unknown.
    bool active = false;   // The workspace shown on its output right now.
    bool focused = false;  // Active, and on the output that has keyboard focus.
    bool occupied = false; // Has at least one window.
    bool urgent = false;   // Has a window that asks for attention.

    bool operator==(const Workspace&) const = default;
  };

  // The window that has keyboard focus.
  struct Window {
    std::string app_id;
    std::string title;
    std::string output; // Connector name; empty when unknown.

    bool operator==(const Window&) const = default;
  };

  // What this compositor can do. Fixed for a backend except `connected`-dependent
  // ones, which is why capabilities_changed exists.
  struct Capabilities {
    bool workspaces = false;          // The workspace list is available.
    bool workspace_occupancy = false; // Workspace::occupied is meaningful.
    bool workspace_by_number = false; // switch_to_number() can reach a workspace that does not exist yet.
    // One numbering spans all outputs (Hyprland), rather than each output counting its
    // own workspaces (niri, Mango). Decides what a Fixed workspace list shows (WS-10).
    bool global_workspace_numbers = false;
    bool active_window = false; // The focused window is known.
    bool maximize = false;      // toggle_maximize() maximizes; otherwise it falls back to fullscreen (AW-06).
    bool close = false;         // close_active_window() works.

    // The output list with its modes is the same for every backend: see Backend::outputs().
    // Screens on and off through the compositor's own IPC (PWR-11). Elsewhere
    // wlr-output-power-management may still do it: see Backend::can_power_outputs().
    bool output_power = false;
    bool log_out = false;  // Ending the session (SES-06, M4).
    bool overview = false; // Overview state (BAR-15, M9).

    bool operator==(const Capabilities&) const = default;
  };

  class Backend {
  public:
    virtual ~Backend() = default;
    Backend(const Backend&) = delete;
    Backend& operator=(const Backend&) = delete;

    // "hyprland", "niri", "mango" or "generic".
    [[nodiscard]] virtual std::string_view name() const = 0;

    // False while the compositor's socket is down. The backend reconnects on its own
    // (ARCH-13); state is empty meanwhile.
    [[nodiscard]] virtual bool connected() const = 0;

    [[nodiscard]] virtual Capabilities capabilities() const = 0;

    // Every workspace on every output, in the compositor's order.
    [[nodiscard]] virtual const std::vector<Workspace>& workspaces() const = 0;

    // Switches to a workspace from workspaces().
    virtual void switch_to(const Workspace& workspace) = 0;

    // Switches to workspace `number` (1-based) as seen from `output`, creating it if the
    // compositor creates workspaces on demand. This is how a fixed workspace widget
    // reaches a workspace that has no windows yet (WS-11).
    virtual void switch_to_number(int number, const std::string& output) = 0;

    // Nothing when no window has focus.
    [[nodiscard]] virtual const std::optional<Window>& active_window() const = 0;

    // BAR-15: whether the workspace shown on `output` (a connector name) has a window that
    // is not minimised, as the reference's activeWorkspaceHasWindows decides it: no active
    // workspace on that output means no. By default the active workspace's `occupied`;
    // a backend that knows more says so.
    [[nodiscard]] virtual bool active_workspace_has_windows(const std::string& output) const;

    // BAR-15: whether the compositor's overview is open. Only niri reports it
    // (Capabilities::overview); elsewhere it is never open.
    [[nodiscard]] virtual bool overview_open() const { return false; }

    // The connector of the output with keyboard focus (IPC-02): the one showing the
    // focused workspace, else the focused window's. Empty when neither is known.
    [[nodiscard]] std::string focused_output() const;

    // Maximizes or restores the focused window; fullscreen where the compositor has no
    // maximize (AW-06). Does nothing without a focused window.
    virtual void toggle_maximize() = 0;

    virtual void close_active_window() = 0;

    // SES-06: ends the session through the compositor's own exit, without asking
    // (docs/parity/session.md, "Log out"). `done` runs on the main loop: true when the
    // compositor took the request. Backends without a native exit answer false at once,
    // and the session service falls back to logind's session commands.
    virtual void log_out(std::function<void(bool)> done) { done(false); }

    // Gives `output` the focus before the launcher starts an application, so its window
    // opens there (LCH-07). Only Hyprland needs it; elsewhere the activation token does
    // (docs/parity/launcher.md, point 12).
    virtual void focus_output(const std::string& /*output*/) {}

    // ARCH-11: the outputs with their modes, and switching one to another of its modes
    // (BAT-03 row 4). The same for every backend, through wlr-output-management (D129):
    // empty when the compositor does not offer it.
    [[nodiscard]] const std::vector<Output>& outputs() const;
    // A temporary change, never written to the compositor's configuration (BAT-03).
    void set_output_mode(const std::string& output, std::size_t mode);
    [[nodiscard]] sigc::signal<void()>& signal_outputs_changed() { return signal_outputs_changed_; }
    // For create_backend().
    void attach_output_management(std::unique_ptr<OutputManagement> outputs);

    // WALL-02: whether any window is fullscreen, for the slideshow's pause. The same for
    // every backend, through wlr-foreign-toplevel-management as in the reference; only
    // followed while watch_fullscreen(true), and always false without the protocol.
    void watch_fullscreen(bool active);
    [[nodiscard]] bool any_window_fullscreen() const;
    [[nodiscard]] sigc::signal<void()>& signal_fullscreen_changed() { return signal_fullscreen_changed_; }
    // For create_backend().
    void attach_fullscreen_watch(std::unique_ptr<FullscreenWatch> watch);

    // PWR-11: every screen off, or back on. Hyprland, niri and Mango through their IPC, as
    // the reference does (power_outputs()); any other compositor through
    // wlr-output-power-management (docs/parity/idle.md, point 3). Nothing happens where
    // neither works.
    [[nodiscard]] bool can_power_outputs() const;
    void set_output_power(bool on);
    // For create_backend().
    void attach_output_power(std::unique_ptr<OutputPower> power);

    [[nodiscard]] sigc::signal<void()>& signal_workspaces_changed() { return signal_workspaces_changed_; }
    [[nodiscard]] sigc::signal<void()>& signal_active_window_changed() { return signal_active_window_changed_; }
    // connected() or capabilities() changed.
    [[nodiscard]] sigc::signal<void()>& signal_availability_changed() { return signal_availability_changed_; }
    // overview_open() changed.
    [[nodiscard]] sigc::signal<void()>& signal_overview_changed() { return signal_overview_changed_; }
    // Windows opened, closed, moved or were minimised in a way that workspaces() does not
    // show; active_workspace_has_windows() may have changed (BAR-15). Backends whose
    // workspaces carry the windows (`occupied`) report it through
    // signal_workspaces_changed() alone.
    [[nodiscard]] sigc::signal<void()>& signal_windows_changed() { return signal_windows_changed_; }

  protected:
    Backend() = default;

    // The compositor's own screen power, for a backend whose capabilities() say
    // output_power.
    virtual void power_outputs(bool /*on*/) {}

    sigc::signal<void()> signal_workspaces_changed_;
    sigc::signal<void()> signal_active_window_changed_;
    sigc::signal<void()> signal_availability_changed_;
    sigc::signal<void()> signal_overview_changed_;
    sigc::signal<void()> signal_windows_changed_;

  private:
    std::unique_ptr<OutputManagement> outputs_;
    sigc::signal<void()> signal_outputs_changed_;
    std::unique_ptr<FullscreenWatch> fullscreen_;
    sigc::signal<void()> signal_fullscreen_changed_;
    std::unique_ptr<OutputPower> output_power_;
  };

  // Which backend the environment calls for (ARCH-12).
  enum class Kind { Hyprland, Niri, Mango, Generic };

  [[nodiscard]] std::string_view kind_name(Kind kind);

  // A lookup of environment variables, so detection can be tested.
  using Environment = const char* (*)(const char* name);

  // Chooses the backend from the environment: the compositor's own instance variable
  // wins; anything else is the generic backend.
  [[nodiscard]] Kind detect(Environment environment);

  // The backend for this session. Call after the display is open. Never null: with
  // nothing to talk to, it is a generic backend without capabilities.
  [[nodiscard]] std::unique_ptr<Backend> create_backend();

} // namespace shelly::compositor
