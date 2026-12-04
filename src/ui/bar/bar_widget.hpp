#pragma once

#include "compositor/backend.hpp"
#include "core/config/store.hpp"
#include "services/app_index.hpp"
#include "services/audio_service.hpp"
#include "services/bluetooth_service.hpp"
#include "services/brightness_service.hpp"
#include "services/calculator.hpp"
#include "services/clipboard_service.hpp"
#include "services/launcher_service.hpp"
#include "services/network_service.hpp"
#include "services/notification_service.hpp"
#include "services/power_profiles_service.hpp"
#include "services/session_service.hpp"
#include "services/system_monitor.hpp"
#include "services/time_service.hpp"
#include "services/upower_service.hpp"
#include "services/wallpaper_service.hpp"
#include "services/weather_service.hpp"
#include "ui/panels/panel_manager.hpp"

#include <functional>
#include <glibmm/ustring.h>
#include <gtkmm/box.h>
#include <sigc++/connection.h>
#include <sigc++/signal.h>
#include <string>
#include <vector>

namespace shelly::ui::bar {

  // The screen edge a bar sits on (BAR-02).
  enum class Edge { Top, Bottom, Left, Right };

  [[nodiscard]] Edge edge_from_config(const std::string& position);
  [[nodiscard]] constexpr bool is_vertical(Edge edge) { return edge == Edge::Left || edge == Edge::Right; }
  // The same edge as GTK names it, for panel placement (DS-42).
  [[nodiscard]] Gtk::PositionType position_of(Edge edge);
  // The side of a bar on `edge` that faces into the screen (DS-41): below a top bar,
  // right of a left one.
  [[nodiscard]] Gtk::PositionType inward_of(Edge edge);

  // What the bar and its widgets read their state from (ARCH-10). Owned by the shell.
  struct Services {
    config::Store& config;
    compositor::Backend& compositor;
    services::TimeService& time;
    services::AppIndex& apps;
    ui::PanelManager& panels;
    services::SystemMonitor& sysmon;
    services::AudioService& audio;
    services::UPowerService& upower;
    services::PowerProfilesService& power_profiles;
    services::BrightnessService& brightness;
    services::NetworkService& network;
    services::BluetoothService& bluetooth;
    services::WeatherService& weather;
    services::SessionService& session;
    services::LauncherService& launcher;
    services::CalculatorService& calculator;
    services::ClipboardService& clipboard;
    services::NotificationService& notifications;
    services::WallpaperService& wallpaper;
  };

  // What a bar widget is given when it is built. A bar is rebuilt when its position
  // changes (BAR-17), so the edge is fixed for a widget's lifetime.
  struct Context {
    Services services;
    std::string output; // Connector name of the output this bar is on (MON-02).
    Edge edge = Edge::Top;

    [[nodiscard]] bool vertical() const { return is_vertical(edge); }
  };

  // Base class of the seventeen bar widgets (WGT-01). A widget supplies its content and
  // reacts to the gestures of DS-44; the WidgetHost around it applies the rules common
  // to all widgets: visibility, hover tint, tooltip, gesture dispatch, scroll steps.
  //
  // Widgets read state from services and the compositor backend and never touch
  // D-Bus, sockets or Wayland themselves (ARCH-10).
  class BarWidget : public Gtk::Box {
  public:
    ~BarWidget() override;

    // The widget's id as config.toml spells it: "clock", "active_window".
    [[nodiscard]] const std::string& id() const { return id_; }

    [[nodiscard]] bool on_vertical_bar() const { return context_.vertical(); }
    // The edge of the bar the widget is on.
    [[nodiscard]] Edge edge() const { return context_.edge; }
    // DS-41: the side of the bar that faces into the screen, where its tooltips open.
    [[nodiscard]] Gtk::PositionType inward() const { return inward_of(context_.edge); }

    // WGT-03: false while the backing service has nothing to show. The host then
    // gives the widget no space.
    [[nodiscard]] bool available() const { return available_; }

    // WGT-04: every widget has a tooltip. Empty means none right now.
    [[nodiscard]] const Glib::ustring& tooltip() const { return tooltip_; }

    // DS-44. The table there is complete: a widget overrides only the gestures it lists.
    virtual void primary_click() {}
    virtual void secondary_click() {}
    // One step per wheel notch; positive is down, or to the right.
    virtual void scroll(int /*steps*/) {}

    // Whether the host tints the whole widget on hover (DS-40). A widget made of
    // several targets, like the workspace indicators, handles hover itself.
    [[nodiscard]] virtual bool hover_tints_whole_widget() const { return true; }

    // Whether the widget keeps a minimum length along the bar that its content may not
    // fill (the stylesheet sets it on the host). What is left over after the content
    // belongs to the bar: no hover tint, tooltip or click there (D260).
    [[nodiscard]] virtual bool reserves_minimum_length() const { return false; }

    // Emitted when available() or tooltip() changes.
    [[nodiscard]] sigc::signal<void()>& signal_changed() { return signal_changed_; }

  protected:
    BarWidget(const Context& context, std::string id);

    [[nodiscard]] const Context& context() const { return context_; }
    [[nodiscard]] const Services& services() const { return context_.services; }
    [[nodiscard]] compositor::Backend& compositor() const { return context_.services.compositor; }
    [[nodiscard]] const config::Snapshot& settings() const { return context_.services.config.snapshot(); }

    // The bar's text size in pixels (BAR-05), for sizes that follow it.
    [[nodiscard]] int bar_font_size() const { return static_cast<int>(settings().get_int("bar.font_size")); }

    void set_available(bool available);
    void set_widget_tooltip(const Glib::ustring& tooltip);

    // DS-42, DS-44: opens this widget's popup, or closes it when it is open. `build`
    // returns the popup's body as a managed widget; it runs each time the popup opens.
    void toggle_panel(
        const std::string& panel_id, std::function<Gtk::Widget*()> build,
        ui::PanelPlacement placement = ui::PanelPlacement::NearWidget, std::string layer_namespace = "shelly-panel"
    );
    // Whether this widget's popup `panel_id` is open.
    [[nodiscard]] bool panel_open(const std::string& panel_id) const;

    // Calls `slot` whenever the setting changes, for as long as the widget lives.
    void watch(const std::string& key, sigc::slot<void()> slot);
    // Keeps a connection for the widget's lifetime and ends it with the widget.
    void keep(sigc::connection connection);

  private:
    Context context_;
    std::string id_;
    bool available_ = true;
    Glib::ustring tooltip_;
    std::vector<sigc::connection> connections_;
    sigc::signal<void()> signal_changed_;
  };

} // namespace shelly::ui::bar
