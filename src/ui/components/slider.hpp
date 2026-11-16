#pragma once

#include <functional>
#include <gtkmm/box.h>
#include <gtkmm/label.h>
#include <gtkmm/scale.h>
#include <sigc++/signal.h>
#include <string>

namespace shelly::ui {

  // A slider with its value shown beside it (DS-20). The value label uses tabular
  // figures and reserves the width of its widest text, so dragging never shifts the
  // layout (DS-04).
  class Slider : public Gtk::Box {
  public:
    using Formatter = std::function<std::string(double)>;

    Slider(double minimum, double maximum, double step);

    void set_value(double value);
    [[nodiscard]] double value() const;

    // How the value label reads. The default shows whole numbers.
    void set_formatter(Formatter formatter);
    // Convenience: the value times `scale`, rounded, followed by `unit` ("%", " px").
    void set_unit(const std::string& unit, double scale = 1.0);

    // Emitted while the user drags. Settings debounces this before writing (SET-10).
    [[nodiscard]] sigc::signal<void(double)>& signal_value_changed() { return signal_value_changed_; }

    [[nodiscard]] Gtk::Scale& scale() { return scale_; }

  private:
    void refresh_label();

    Gtk::Scale scale_;
    Gtk::Label value_label_;
    Formatter formatter_;
    double minimum_;
    double maximum_;
    bool updating_ = false;
    sigc::signal<void(double)> signal_value_changed_;
  };

} // namespace shelly::ui
