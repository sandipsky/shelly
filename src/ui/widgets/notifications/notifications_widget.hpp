#pragma once

#include "ui/bar/bar_widget.hpp"
#include "ui/components/icon.hpp"

#include <gtkmm/box.h>
#include <gtkmm/overlay.h>

namespace shelly::ui::bar {

  // The Notifications widget (NTW-01, NTW-02; docs/parity/notifications.md, "Bar widget"):
  // a bell, bell-off while Do Not Disturb is on, with a dot while something is unread.
  //
  //   left click    the notification history near the widget (NTW-02)
  //   right click   Do Not Disturb on or off, as the reference's
  //
  // hide_when_no_unread hides it while nothing is new, except while its panel is open.
  class NotificationsWidget final : public BarWidget {
  public:
    explicit NotificationsWidget(const Context& context);

    void primary_click() override;
    void secondary_click() override;

  private:
    void refresh();

    services::NotificationService& notifications_;
    Gtk::Overlay overlay_;
    Icon icon_;
    Gtk::Box dot_;
  };

} // namespace shelly::ui::bar
