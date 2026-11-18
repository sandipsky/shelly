#pragma once

#include "core/config/store.hpp"
#include "services/session_service.hpp"
#include "ui/components/panel.hpp"

#include <functional>
#include <gtkmm/box.h>
#include <gtkmm/button.h>
#include <sigc++/connection.h>
#include <vector>

namespace shelly::ui {

  // The session panel (SES-01 to SES-07; docs/parity/session.md, "Session panel").
  //
  //   - The actions of widget.session.actions, without the hidden ones, in that order.
  //   - Grid: square tiles, glyph above label, in one row or in rows of three. List: one
  //     row per action, glyph then label (SES-05).
  //   - Nothing is selected on opening. The arrow keys select (the first press of Right
  //     or Down the first action, of Left or Up the last) and move without wrapping;
  //     Enter or Space runs the selected action; Escape closes (SES-07). Actions that
  //     cannot run are skipped and say why in their tooltip.
  //   - Running an action closes the panel first, then acts, once (SES-06).
  //
  // Settings apply while it is open (CFG-06).
  class SessionPanel : public Panel {
  public:
    SessionPanel(config::Store& config, services::SessionService& session, std::function<void()> close);
    ~SessionPanel() override;
    SessionPanel(const SessionPanel&) = delete;
    SessionPanel& operator=(const SessionPanel&) = delete;

  private:
    struct Entry {
      services::SessionAction action;
      Gtk::Button* button;
    };

    void rebuild();
    void refresh_availability();
    void move(int dx, int dy);
    void select(int index);
    void activate(services::SessionAction action);

    config::Store& config_;
    services::SessionService& session_;
    std::function<void()> close_;
    Gtk::Box body_;
    std::vector<Entry> entries_;
    int columns_ = 1;
    bool grid_ = true;
    int selected_ = -1;
    bool done_ = false;
    std::vector<sigc::connection> connections_;
  };

} // namespace shelly::ui
