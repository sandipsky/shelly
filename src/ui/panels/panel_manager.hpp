#pragma once

#include <functional>
#include <gdkmm/monitor.h>
#include <giomm/listmodel.h>
#include <gtkmm/application.h>
#include <gtkmm/enums.h>
#include <gtkmm/widget.h>
#include <memory>
#include <sigc++/connection.h>
#include <sigc++/signal.h>
#include <string>
#include <string_view>
#include <vector>

namespace shelly::ui {

  // Where a panel opens (DS-42).
  enum class PanelPlacement {
    NearWidget, // Aligned to its widget along the bar, 8 px from the bar's edge, clamped on screen.
    Centre,     // Centred on the output, over the scrim.
  };

  // What to open. The content is built when the panel opens and destroyed when it
  // closes, so a closed panel watches and polls nothing (NFR-02).
  struct PanelRequest {
    // Identifies the panel: a second request with the same id from the same anchor
    // closes it again (DS-42).
    std::string id;
    // The bar widget that opened it (its WidgetHost), or nullptr. A near-widget panel
    // needs one; it also keeps the widget's hover tint while open (DS-40, `.open`).
    Gtk::Widget* anchor = nullptr;
    // The output to open on (MON-03, IPC-02). With an anchor it is the anchor's bar's
    // output and may be left empty.
    Glib::RefPtr<Gdk::Monitor> monitor;
    // The screen edge of the bar the anchor sits on.
    Gtk::PositionType bar_edge = Gtk::PositionType::TOP;
    PanelPlacement placement = PanelPlacement::NearWidget;
    // The layer surface's namespace, for compositor layer rules (ARCH-25): the launcher
    // has its own; every other panel is "shelly-panel".
    std::string layer_namespace = "shelly-panel";
    // Returns the panel body, a managed widget (normally a ui::Panel).
    std::function<Gtk::Widget*()> build;
  };

  // Owns the lifetime of popups and panels and enforces DS-42 for all of them:
  //
  //   - Only one is open at a time; opening another closes the first.
  //   - A second click on its widget, a click outside, or Escape closes it.
  //   - "Near widget" is aligned to the widget along the bar, 8 px from the bar's edge,
  //     clamped to stay on screen; "centre" is centred on the output.
  //   - Panels take keyboard focus while open: every panel Shelly has holds controls that
  //     need keyboard navigation (NFR-06).
  //
  // Each panel is a layer surface on the `overlay` layer with the namespace
  // "shelly-panel" (ARCH-25). A click outside it is caught by a "click shield" on every
  // output, as in the reference (D8): a transparent layer surface on the `top` layer,
  // anchored to all four edges. Its exclusive zone of 0 keeps it off the space the bars
  // reserve, so a click on a bar still reaches the bar.
  class PanelManager {
  public:
    // `exclusive_shield`: give the shields exclusive keyboard interactivity, which
    // Hyprland needs before it delivers pointer events to a layer surface (D8).
    PanelManager(Gtk::Application& application, bool exclusive_shield);
    ~PanelManager();
    PanelManager(const PanelManager&) = delete;
    PanelManager& operator=(const PanelManager&) = delete;

    // IPC-02: where a panel without an anchor or a monitor opens, normally the output
    // with keyboard focus. Without a resolver, or when it has no answer, the first
    // output is used.
    void set_focused_monitor(std::function<Glib::RefPtr<Gdk::Monitor>()> resolver) {
      focused_monitor_ = std::move(resolver);
    }

    // Opens the panel, or closes it if this very panel is open from this anchor.
    void toggle(PanelRequest request);
    // Opens the panel, closing any other first.
    void open(PanelRequest request);
    // Closes the open panel, if any, with its closing animation.
    void close();
    // Closes it at once, without the animation, so the keyboard goes straight back to the
    // window underneath (clipboard auto-paste).
    void close_immediately() { close_now(); }

    // LOCK-24: while the session is locked, the open panel closes at once and none opens.
    void set_locked(bool locked);
    [[nodiscard]] bool locked() const { return locked_; }

    [[nodiscard]] bool is_open() const;
    // The id of the open panel; empty when none is open.
    [[nodiscard]] std::string open_id() const;
    // Whether the panel `id` is open from `anchor`.
    [[nodiscard]] bool is_open(std::string_view id, const Gtk::Widget* anchor) const;

    // The output the open panel is on; empty when none is open.
    [[nodiscard]] Glib::RefPtr<Gdk::Monitor> monitor() const;
    // The bar widget the open panel was opened from; nullptr when none is open, or it was
    // opened without one (IPC). DS-42: its bar stays revealed meanwhile.
    [[nodiscard]] Gtk::Widget* anchor() const;

    // BAR-14, BAR-15: an auto-hide bar reserves no space, so panels and shields cannot
    // learn its place from the exclusive zone. `size` is the band along `edge` that the
    // bars occupy without reserving it (their thickness), or 0 while they reserve it
    // (auto-hide Off). Near-widget panels then keep their distance from the band, and the
    // click shields leave it out, so the bar under the pointer still takes clicks.
    void set_bar_band(Gtk::PositionType edge, int size);

    // Emitted when a panel opens or closes.
    [[nodiscard]] sigc::signal<void()>& signal_changed() { return signal_changed_; }

  private:
    class PanelWindow;
    class ShieldWindow;
    struct Open;

    void close_now();
    void sync_shields();
    void destroy_closing();

    Gtk::Application& application_;
    bool exclusive_shield_;
    bool locked_ = false;
    Gtk::PositionType band_edge_ = Gtk::PositionType::TOP;
    int band_size_ = 0;
    std::function<Glib::RefPtr<Gdk::Monitor>()> focused_monitor_;
    Glib::RefPtr<Gio::ListModel> monitors_;
    std::unique_ptr<Open> open_;
    // A panel that is playing its closing animation; destroyed when it ends.
    std::unique_ptr<PanelWindow> closing_;
    sigc::connection closing_timer_;
    std::vector<std::unique_ptr<ShieldWindow>> shields_;
    std::vector<sigc::connection> connections_;
    sigc::signal<void()> signal_changed_;
  };

} // namespace shelly::ui
