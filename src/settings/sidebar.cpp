#include "settings/sidebar.hpp"

#include "core/config/search.hpp"
#include "core/glyphs.hpp"
#include "core/tokens.hpp"
#include "settings/pages.hpp"
#include "ui/components/icon.hpp"

#include <gtkmm/eventcontrollerkey.h>
#include <gtkmm/label.h>
#include <gtkmm/listboxrow.h>

namespace shelly::settings {

  namespace {

    bool is_key(guint keyval, guint key, guint keypad_key) { return keyval == key || keyval == keypad_key; }

  } // namespace

  Sidebar::Sidebar()
      : Gtk::Box(Gtk::Orientation::VERTICAL, tokens::space_3), search_(glyphs::glyph("search")),
        no_results_(glyphs::glyph("search-off"), "No results", "Try another word, or part of one."),
        candidates_(config::searchable_settings()) {
    add_css_class("shelly-settings-sidebar");
    set_size_request(tokens::settings_sidebar_width, -1);
    // The search field expands within the sidebar; that must not widen the sidebar itself.
    set_hexpand(false);

    // SET-20: always visible at the top.
    search_.set_placeholder("Search settings");
    search_.add_css_class("shelly-settings-search");
    search_.signal_changed().connect([this](const Glib::ustring& text) { search(text); });
    search_.entry().signal_activate().connect([this] { choose(0); });
    const auto search_keys = Gtk::EventControllerKey::create();
    search_keys->signal_key_pressed().connect(
        [this](guint keyval, guint, Gdk::ModifierType) {
          if (keyval == GDK_KEY_Escape && !search_.text().empty()) {
            clear_search();
            return true;
          }
          if (is_key(keyval, GDK_KEY_Down, GDK_KEY_KP_Down) && !shown_.empty()) {
            if (Gtk::ListBoxRow* row = results_.get_row_at_index(0)) {
              row->grab_focus();
            }
            return true;
          }
          return false;
        },
        false
    );
    search_.entry().add_controller(search_keys);
    append(search_);

    build_navigation();
    append(navigation_);

    results_.add_css_class("shelly-settings-results");
    results_.set_selection_mode(Gtk::SelectionMode::NONE);
    results_.set_activate_on_single_click(true);
    results_.signal_row_activated().connect([this](Gtk::ListBoxRow* row) {
      choose(static_cast<std::size_t>(row->get_index()));
    });
    const auto result_keys = Gtk::EventControllerKey::create();
    result_keys->signal_key_pressed().connect(
        [this](guint keyval, guint, Gdk::ModifierType) {
          if (keyval == GDK_KEY_Escape) {
            clear_search();
            return true;
          }
          // Up from the first result goes back to the field.
          if (is_key(keyval, GDK_KEY_Up, GDK_KEY_KP_Up)) {
            Gtk::ListBoxRow* first = results_.get_row_at_index(0);
            if (first != nullptr && first->has_focus()) {
              search_.entry().grab_focus();
              return true;
            }
          }
          return false;
        },
        false
    );
    results_.add_controller(result_keys);
    results_scroll_.set_child(results_);
    results_scroll_.set_vexpand(true);
    results_scroll_.set_visible(false);
    append(results_scroll_);

    no_results_.set_visible(false);
    append(no_results_);
  }

  void Sidebar::build_navigation() {
    navigation_.add_css_class("shelly-settings-navigation");
    // BROWSE: one page is always selected, and the arrow keys open the next one.
    navigation_.set_selection_mode(Gtk::SelectionMode::BROWSE);
    for (const config::Page page : config::kPages) {
      auto* row = Gtk::make_managed<Gtk::Box>(Gtk::Orientation::HORIZONTAL, tokens::space_3);
      row->append(*Gtk::make_managed<ui::Icon>(page_glyph(page), ui::IconSize::Panel));
      auto* label = Gtk::make_managed<Gtk::Label>(std::string{config::page_title(page)});
      label->set_xalign(0.0F);
      label->set_ellipsize(Pango::EllipsizeMode::END);
      row->append(*label);
      navigation_.append(*row);
    }
    navigation_.signal_row_selected().connect([this](Gtk::ListBoxRow* row) {
      if (row != nullptr && !updating_) {
        signal_page_selected_.emit(config::kPages.at(static_cast<std::size_t>(row->get_index())));
      }
    });
  }

  void Sidebar::select_page(config::Page page) {
    for (std::size_t index = 0; index < config::kPages.size(); ++index) {
      if (config::kPages[index] == page) {
        updating_ = true;
        navigation_.select_row(*navigation_.get_row_at_index(static_cast<int>(index)));
        updating_ = false;
        return;
      }
    }
  }

  void Sidebar::focus_search() {
    search_.entry().grab_focus();
    search_.entry().select_region(0, -1);
  }

  void Sidebar::focus_navigation() {
    if (Gtk::ListBoxRow* row = navigation_.get_selected_row()) {
      row->grab_focus();
    }
  }

  void Sidebar::search(const Glib::ustring& query) {
    shown_ = config::search_settings(query.raw(), candidates_);
    const bool searching = !query.empty() && query.find_first_not_of(" \t") != Glib::ustring::npos;

    results_.remove_all();
    for (const config::Setting* setting : shown_) {
      // SET-22: the setting's label and where it lives.
      auto* row = Gtk::make_managed<Gtk::Box>(Gtk::Orientation::VERTICAL, 0);
      auto* label = Gtk::make_managed<Gtk::Label>(setting->label);
      label->set_xalign(0.0F);
      label->set_ellipsize(Pango::EllipsizeMode::END);
      row->append(*label);
      auto* location = Gtk::make_managed<Gtk::Label>(setting->location());
      location->add_css_class("shelly-settings-result-location");
      location->set_xalign(0.0F);
      location->set_ellipsize(Pango::EllipsizeMode::END);
      row->append(*location);
      results_.append(*row);
    }

    navigation_.set_visible(!searching);
    results_scroll_.set_visible(searching && !shown_.empty());
    no_results_.set_visible(searching && shown_.empty());
  }

  void Sidebar::choose(std::size_t index) {
    if (index < shown_.size()) {
      signal_result_chosen_.emit(*shown_[index]);
    }
  }

  void Sidebar::clear_search() {
    search_.set_text("");
    search("");
    search_.entry().grab_focus();
  }

} // namespace shelly::settings
