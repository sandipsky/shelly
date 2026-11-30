#pragma once

#include "settings/context.hpp"
#include "settings/shell_presence.hpp"
#include "settings/sidebar.hpp"
#include "ui/components/icon_button.hpp"

#include <gtkmm/applicationwindow.h>
#include <gtkmm/box.h>
#include <gtkmm/label.h>
#include <gtkmm/stack.h>
#include <sigc++/connection.h>
#include <string>
#include <vector>

namespace shelly::settings {

  class SettingsPage;

  // The Settings window (SET-01 to SET-06): a normal application window with a compact
  // custom title bar, the sidebar on the left and the selected page on the right.
  //
  //   - Default about 960 x 660, minimum 720 x 480; the size is remembered (SET-06).
  //   - Ctrl+F focuses the search field (SET-20); a result opens its page or sub-page,
  //     scrolls to the row and highlights it (SET-23).
  //   - A quiet banner says so when the shell is not running (SET-14), and another when
  //     config.toml cannot be read or a change could not be saved (CFG-03, D14).
  class SettingsWindow : public Gtk::ApplicationWindow {
  public:
    SettingsWindow(config::Store& store, services::SystemFont& system_font);
    ~SettingsWindow() override;

  private:
    void build_titlebar();
    Gtk::Widget& build_banners();
    void build_pages();
    [[nodiscard]] SettingsPage* page_at(const Location& location) const;
    void navigate(const Location& location);
    void reveal(const config::Setting& setting);
    void refresh_banners();
    void restore_size();
    void save_size() const;

    WidgetAvailability availability_; // Before the context, which refers to it.
    services::SoundPlayer sounds_;    // The same; connects to PipeWire only once a sound is played.
    Context context_;                 // Before the pages: they hold on to it.
    Sidebar sidebar_;
    Gtk::Stack stack_;
    std::vector<SettingsPage*> pages_; // Managed, inside stack_.
    Location current_;

    ShellPresence presence_;
    Gtk::Box presence_banner_;
    Gtk::Box error_banner_;
    Gtk::Label error_text_;
    ui::IconButton error_dismiss_;
    std::string write_error_;

    std::vector<sigc::connection> connections_;
  };

} // namespace shelly::settings
