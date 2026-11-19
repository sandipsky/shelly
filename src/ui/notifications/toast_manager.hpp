#pragma once

#include "compositor/backend.hpp"
#include "core/config/store.hpp"
#include "core/toast_stack.hpp"
#include "services/notification_service.hpp"

#include <gdkmm/monitor.h>
#include <map>
#include <memory>
#include <sigc++/connection.h>
#include <string>
#include <vector>

namespace shelly::ui {

  class Toast;

  // Notification toasts (NOT-02, NOT-04, MON-04; docs/parity/notifications.md, "Toasts"):
  // a layer surface per output that shows them, with the namespace "shelly-toast"
  // (ARCH-25), anchored to the edges `position` names, on the `layer` the settings ask
  // for. Where each toast sits comes from the stack model (core/toast_stack.hpp).
  //
  //   - Without follow_focused_output, every output `monitors` selects shows the same
  //     stack; with it, each toast stays on the output that had focus when it arrived.
  //   - Hovering a toast pauses its time; the stack does not move while the pointer is on
  //     it. Left click runs the default action, right click or the close button dismisses.
  //   - The surface is click-through outside the toasts (input region).
  //   - Surfaces exist only while there are toasts.
  class ToastManager {
  public:
    ToastManager(config::Store& config, compositor::Backend& compositor, services::NotificationService& notifications);
    ~ToastManager();
    ToastManager(const ToastManager&) = delete;
    ToastManager& operator=(const ToastManager&) = delete;

    // LOCK-24: while the session is locked no toast is visible. Notifications still arrive
    // and their time runs; the surfaces go, and come back with what is still live.
    void set_suppressed(bool suppressed);

  private:
    class ToastWindow;
    struct Card;

    // The settings the toasts follow (docs/parity/notifications.md, Settings).
    struct Options {
      std::string position = "top_right";
      bool overlay = false;
      double scale = 1.0;
      int width = 360;
      int offset_x = 20;
      int offset_y = 8;
      bool follow_focused = false;
      std::vector<std::string> monitors;
      bool newest_on_edge = false;
      bool collapse = true;
      int max_visible = 0;
      bool show_app_name = true;
      bool show_actions = true;
      bool show_progress = true;

      [[nodiscard]] bool from_bottom() const { return position.starts_with("bottom_"); }
      [[nodiscard]] int card_width() const;
      [[nodiscard]] int gap() const;
    };

    void read_options();
    void apply_style();
    void schedule_rebuild();
    void rebuild();
    void schedule_drop();

    void on_event(const services::NotificationService::Notification& notification, notifications::Event event);
    void on_state();
    void add(const services::NotificationService::Notification& notification);
    void update(const services::NotificationService::Notification& notification);
    void remove(std::uint32_t id, bool animate);

    [[nodiscard]] std::string stack_for_new() const;
    ToastWindow& window_for(const Glib::RefPtr<Gdk::Monitor>& monitor);
    [[nodiscard]] std::vector<ToastWindow*> windows_of(const std::string& stack);
    void ensure_windows(const std::string& stack);
    Toast* build_view(Card& card, ToastWindow& window);
    void fill(Toast& toast, const Card& card);
    [[nodiscard]] int measure(Card& card);
    void apply(const notifications::ToastStack::Changes& changes);
    void layout();
    void sync_stack_room(const std::string& stack);
    // A surface's height changed: the room of every stack follows.
    void sync_room();
    void drop_idle_windows();

    void hover(std::uint32_t id, bool entered);
    void open_reply(std::uint32_t id);

    // The time strip: fraction of the time left.
    [[nodiscard]] std::optional<double> progress_of(const Card& card) const;
    [[nodiscard]] std::optional<double> progress_of_id(std::uint32_t id) const;
    // Whether this toast's time is running, so its strip has to be redrawn.
    [[nodiscard]] bool counting(std::uint32_t id) const;
    friend class ToastWindow;

    config::Store& config_;
    compositor::Backend& compositor_;
    services::NotificationService& notifications_;
    Options options_;

    std::map<std::uint32_t, std::unique_ptr<Card>> cards_;
    std::map<std::string, notifications::ToastStack> stacks_;     // "" or an output's connector.
    std::map<std::string, int> stack_hovers_;                     // Hovered cards per stack.
    std::map<std::string, std::unique_ptr<ToastWindow>> windows_; // By connector.

    bool suppressed_ = false;
    sigc::connection rebuild_idle_;
    sigc::connection drop_idle_;
    std::vector<sigc::connection> connections_;
  };

} // namespace shelly::ui
