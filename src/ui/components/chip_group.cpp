#include "ui/components/chip_group.hpp"

#include "core/tokens.hpp"

#include <algorithm>

namespace shelly::ui {

  ChipGroup::ChipGroup() {
    add_css_class("shelly-chip-group");
    set_selection_mode(Gtk::SelectionMode::NONE);
    set_homogeneous(true); // Equal chips line up in tidy rows.
    set_row_spacing(tokens::space_2);
    set_column_spacing(tokens::space_2);
    set_max_children_per_line(32);
    set_valign(Gtk::Align::START);
    // The chips themselves take the keyboard; the flow box's own children do not.
    set_focusable(false);
  }

  ChipGroup::~ChipGroup() {
    for (sigc::connection& connection : connections_) {
      connection.disconnect();
    }
  }

  void ChipGroup::measure_vfunc(
      Gtk::Orientation orientation, int for_size, int& minimum, int& natural, int& minimum_baseline,
      int& natural_baseline
  ) const {
    Gtk::FlowBox::measure_vfunc(orientation, for_size, minimum, natural, minimum_baseline, natural_baseline);
    if (orientation == Gtk::Orientation::HORIZONTAL) {
      natural = minimum;
    }
  }

  void ChipGroup::set_options(const std::vector<Option>& options) {
    for (sigc::connection& connection : connections_) {
      connection.disconnect();
    }
    connections_.clear();
    remove_all();
    entries_.clear();
    for (const Option& option : options) {
      auto* button = Gtk::make_managed<Gtk::ToggleButton>(option.label);
      button->add_css_class("shelly-chip-toggle");
      button->set_focus_on_click(false);
      gtk_accessible_update_property(
          GTK_ACCESSIBLE(button->gobj()), GTK_ACCESSIBLE_PROPERTY_LABEL, option.label.c_str(), -1
      );
      connections_.push_back(button->signal_toggled().connect([this] {
        if (!updating_) {
          signal_changed_.emit(selected());
        }
      }));
      append(*button);
      if (Gtk::Widget* child = button->get_parent(); child != nullptr) {
        child->set_focusable(false);
      }
      entries_.push_back(Entry{option.id, button});
    }
  }

  void ChipGroup::set_selected(const std::vector<std::string>& ids) {
    updating_ = true;
    for (const Entry& entry : entries_) {
      entry.button->set_active(std::ranges::find(ids, entry.id) != ids.end());
    }
    updating_ = false;
  }

  std::vector<std::string> ChipGroup::selected() const {
    std::vector<std::string> ids;
    for (const Entry& entry : entries_) {
      if (entry.button->get_active()) {
        ids.push_back(entry.id);
      }
    }
    return ids;
  }

} // namespace shelly::ui
