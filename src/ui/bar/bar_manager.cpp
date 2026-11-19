#include "ui/bar/bar_manager.hpp"

#include "core/autohide.hpp"
#include "core/color.hpp"
#include "core/log.hpp"
#include "core/tokens.hpp"
#include "ui/components/stylesheet.hpp"

#include <algorithm>
#include <cmath>
#include <format>
#include <gdkmm/display.h>
#include <glibmm/main.h>

namespace shelly::ui::bar {

  namespace {

    constexpr log::Domain kLog{"bar"};

    // docs/parity/bar.md, "Hover highlight": the pill's size across the bar.
    constexpr double kHoverPillRatio = 0.76;

  } // namespace

  BarManager::BarManager(Gtk::Application& application, const Services& services)
      : application_(application), services_(services) {
    for (const char* key :
         {"bar.color", "bar.background_opacity", "bar.font_size", "bar.font_weight", "bar.thickness"}) {
      connections_.push_back(services_.config.connect(key, [this] { apply_style(); }));
    }
    connections_.push_back(services_.config.connect("bar.position", [this] { rebuild_all(); }));
    apply_style();

    // BAR-14, BAR-15: an auto-hide bar reserves nothing, so the panels learn its band here.
    for (const char* key : {"bar.autohide", "bar.thickness", "bar.position"}) {
      connections_.push_back(services_.config.connect(key, [this] { apply_band(); }));
    }
    apply_band();
    // DS-42: the bar a panel was opened from stays revealed while it is open.
    connections_.push_back(services_.panels.signal_changed().connect([this] { follow_panels(); }));

    if (const Glib::RefPtr<Gdk::Display> display = Gdk::Display::get_default()) {
      monitors_ = display->get_monitors();
      // MON-01: hotplug.
      connections_.push_back(monitors_->signal_items_changed().connect([this](guint, guint, guint) {
        sync_with_monitors();
      }));
    }
    sync_with_monitors();
  }

  BarManager::~BarManager() {
    painted_idle_.disconnect();
    for (sigc::connection& connection : connections_) {
      connection.disconnect();
    }
    for (BarWindow* bar : bars_) {
      bar->close();
    }
  }

  // Makes the set of bars match the set of outputs: a bar for each new output, and no
  // bar for an output that is gone.
  void BarManager::set_held(bool held) {
    if (held != held_) {
      held_ = held;
      if (!held_) {
        sync_with_monitors();
      }
    }
  }

  void BarManager::sync_with_monitors() {
    std::vector<Glib::RefPtr<Gdk::Monitor>> present;
    if (monitors_) {
      const guint count = monitors_->get_n_items();
      for (guint i = 0; i < count; ++i) {
        if (auto monitor = std::dynamic_pointer_cast<Gdk::Monitor>(monitors_->get_object(i))) {
          present.push_back(std::move(monitor));
        }
      }
    }

    std::erase_if(bars_, [&present](BarWindow* bar) {
      const bool gone = std::ranges::none_of(present, [bar](const Glib::RefPtr<Gdk::Monitor>& monitor) {
        return monitor->gobj() == bar->monitor()->gobj();
      });
      if (gone) {
        kLog.debug("output {} is gone; removing its bar", bar->monitor()->get_connector().raw());
        bar->close();
      }
      return gone;
    });

    if (held_) {
      return;
    }
    const Edge edge = edge_from_config(services_.config.snapshot().get_string("bar.position"));
    for (const Glib::RefPtr<Gdk::Monitor>& monitor : present) {
      const bool has_bar =
          std::ranges::any_of(bars_, [&monitor](BarWindow* bar) { return bar->monitor()->gobj() == monitor->gobj(); });
      if (has_bar) {
        continue;
      }
      // Managed: GTK deletes the window when it is closed.
      auto* bar = Gtk::make_managed<BarWindow>(monitor, edge, services_);
      application_.add_window(*bar);
      connections_.push_back(bar->signal_first_paint().connect([this] { painted(); }));
      bar->present();
      bars_.push_back(bar);
    }
  }

