#pragma once

#include "core/glyphs.hpp"
#include "ui/components/button.hpp"
#include "ui/components/icon_button.hpp"

#include <gtkmm/box.h>
#include <gtkmm/label.h>
#include <optional>
#include <sigc++/signal.h>

namespace shelly::ui {

  // The body of a notification toast (DS-20, NOT-04): a glyph, a title, an optional
  // body, optional action buttons, and a dismiss button.
  //
  // Only the look. Where toasts stack, how long they stay and what they contain belong
  // to the notification feature (M5).
  class Toast : public Gtk::Box {
  public:
    explicit Toast(
        const Glib::ustring& title, const Glib::ustring& body = {}, std::optional<glyphs::Glyph> icon = std::nullopt
    );

    void set_title(const Glib::ustring& title);
    void set_body(const Glib::ustring& body);

    // Critical notifications keep a distinct treatment (NOT-04).
    void set_critical(bool critical);

    // Adds a button under the body and returns it, so the caller can connect to it.
    Button& add_action(const Glib::ustring& label);

    // Emitted when the user presses the dismiss button.
    [[nodiscard]] sigc::signal<void()>& signal_dismissed() { return signal_dismissed_; }

  private:
    Gtk::Box text_;
    Gtk::Label title_;
    Gtk::Label body_;
    Gtk::Box actions_;
    IconButton dismiss_;
    sigc::signal<void()> signal_dismissed_;
  };

} // namespace shelly::ui
