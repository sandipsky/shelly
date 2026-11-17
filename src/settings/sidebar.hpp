#pragma once

#include "core/config/schema.hpp"
#include "ui/components/empty_state.hpp"
#include "ui/components/scroll_area.hpp"
#include "ui/components/text_field.hpp"

#include <gtkmm/box.h>
#include <gtkmm/listbox.h>
#include <sigc++/signal.h>
#include <vector>

namespace shelly::settings {

  // The left side of the Settings window (SET-02): the search field, always at the top
  // (SET-20), and under it either the nine pages (SET-03) or, while there is a query,
  // the settings that match it (SET-22), or an empty state when none do (SET-24).
  //
  // Keyboard (SET-13): arrow keys move through the pages and open them; Down in the
  // search field moves into the results, Enter opens the first one, Escape clears the
  // query and brings the pages back (SET-24).
  class Sidebar : public Gtk::Box {
  public:
    Sidebar();

    // Marks the page as the current one without emitting signal_page_selected().
    void select_page(config::Page page);

    // Ctrl+F (SET-20): focus the search field with its text selected.
    void focus_search();

    // Puts keyboard focus on the current page's entry.
    void focus_navigation();

    // The user picked a page.
    [[nodiscard]] sigc::signal<void(config::Page)>& signal_page_selected() { return signal_page_selected_; }

    // The user chose a search result (SET-23).
    [[nodiscard]] sigc::signal<void(const config::Setting&)>& signal_result_chosen() { return signal_result_chosen_; }

  private:
    void build_navigation();
    void search(const Glib::ustring& query);
    void choose(std::size_t index);
    void clear_search();

    ui::TextField search_;
    Gtk::ListBox navigation_;
    ui::ScrollArea results_scroll_;
    Gtk::ListBox results_;
    ui::EmptyState no_results_;

    std::vector<const config::Setting*> candidates_; // Every built setting (SET-21, SET-25).
    std::vector<const config::Setting*> shown_;      // The current results, in list order.
    bool updating_ = false;

    sigc::signal<void(config::Page)> signal_page_selected_;
    sigc::signal<void(const config::Setting&)> signal_result_chosen_;
  };

} // namespace shelly::settings
