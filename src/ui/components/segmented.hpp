#pragma once

#include <gtkmm/box.h>
#include <gtkmm/togglebutton.h>
#include <sigc++/signal.h>
#include <string>
#include <vector>

namespace shelly::ui {

  // A row of mutually exclusive options, for short lists (DS-20): Top / Bottom / Left /
  // Right, Off / On / Smart.
  class Segmented : public Gtk::Box {
  public:
    Segmented();

    void add_option(const std::string& id, const Glib::ustring& label);

    // Selects without emitting signal_changed(): a value set from code is not a user edit.
    void set_selected(const std::string& id);
    [[nodiscard]] std::string selected() const;

    // Emitted when the user picks another option.
    [[nodiscard]] sigc::signal<void(const std::string&)>& signal_changed() { return signal_changed_; }

  private:
    struct Option {
      std::string id;
      Gtk::ToggleButton* button;
    };

    std::vector<Option> options_;
    bool updating_ = false;
    sigc::signal<void(const std::string&)> signal_changed_;
  };

} // namespace shelly::ui
