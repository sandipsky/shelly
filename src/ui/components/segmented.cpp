#include "ui/components/segmented.hpp"

namespace shelly::ui {

  Segmented::Segmented() : Gtk::Box(Gtk::Orientation::HORIZONTAL, 0) {
    add_css_class("shelly-segmented");
    set_halign(Gtk::Align::END);
    set_valign(Gtk::Align::CENTER);
    set_homogeneous(true);
  }

  void Segmented::add_option(const std::string& id, const Glib::ustring& label) {
    auto* button = Gtk::make_managed<Gtk::ToggleButton>(label);
    button->add_css_class("shelly-segment");
    if (!options_.empty()) {
      button->set_group(*options_.front().button);
    }
    button->signal_toggled().connect([this, button, id] {
      if (button->get_active() && !updating_) {
        signal_changed_.emit(id);
      }
    });
    append(*button);
    options_.push_back(Option{id, button});

    if (options_.size() == 1) {
      // A group always has one option selected.
      updating_ = true;
      button->set_active(true);
      updating_ = false;
    }
  }

  void Segmented::set_selected(const std::string& id) {
    for (const Option& option : options_) {
      if (option.id == id) {
        updating_ = true;
        option.button->set_active(true);
        updating_ = false;
        return;
      }
    }
  }

  std::string Segmented::selected() const {
    for (const Option& option : options_) {
      if (option.button->get_active()) {
        return option.id;
      }
    }
    return {};
  }

} // namespace shelly::ui
