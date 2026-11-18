#pragma once

#include "compositor/backend.hpp"
#include "core/config/store.hpp"
#include "services/calculator.hpp"
#include "services/launcher_service.hpp"
#include "ui/components/panel.hpp"
#include "ui/components/text_field.hpp"

#include <functional>
#include <giomm/liststore.h>
#include <gtkmm/gridview.h>
#include <gtkmm/label.h>
#include <gtkmm/listview.h>
#include <gtkmm/scrolledwindow.h>
#include <gtkmm/singleselection.h>
#include <gtkmm/stack.h>
#include <optional>
#include <sigc++/connection.h>
#include <string>
#include <vector>

namespace shelly::ui {

  // What the launcher needs from the rest of the shell.
  struct LauncherDependencies {
    services::LauncherService& launcher;
    services::CalculatorService& calculator;
    config::Store& config;
    compositor::Backend& compositor;
    // Puts text on the clipboard (LCH-05). False when it could not.
    std::function<bool(const std::string&)> copy_text;
    std::function<void()> close;
  };

  // The launcher (LCH-01 to LCH-08; docs/parity/launcher.md, "The panel"): the reference's
  // Simple layout, a centred panel with a search field that has the keyboard.
  //
  //   - List: icon, name and description per row. Grid: icons with names underneath, five
  //     to a row; rows while a calculation is shown (point 2).
  //   - Every keystroke ranks the applications at once; a calculation joins as the first
  //     row when the worker has an answer (LCH-05, point 11).
  //   - Up and Down move the selection (a row of the grid), Left and Right move between
  //     tiles of the grid, Page Up and Page Down by a page; never wrapping. Enter launches
  //     the selection, or copies the calculation and closes; a click does the same.
  //   - A launch that fails leaves the launcher open; the reason is logged.
  class LauncherPanel : public Panel {
  public:
    explicit LauncherPanel(LauncherDependencies dependencies);
    ~LauncherPanel() override;
    LauncherPanel(const LauncherPanel&) = delete;
    LauncherPanel& operator=(const LauncherPanel&) = delete;

    class Item;

  private:
    void run_query();
    void show_results();
    void move_selection(int delta);
    void activate_selected();
    void activate(const Glib::RefPtr<Item>& item);
    [[nodiscard]] bool grid_shown() const;
    [[nodiscard]] int page_size() const;

    LauncherDependencies deps_;
    TextField search_;
    Gtk::Stack views_;
    Gtk::ScrolledWindow list_scroll_;
    Gtk::ScrolledWindow grid_scroll_;
    Gtk::ListView list_;
    Gtk::GridView grid_;
    Gtk::Label empty_;
    Glib::RefPtr<Gio::ListStore<Item>> store_;
    Glib::RefPtr<Gtk::SingleSelection> selection_;

    std::string query_;
    std::optional<services::Calculation> calculation_;
    bool calculation_pending_ = false;
    bool activate_when_ready_ = false;
    bool busy_ = false; // A launch is on its way.
    std::vector<sigc::connection> connections_;
    std::shared_ptr<bool> alive_;
  };

} // namespace shelly::ui
