#include "ui/components/text_field.hpp"

#include "core/tokens.hpp"
#include "ui/components/icon.hpp"
#include "ui/components/tooltip.hpp"

#include <gtkmm/eventcontrollerfocus.h>

namespace shelly::ui {

  TextField::TextField(std::optional<glyphs::Glyph> leading_icon)
      : Gtk::Box(Gtk::Orientation::HORIZONTAL, tokens::space_2) {
    add_css_class("shelly-textfield");
    set_valign(Gtk::Align::CENTER);

    if (leading_icon) {
      append(*Gtk::make_managed<Icon>(*leading_icon, IconSize::Panel));
    }
    entry_.set_hexpand(true);
    entry_.set_valign(Gtk::Align::CENTER);
    append(entry_);

    connections_.push_back(entry_.signal_changed().connect([this] {
      if (!updating_) {
        set_error({});
        signal_changed_.emit(entry_.get_text());
      }
    }));
    connections_.push_back(entry_.signal_activate().connect([this] { commit(); }));

    const auto focus = Gtk::EventControllerFocus::create();
    connections_.push_back(focus->signal_leave().connect([this] { commit(); }));
    entry_.add_controller(focus);
  }

  TextField::~TextField() {
    for (sigc::connection& connection : connections_) {
      connection.disconnect();
    }
  }

  void TextField::set_text(const Glib::ustring& text) {
    updating_ = true;
    entry_.set_text(text);
    updating_ = false;
    committed_ = text;
  }

  Glib::ustring TextField::text() const { return entry_.get_text(); }

  void TextField::set_placeholder(const Glib::ustring& placeholder) { entry_.set_placeholder_text(placeholder); }

  void TextField::add_trailing(Gtk::Widget& control) {
    control.set_valign(Gtk::Align::CENTER);
    control.set_focus_on_click(false);
    append(control);
    add_css_class("trailing");
  }

  void TextField::set_error(const Glib::ustring& message) {
    if (message.empty()) {
      remove_css_class("error");
      clear_tooltip(*this);
      return;
    }
    add_css_class("error");
    set_tooltip(*this, message);
  }

  void TextField::commit() {
    const Glib::ustring current = entry_.get_text();
    if (current == committed_) {
      return;
    }
    committed_ = current;
    signal_committed_.emit(current);
  }

} // namespace shelly::ui