  void BarManager::when_painted(std::function<void()> callback) {
    if (painted_) {
      callback();
      return;
    }
    when_painted_.push_back(std::move(callback));
  }

  void BarManager::painted() {
    if (painted_) {
      return;
    }
    painted_ = true;
    kLog.debug("first bar on screen {} ms after the start", log::uptime_ms()); // NFR-03
    // Not from inside the frame clock's paint: the callbacks may make surfaces.
    painted_idle_ = Glib::signal_idle().connect([this] {
      std::vector<std::function<void()>> callbacks = std::move(when_painted_);
      when_painted_.clear();
      for (const std::function<void()>& callback : callbacks) {
        callback();
      }
      return false;
    });
  }

  void BarManager::apply_band() {
    const config::Snapshot& settings = services_.config.snapshot();
    const bool reserves = autohide::mode_from_config(settings.get_string("bar.autohide")) == autohide::Mode::Off;
    services_.panels.set_bar_band(
        position_of(edge_from_config(settings.get_string("bar.position"))),
        reserves ? 0 : static_cast<int>(settings.get_int("bar.thickness"))
    );
  }

  void BarManager::follow_panels() {
    const Gtk::Widget* anchor = services_.panels.anchor();
    const Gtk::Root* root = anchor != nullptr ? anchor->get_root() : nullptr;
    for (BarWindow* bar : bars_) {
      const bool from_this_bar = root != nullptr && static_cast<const void*>(root->gobj()) == bar->gobj();
      bar->set_panel_open(from_this_bar);
    }
  }

  // BAR-17: the one change that may recreate the surfaces.
  void BarManager::rebuild_all() {
    for (BarWindow* bar : bars_) {
      bar->close();
    }
    bars_.clear();
    sync_with_monitors();
  }

  // BAR-03 to BAR-06, applied to every bar at once through custom properties that
  // bar.css reads. Existing surfaces restyle in place.
  void BarManager::apply_style() {
    const config::Snapshot& settings = services_.config.snapshot();

    const Rgba color = parse_hex_color(settings.get_string("bar.color")).value_or(tokens::surface);
    // BAR-03: the opacity belongs to the background alone; widgets stay opaque.
    Rgba background = color;
    const double opacity = std::clamp(settings.get_number("bar.background_opacity"), 0.0, 1.0);
    background.a = static_cast<std::uint8_t>(std::lround(opacity * 255.0));
    // BAR-04: text and glyphs take whichever of the light and dark tones reads better.
    const Rgba foreground = readable_on(color, tokens::on_surface, tokens::surface);

    // The hover pill is 0.76 of the bar's thickness, centred (the reference's proportion:
    // 26 px on a 34 px bar). What is left over is its inset from each edge of the bar.
    const auto thickness = static_cast<double>(settings.get_int("bar.thickness"));
    const double pill = std::max(1.0, std::round(thickness * kHoverPillRatio));
    const int inset = static_cast<int>(std::floor((thickness - pill) / 2.0));
    // BAR-14: how far a hidden bar's content moves towards its edge.
    const int slide = autohide::slide_distance(static_cast<int>(thickness));

    set_runtime_css(
        "bar",
        std::format(
            ".shelly-bar {{ --shelly-bar-background: {}; --shelly-bar-foreground: {}; "
            "--shelly-bar-font-size: {}px; --shelly-bar-font-weight: {}; --shelly-bar-pill-inset: {}px; "
            "--shelly-bar-slide: {}px; --shelly-bar-slide-back: -{}px; }}",
            to_css(background), to_hex(foreground), settings.get_int("bar.font_size"),
            settings.get_int("bar.font_weight"), inset, slide, slide
        )
    );
  }

} // namespace shelly::ui::bar
