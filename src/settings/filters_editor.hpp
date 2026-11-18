#pragma once

#include "settings/context.hpp"
#include "ui/components/button.hpp"
#include "ui/components/reorderable_list.hpp"
#include "ui/components/row.hpp"

#include <gtkmm/box.h>
#include <gtkmm/label.h>
#include <map>
#include <optional>
#include <sigc++/connection.h>
#include <string>
#include <string_view>
#include <vector>

namespace shelly::settings {

  // The notification filters (NOT-07; docs/parity/notifications.md, point 26), inside the
  // Filtering card: the [notification.filter.<name>] tables as a reorderable list in the
  // order they are tried (notification.filter_order, then the rest by name). Each row
  // shows a summary ("Slack · toast, history"), an enable switch, an edit button that
  // opens the filter's fields below it, and a delete button. "Add filter" makes a new one
  // at the end and opens it.
  //
  // Follows the store live (CFG-06); an open form stays open across changes, and text
  // being typed is kept until it is committed.
  class FiltersEditor : public Gtk::Box {
  public:
    explicit FiltersEditor(Context& context);
    ~FiltersEditor() override;
    FiltersEditor(const FiltersEditor&) = delete;
    FiltersEditor& operator=(const FiltersEditor&) = delete;

  private:
    class FilterRow;

    // What gets the keyboard once the list has been rebuilt (NFR-06).
    struct PendingFocus {
      enum class Target { Row, Form, Add };
      Target target = Target::Add;
      std::string name;
    };

    void schedule_refresh();
    void refresh();
    void rebuild(const std::vector<std::string>& order);
    void commit_order();
    void add_filter();
    void remove_filter(const std::string& name);
    void toggle_form(const std::string& name);
    // Writes one field of a filter; nothing removes it. False when refused, or when the
    // filter is gone: a write would bring it back.
    bool write_field(const std::string& name, std::string_view field, std::optional<config::Value> value);

    [[nodiscard]] bool has_member(const std::string& name) const;
    // Names in the order they are tried: filter_order first, then the rest by name.
    [[nodiscard]] std::vector<std::string> effective_order() const;

    Context& context_;
    ui::Row header_;
    Gtk::Box body_;
    ui::ReorderableList list_;
    Gtk::Label empty_;
    ui::Button add_;
    std::map<std::string, FilterRow*> rows_; // Managed, inside list_.
    std::string open_;                       // The filter whose fields are shown; empty for none.
    std::optional<PendingFocus> pending_focus_;
    bool updating_ = false;
    std::vector<sigc::connection> connections_;
    sigc::connection refresh_idle_;
    sigc::connection commit_idle_;
  };

} // namespace shelly::settings
