#pragma once

#include <gtkmm/flowbox.h>
#include <gtkmm/togglebutton.h>
#include <sigc++/signal.h>
#include <string>
#include <vector>

namespace shelly::ui {

  // A set of toggle chips, any number on (DS-20): the wallpaper's effect pool, in the
  // Settings page and in the wallpaper popup alike (WALL-02, WPW-02). The chips wrap onto
  // as many lines as they need. Tab reaches each chip; Space or Enter toggles it.
  class ChipGroup : public Gtk::FlowBox {
  public:
    struct Option {
      std::string id;
      std::string label;
    };

    ChipGroup();
    ~ChipGroup() override;
    ChipGroup(const ChipGroup&) = delete;
    ChipGroup& operator=(const ChipGroup&) = delete;

    void set_options(const std::vector<Option>& options);
    // The ids that are on, in the options' order. Does not emit signal_changed().
    void set_selected(const std::vector<std::string>& ids);
    [[nodiscard]] std::vector<std::string> selected() const;

    // Emitted when the user turns a chip on or off, with the ids now on.
    [[nodiscard]] sigc::signal<void(const std::vector<std::string>&)>& signal_changed() { return signal_changed_; }

  protected:
    // As wide as its widest chip asks for: the group wraps to the width it is given rather
    // than widening a popup to fit every chip on one line.
    void measure_vfunc(
        Gtk::Orientation orientation, int for_size, int& minimum, int& natural, int& minimum_baseline,
        int& natural_baseline
    ) const override;

  private:
    struct Entry {
      std::string id;
      Gtk::ToggleButton* button = nullptr; // Managed, a child of this box.
    };

    std::vector<Entry> entries_;
    bool updating_ = false;
    std::vector<sigc::connection> connections_;
    sigc::signal<void(const std::vector<std::string>&)> signal_changed_;
  };

} // namespace shelly::ui
