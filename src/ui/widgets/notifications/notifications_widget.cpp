#include "ui/widgets/notifications/notifications_widget.hpp"

#include "ui/widgets/notifications/notification_panel.hpp"

#include <format>

namespace shelly::ui::bar {

  namespace {

    constexpr const char* kPanelId = "notifications";

  } // namespace

  NotificationsWidget::NotificationsWidget(const Context& context)
      : BarWidget(context, "notifications"), notifications_(context.services.notifications),
        icon_(glyphs::glyph("bell"), IconSize::Inherit) {
    add_css_class("shelly-notifications");
    icon_.set_halign(Gtk::Align::CENTER);
    overlay_.set_child(icon_);
    // The unread dot at the glyph's top right (NTW-01).
    dot_.add_css_class("shelly-notification-dot");
    dot_.set_halign(Gtk::Align::END);
    dot_.set_valign(Gtk::Align::START);
    dot_.set_can_target(false);
    overlay_.add_overlay(dot_);
    append(overlay_);

    watch("widget.notifications.hide_when_no_unread", [this] { refresh(); });
    keep(notifications_.signal_state().connect([this] { refresh(); }));
    keep(notifications_.signal_history_changed().connect([this] { refresh(); }));
    // The widget stays while its own panel is open, though opening it reads everything.
    keep(services().panels.signal_changed().connect([this] { refresh(); }));
    refresh();
  }

  void NotificationsWidget::refresh() {
    const bool dnd = notifications_.dnd();
    const int unread = notifications_.manager().unread_count();
    icon_.set_glyph(dnd ? glyphs::glyph("bell-off") : glyphs::glyph("bell"));
    dot_.set_visible(unread > 0 && !dnd);

    const bool hide = settings().get_bool("widget.notifications.hide_when_no_unread");
    set_available(!hide || unread > 0 || panel_open(kPanelId));

    // WGT-04 (docs/parity/notifications.md, point 12).
    std::string count;
    if (unread == 0) {
      count = "No new notifications";
    } else if (unread == 1) {
      count = "1 new notification";
    } else {
      count = std::format("{} new notifications", unread);
    }
    set_widget_tooltip(dnd ? std::format("Do Not Disturb\n{}", count) : count);
  }

  void NotificationsWidget::primary_click() {
    services::NotificationService& notifications = notifications_;
    config::Store& config = services().config;
    toggle_panel(kPanelId, [&notifications, &config] {
      return Gtk::make_managed<NotificationPanel>(notifications, config);
    });
  }

  // As the reference's notification-dnd-toggle, without an IPC command (SCOPE-01).
  void NotificationsWidget::secondary_click() { notifications_.set_dnd(!notifications_.dnd()); }

} // namespace shelly::ui::bar
