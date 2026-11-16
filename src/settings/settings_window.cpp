#include "settings/settings_window.hpp"

#include "core/glyphs.hpp"
#include "core/tokens.hpp"
#include "shelly_build_config.hpp"
#include "ui/components/empty_state.hpp"
#include "ui/components/icon_button.hpp"
#include "ui/components/stylesheet.hpp"

#include <gtkmm/box.h>
#include <gtkmm/label.h>
#include <gtkmm/windowhandle.h>

namespace shelly::settings {

  namespace {

    // SET-06.
    constexpr int kDefaultWidth = 960;
    constexpr int kDefaultHeight = 660;
    constexpr int kMinimumWidth = 720;
    constexpr int kMinimumHeight = 480;

  } // namespace

  SettingsWindow::SettingsWindow() {
    add_css_class(ui::kRootClass);
    set_title("Shelly Settings");
    set_icon_name(SHELLY_APP_ID_SETTINGS);
    set_default_size(kDefaultWidth, kDefaultHeight);
    set_size_request(kMinimumWidth, kMinimumHeight);

    // The title bar: a drag handle (so the window moves when floating) holding the
    // title and a close button.
    auto* bar = Gtk::make_managed<Gtk::Box>(Gtk::Orientation::HORIZONTAL, tokens::space_2);
    bar->add_css_class("shelly-settings-titlebar");

    auto* title = Gtk::make_managed<Gtk::Label>("Settings");
    title->add_css_class("shelly-settings-title");
    title->set_xalign(0.0F);
    title->set_hexpand(true);
    bar->append(*title);

    auto* close_button = Gtk::make_managed<ui::IconButton>(glyphs::glyph("x"), "Close");
    close_button->signal_clicked().connect([this] { close(); });
    bar->append(*close_button);

    auto* handle = Gtk::make_managed<Gtk::WindowHandle>();
    handle->set_child(*bar);
    set_titlebar(*handle);

    auto* content = Gtk::make_managed<Gtk::Box>(Gtk::Orientation::VERTICAL, 0);
    content->add_css_class("shelly-settings-content");
    content->append(*Gtk::make_managed<ui::EmptyState>(
        glyphs::glyph("settings"), "Settings pages are on their way",
        "The sidebar, search and the pages arrive with milestone M2. Until then, edit config.toml by hand; "
        "changes apply while Shelly runs."
    ));
    set_child(*content);
  }

} // namespace shelly::settings
