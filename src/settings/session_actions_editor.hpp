#pragma once

#include "settings/context.hpp"
#include "ui/components/icon_button.hpp"
#include "ui/components/reorderable_list.hpp"

#include <gtkmm/box.h>
#include <map>
#include <sigc++/connection.h>
#include <string>
#include <vector>

namespace shelly::settings {

  // SES-01 on the Session sub-page: the five actions as a reorderable list, each row with
  // a drag handle, its glyph and name, and an eye that hides it from the panel, like the
  // widget editor (SET-31 to SET-33). Writes widget.session.actions (the order) and
  // widget.session.hidden_actions.
  class SessionActionsEditor : public Gtk::Box {
  public:
    explicit SessionActionsEditor(Context& context);
    ~SessionActionsEditor() override;
    SessionActionsEditor(const SessionActionsEditor&) = delete;
    SessionActionsEditor& operator=(const SessionActionsEditor&) = delete;

  private:
    void rebuild();
    void refresh_eyes();
    void commit_order();

    Context& context_;
    ui::ReorderableList list_;
    std::map<std::string, ui::IconButton*> eyes_;
    std::map<std::string, Gtk::Widget*> bodies_;
    std::vector<sigc::connection> connections_;
    sigc::connection commit_idle_;
  };

} // namespace shelly::settings
