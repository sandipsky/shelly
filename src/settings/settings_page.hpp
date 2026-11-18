#pragma once

#include "settings/context.hpp"
#include "ui/components/scroll_area.hpp"

#include <gtkmm/box.h>
#include <map>
#include <sigc++/connection.h>
#include <string>
#include <string_view>

namespace shelly::settings {

  class SettingRow;
  class WidgetEditor;

  // One page of the Settings window (SET-04): a title, then the page's settings as
  // titled groups (cards) of rows, in the order the schema declares them. Bar > Widgets
  // is the widget editor. A widget's sub-page has a back button and a breadcrumb
  // instead of the title (SET-34).
  //
  // Everything comes from the schema (CFG-02): a setting appears once its feature is
  // built. A page with nothing built yet says so.
  class SettingsPage : public Gtk::Box {
  public:
    SettingsPage(Context& context, Location location);
    ~SettingsPage() override;

    [[nodiscard]] const Location& location() const { return location_; }

    // Scrolls `key`'s row into view and highlights it briefly (SET-23). A row hidden by
    // its condition points at the setting that controls it instead. False when the key
    // has no row on this page.
    bool reveal(const std::string& key);

    // The row, editor or picker that shows `key` on this page; nullptr when none does.
    [[nodiscard]] Gtk::Widget* row_for(std::string_view key) const;

  private:
    void build_header();
    void build_groups();
    void highlight(Gtk::Widget& row);
    void stop_highlight();

    Context& context_;
    Location location_;
    ui::ScrollArea scroll_;
    Gtk::Box* content_ = nullptr; // Managed, inside the clamp inside scroll_.
    std::map<std::string, SettingRow*, std::less<>> rows_;
    WidgetEditor* editor_ = nullptr;
    Gtk::Widget* location_picker_ = nullptr; // On the Weather sub-page: edits location.*.
    // Bespoke editors inside a group, by the key they edit (the launcher's icon, the
    // session actions, the monitors of toasts and the OSD, the notification filters).
    std::map<std::string, Gtk::Widget*, std::less<>> custom_rows_;

    Gtk::Widget* highlighted_ = nullptr;
    sigc::connection highlighted_destroyed_;
    sigc::connection highlight_timer_;
    guint reveal_tick_ = 0;
  };

} // namespace shelly::settings
