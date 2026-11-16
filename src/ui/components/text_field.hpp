#pragma once

#include "core/glyphs.hpp"

#include <gtkmm/box.h>
#include <gtkmm/text.h>
#include <optional>
#include <sigc++/signal.h>

namespace shelly::ui {

  // A single-line text input with an optional leading glyph (DS-20).
  class TextField : public Gtk::Box {
  public:
    explicit TextField(std::optional<glyphs::Glyph> leading_icon = std::nullopt);

    // Does not emit signal_committed().
    void set_text(const Glib::ustring& text);
    [[nodiscard]] Glib::ustring text() const;
    void set_placeholder(const Glib::ustring& placeholder);

    // Emitted on every edit: for search fields and filters.
    [[nodiscard]] sigc::signal<void(const Glib::ustring&)>& signal_changed() { return signal_changed_; }

    // Emitted on Enter and when focus leaves, if the text changed since the last
    // commit: for settings (SET-10).
    [[nodiscard]] sigc::signal<void(const Glib::ustring&)>& signal_committed() { return signal_committed_; }

    [[nodiscard]] Gtk::Text& entry() { return entry_; }

  private:
    void commit();

    Gtk::Text entry_;
    Glib::ustring committed_;
    bool updating_ = false;
    sigc::signal<void(const Glib::ustring&)> signal_changed_;
    sigc::signal<void(const Glib::ustring&)> signal_committed_;
  };

} // namespace shelly::ui
