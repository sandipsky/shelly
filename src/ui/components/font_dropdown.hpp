#pragma once

#include "ui/components/icon.hpp"
#include "ui/components/text_field.hpp"

#include <gtkmm/box.h>
#include <gtkmm/label.h>
#include <gtkmm/listview.h>
#include <gtkmm/popover.h>
#include <gtkmm/scrolledwindow.h>
#include <gtkmm/stringlist.h>
#include <gtkmm/togglebutton.h>
#include <sigc++/signal.h>
#include <string>
#include <vector>

namespace shelly::ui {

  // Picks an installed font family (APP-01): a Dropdown whose menu has a search field
  // and lists every family in its own face. The list is virtual, so a system with
  // hundreds of families only renders the rows on screen.
  //
  // It opens a popover, so it must never be used on a lock surface (ARCH-24).
  class FontDropdown : public Gtk::Box {
  public:
    FontDropdown();
    ~FontDropdown() override;

    // Shows `family` on the button; it need not be installed. Does not emit
    // signal_changed(): a value set from code is not a user edit.
    void set_family(const std::string& family);
    [[nodiscard]] const std::string& family() const { return family_; }

    // Emitted when the user picks a family.
    [[nodiscard]] sigc::signal<void(const std::string&)>& signal_changed() { return signal_changed_; }

  private:
    void load_families();
    void filter(const Glib::ustring& query);
    void choose(const std::string& family);
    void on_toggled();

    Gtk::ToggleButton button_;
    Gtk::Label button_label_;
    Icon chevron_;

    Gtk::Popover popover_;
    Gtk::Box popover_content_;
    TextField search_;
    Gtk::ScrolledWindow scroll_;
    Gtk::Label empty_;
    Gtk::ListView* list_ = nullptr;
    Glib::RefPtr<Gtk::StringList> shown_;

    std::vector<Glib::ustring> families_; // Every installed family, sorted; loaded on first open.
    std::string family_;
    sigc::signal<void(const std::string&)> signal_changed_;
  };

} // namespace shelly::ui
