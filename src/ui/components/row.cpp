#include "ui/components/row.hpp"

#include "core/tokens.hpp"
#include "ui/components/accessible.hpp"

#include <gtk/gtk.h>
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
    text_.append(description_);

    append(text_);

    // One handler for the whole row. GTK asks the innermost widget that has a tooltip
    // and does not fall back to its parents, so the description cannot have its own.
    set_has_tooltip(true);
    signal_query_tooltip().connect(
        [this](int x, int y, bool keyboard, const Glib::RefPtr<Gtk::Tooltip>& tooltip) {
          // Over a description cut off by the ellipsis: the full text.
          if (!keyboard && description_.get_visible()) {
            const graphene_point_t in = GRAPHENE_POINT_INIT(static_cast<float>(x), static_cast<float>(y));
            graphene_point_t out;
            const Glib::RefPtr<Pango::Layout> layout = description_.get_layout();
            if (gtk_widget_compute_point(GTK_WIDGET(gobj()), GTK_WIDGET(description_.gobj()), &in, &out) != 0
                && description_.contains(out.x, out.y)
                && layout
                && layout->is_ellipsized()) {
              tooltip->set_text(description_.get_text());
              return true;
            }
          }
          if (note_.empty()) {
            return false;
          }
          tooltip->set_text(note_);
          return true;
        },
        false
    );

    set_label(label);
    set_description(description);
  }

  void Row::set_label(const Glib::ustring& label) { label_.set_text(label); }

  void Row::set_description(const Glib::ustring& description) {
    description_.set_text(description);
    description_.set_visible(!description.empty());
  }

  void Row::set_note(const Glib::ustring& note) {
    if (note == note_) {
      return;
    }
    note_ = note;
    trigger_tooltip_query();
  }

  void Row::set_control(Gtk::Widget& control) {
    if (control_ != nullptr) {
      remove(*control_);
    }
    control_ = &control;
    // NFR-06: a switch or slider has no text of its own; the row's label names it.
    set_labelled_by(control, label_, &description_);
    control.set_valign(Gtk::Align::CENTER);
    control.set_sensitive(!has_css_class("disabled"));
    append(control);
  }

  void Row::set_enabled(bool enabled) {
    if (enabled) {
      remove_css_class("disabled");
    } else {
      add_css_class("disabled");
    }
    if (control_ != nullptr) {
      control_->set_sensitive(enabled);
    }
    if (detail_ != nullptr) {
      detail_->set_sensitive(enabled);
    }
  }

  void Row::set_detail(Gtk::Widget& detail) {
    if (detail_ != nullptr) {
      text_.remove(*detail_);
    }
    detail_ = &detail;
    detail.set_halign(Gtk::Align::FILL);
    detail.set_margin_top(tokens::space_2);
    detail.set_sensitive(!has_css_class("disabled"));
    text_.append(detail);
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
