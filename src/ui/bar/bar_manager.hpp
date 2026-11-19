#pragma once

#include "ui/bar/bar_window.hpp"

#include <functional>
#include <giomm/listmodel.h>
#include <gtkmm/application.h>
#include <sigc++/connection.h>
#include <vector>

namespace shelly::ui::bar {

  // Owns the bars: one per connected output (MON-01).
  //
  //   - Outputs coming and going add and remove bars without a restart.
  //   - Colour, opacity, font size and font weight restyle the existing bars in place;
  //     only a change of position builds new ones (BAR-17).
  //   - With auto-hide On or Smart the bars reserve no space: the panel manager learns
  //     their band from here, and a bar is told when a panel opened from it is open
  //     (DS-42).
  class BarManager {
  public:
    BarManager(Gtk::Application& application, const Services& services);
    ~BarManager();
    BarManager(const BarManager&) = delete;
    BarManager& operator=(const BarManager&) = delete;

    [[nodiscard]] std::size_t bar_count() const { return bars_.size(); }

    // NFR-03: `callback` runs once, as soon as some bar has painted its first frame (at
    // once if one already has), so slower surfaces can wait for the bar to be on screen.
    void when_painted(std::function<void()> callback);

    // LOCK-24: while the session is locked no new surface is made. gtk4-layer-shell turns
    // any non-lock surface this process makes while it holds a lock into a stub that never
    // shows, even after the unlock; outputs that arrive meanwhile get theirs afterwards.
    void set_held(bool held);

  private:
    void sync_with_monitors();
    void rebuild_all();
    void apply_style();
    void apply_band();
    void follow_panels();
    void painted();

    Gtk::Application& application_;
    Services services_;
    Glib::RefPtr<Gio::ListModel> monitors_;
    std::vector<BarWindow*> bars_; // Owned by GTK once shown; closed and deleted through close().
    bool held_ = false;
    bool painted_ = false;
    std::vector<std::function<void()>> when_painted_;
    sigc::connection painted_idle_;
    std::vector<sigc::connection> connections_;
  };

} // namespace shelly::ui::bar
