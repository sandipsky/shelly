#pragma once

#include "core/config/schema.hpp"
#include "settings/context.hpp"
#include "ui/components/card.hpp"
#include "ui/components/icon_button.hpp"
#include "ui/components/reorderable_list.hpp"

#include <array>
#include <gtkmm/box.h>
#include <map>
#include <sigc++/connection.h>
#include <string>
#include <string_view>
#include <vector>

namespace shelly::settings {

  // Bar > Widgets (SET-30 to SET-36): the seventeen widgets in three lists, Start, Center
  // and End, in their lanes and order.
  //
  //   - A row is: drag handle, the widget's glyph, its name, a gear when the widget has
  //     settings, and an eye (SET-31).
  //   - Rows are dragged within and between lists; Alt+Up/Down moves the focused row,
  //     Alt+Left/Right moves it to the neighbouring lane (SET-32).
  //   - The eye shows or hides the widget; a hidden widget's row stays, dimmed, with the
  //     eye-off glyph (SET-33). The gear opens the widget's sub-page (SET-34).
  //   - A widget that does not exist yet says so under its name (WGT-03).
  //   - Every change is written at once and the bar follows (SET-36). A move between
  //     lanes is one write of both lists (D13).
  class WidgetEditor : public Gtk::Box {
  public:
    explicit WidgetEditor(Context& context);
    ~WidgetEditor() override;

    // What a search result for an editor setting should point at: the widget's row for
    // widget.<id>.visible, the lane's card for bar.start, bar.center and bar.end.
    [[nodiscard]] Gtk::Widget* row_for(std::string_view key) const;

  private:
    struct LaneView {
      config::Lane lane;
      ui::Card* card;
      ui::ReorderableList* list;
    };

    struct RowView {
      Gtk::Widget* body; // Glyph and name: dimmed while the widget is hidden.
      ui::IconButton* gear;
      ui::IconButton* eye;
      Gtk::Label* hint; // WGT-03: why the widget shows nothing here; null for unbuilt widgets.
    };

    void rebuild();
    void rebuild_if_changed();
    Gtk::Widget& make_row(const config::WidgetInfo& widget);
    void refresh_visibility(const config::WidgetInfo& widget);
    void refresh_hints();
    void schedule_commit();
    void commit();
    void move_to_neighbor(std::size_t lane, const std::string& id, int direction);

    Context& context_;
    std::array<LaneView, 3> lanes_{};
    std::map<std::string, RowView, std::less<>> rows_;
    std::vector<sigc::connection> connections_;
    sigc::connection commit_idle_;
  };

} // namespace shelly::settings
