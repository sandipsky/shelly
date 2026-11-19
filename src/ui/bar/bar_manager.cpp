#include "ui/bar/bar_manager.hpp"

#include "core/color.hpp"
#include "core/log.hpp"
#include "core/tokens.hpp"
#include "ui/components/stylesheet.hpp"

#include <algorithm>
#include <cmath>
#include <format>
#include <gdkmm/display.h>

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
      bar->present();
      bars_.push_back(bar);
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

    set_runtime_css(
        "bar",
        std::format(
            ".shelly-bar {{ --shelly-bar-background: {}; --shelly-bar-foreground: {}; "
            "--shelly-bar-font-size: {}px; --shelly-bar-font-weight: {}; --shelly-bar-pill-inset: {}px; }}",
            to_css(background), to_hex(foreground), settings.get_int("bar.font_size"),
            settings.get_int("bar.font_weight"), inset
        )
    );
  }

} // namespace shelly::ui::bar
