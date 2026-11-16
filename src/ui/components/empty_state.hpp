#pragma once

#include "core/glyphs.hpp"

#include <gtkmm/box.h>
#include <gtkmm/label.h>

namespace shelly::ui {

  // What a list or panel shows when it has nothing to show (DS-20): a large quiet
  // glyph, a short title, and optionally one sentence saying what to do about it.
  class EmptyState : public Gtk::Box {
  public:
    EmptyState(glyphs::Glyph glyph, const Glib::ustring& title, const Glib::ustring& description = {});

    void set_title(const Glib::ustring& title);
    void set_description(const Glib::ustring& description);

  private:
    Gtk::Label title_;
    Gtk::Label description_;
  };

} // namespace shelly::ui
