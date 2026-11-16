#pragma once

#include "core/color.hpp"
#include "ui/components/icon.hpp"
#include "ui/components/swatch.hpp"

#include <gtkmm/box.h>
#include <gtkmm/label.h>
#include <gtkmm/listbox.h>
#include <gtkmm/popover.h>
#include <gtkmm/scrolledwindow.h>
#include <gtkmm/togglebutton.h>
#include <optional>
#include <sigc++/signal.h>
#include <string>
#include <vector>

namespace shelly::ui {

  // Picks one of a list of options from a popover (DS-20), for lists too long for a
  // Segmented control. Items may carry a colour swatch and be grouped under headings
  // (WS-15).
  //
  // It opens a popover, so it must never be used on a lock surface (ARCH-24).
  class Dropdown : public Gtk::Box {
  public:
    struct Item {
      std::string id;
      Glib::ustring label;
      std::optional<Rgba> swatch = std::nullopt;
      Glib::ustring group = {}; // Heading shown above the first item of each group.
    };

    Dropdown();
    ~Dropdown() override;

    void set_items(std::vector<Item> items);

    // Selects without emitting signal_changed(): a value set from code is not a user edit.
    void set_selected(const std::string& id);
    [[nodiscard]] std::string selected() const;

    // Emitted when the user picks another item.
    [[nodiscard]] sigc::signal<void(const std::string&)>& signal_changed() { return signal_changed_; }

  private:
    void rebuild();
    void refresh_button();
    void refresh_checks();
    void on_row_activated(Gtk::ListBoxRow* row);
    void on_toggled();

    Gtk::ToggleButton button_;
    Swatch button_swatch_;
    Gtk::Label button_label_;
    Icon chevron_;

    Gtk::Popover popover_;
    Gtk::ScrolledWindow scroll_;
    Gtk::ListBox list_;

    std::vector<Item> items_;
    std::vector<Icon*> checks_; // One per item; visible on the selected one.
    std::optional<std::size_t> selected_;
    sigc::signal<void(const std::string&)> signal_changed_;
  };

} // namespace shelly::ui
