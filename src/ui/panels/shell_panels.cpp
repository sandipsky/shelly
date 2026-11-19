#include "ui/panels/shell_panels.hpp"

#include "ui/bar/bar_widget.hpp"
#include "ui/panels/clipboard_panel.hpp"
#include "ui/panels/launcher_panel.hpp"
#include "ui/panels/session_panel.hpp"
#include "ui/panels/wallpaper_panel.hpp"

#include <gdkmm/clipboard.h>
#include <gdkmm/display.h>

namespace shelly::ui {

  std::function<Gtk::Widget*()> launcher_panel(const bar::Services& services) {
    return [services] {
      ui::PanelManager& panels = services.panels;
      services::ClipboardService& clipboard = services.clipboard;
      return Gtk::make_managed<LauncherPanel>(LauncherDependencies{
          .launcher = services.launcher,
          .calculator = services.calculator,
          .config = services.config,
          .compositor = services.compositor,
          // LCH-05: through the clipboard service when the compositor allows it; else
          // GDK's clipboard, which works while the launcher has the keyboard.
          .copy_text =
              [&clipboard](const std::string& text) {
                if (clipboard.copy_text(text)) {
                  return true;
                }
                if (const Glib::RefPtr<Gdk::Display> display = Gdk::Display::get_default()) {
                  display->get_clipboard()->set_text(text);
                  return true;
                }
                return false;
              },
          .close = [&panels] { panels.close(); },
      });
    };
  }

  std::function<Gtk::Widget*()> clipboard_panel(const bar::Services& services) {
    return [services] {
      ui::PanelManager& panels = services.panels;
      return Gtk::make_managed<ClipboardPanel>(ClipboardPanel::Dependencies{
          .clipboard = services.clipboard,
          .config = services.config,
          .close = [&panels](bool immediately) {
            if (immediately) {
              panels.close_immediately();
            } else {
              panels.close();
            }
          },
      });
    };
  }

  std::function<Gtk::Widget*()> session_panel(const bar::Services& services) {
    return [services] {
      ui::PanelManager& panels = services.panels;
      return Gtk::make_managed<SessionPanel>(services.config, services.session, [&panels] { panels.close(); });
    };
  }

  std::function<Gtk::Widget*()> wallpaper_panel(const bar::Services& services) {
    return [services] {
      ui::PanelManager& panels = services.panels;
      return Gtk::make_managed<WallpaperPanel>(WallpaperPanel::Dependencies{
          .config = services.config,
          .wallpaper = services.wallpaper,
          .monitor = [&panels] { return panels.monitor(); },
      });
    };
  }

  std::optional<std::string> toggle_from_ipc(const std::string& id, const bar::Services& services) {
    ui::PanelManager& panels = services.panels;
    if (panels.locked()) {
      return std::string{"The session is locked"}; // LOCK-24
    }
    if (panels.open_id() == id) {
      panels.close();
      return std::nullopt;
    }
    std::function<Gtk::Widget*()> build;
    std::string layer_namespace = "shelly-panel";
    if (id == kLauncherPanel) {
      build = launcher_panel(services);
      layer_namespace = kLauncherNamespace;
    } else if (id == kClipboardPanel) {
      // WGT-03: no data-control, or history switched off (docs/parity/clipboard.md, points 2, 8).
      if (const std::optional<std::string> reason = services.clipboard.unavailable_reason()) {
        return reason;
      }
      build = clipboard_panel(services);
    } else if (id == kSessionPanel) {
      build = session_panel(services);
    } else if (id == kWallpaperPanel) {
      build = wallpaper_panel(services); // WPW-01, IPC-01: centred on the focused output.
    } else {
      return std::string{"unknown panel"};
    }
    panels.open(
        PanelRequest{
            .id = id,
            .anchor = nullptr,
            .monitor = {},
            .bar_edge = Gtk::PositionType::TOP,
            .placement = PanelPlacement::Centre,
            .layer_namespace = std::move(layer_namespace),
            .build = std::move(build),
        }
    );
    return std::nullopt;
  }

} // namespace shelly::ui
