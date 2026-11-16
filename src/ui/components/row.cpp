#include "ui/components/row.hpp"

#include "core/tokens.hpp"

#include <gtkmm/tooltip.h>
#include <pangomm/layout.h>

namespace shelly::ui {

  Row::Row(const Glib::ustring& label, const Glib::ustring& description)
      : Gtk::Box(Gtk::Orientation::HORIZONTAL, tokens::space_4), text_(Gtk::Orientation::VERTICAL, 0) {
    add_css_class("shelly-row");

    text_.add_css_class("shelly-row-text");
    text_.set_hexpand(true);
    text_.set_valign(Gtk::Align::CENTER);

    label_.add_css_class("shelly-row-label");
    label_.set_xalign(0.0F);
    label_.set_ellipsize(Pango::EllipsizeMode::END);
    text_.append(label_);

    description_.add_css_class("shelly-row-description");
    description_.set_xalign(0.0F);
    // Up to two lines, then an ellipsis (SET-04, D37).
    description_.set_wrap(true);
    description_.set_wrap_mode(Pango::WrapMode::WORD_CHAR);
    description_.set_lines(2);
    description_.set_ellipsize(Pango::EllipsizeMode::END);
    // The full text as a tooltip, but only when the ellipsis actually hides some of it.
    description_.set_has_tooltip(true);
    description_.signal_query_tooltip().connect(
        [this](int, int, bool, const Glib::RefPtr<Gtk::Tooltip>& tooltip) {
          const Glib::RefPtr<Pango::Layout> layout = description_.get_layout();
          if (!layout || !layout->is_ellipsized()) {
            return false;
          }
          tooltip->set_text(description_.get_text());
          return true;
        },
        false
    );
    text_.append(description_);

    append(text_);

    set_label(label);
    set_description(description);
  }

  void Row::set_label(const Glib::ustring& label) { label_.set_text(label); }

  void Row::set_description(const Glib::ustring& description) {
    description_.set_text(description);
    description_.set_visible(!description.empty());
  }

  void Row::set_control(Gtk::Widget& control) {
    if (control_ != nullptr) {
      remove(*control_);
    }
    control_ = &control;
    control.set_valign(Gtk::Align::CENTER);
    append(control);
  }

  void Row::set_leading(Gtk::Widget& leading) {
    if (leading_ != nullptr) {
      remove(*leading_);
    }
    leading_ = &leading;
    leading.set_valign(Gtk::Align::CENTER);
    prepend(leading);
  }

} // namespace shelly::ui
