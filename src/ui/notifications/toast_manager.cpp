#include "ui/notifications/toast_manager.hpp"

#include "core/log.hpp"
#include "core/tokens.hpp"
#include "ui/components/stylesheet.hpp"
#include "ui/components/toast.hpp"
#include "ui/notifications/notification_ui.hpp"

#include <algorithm>
#include <cairo.h>
#include <cmath>
#include <format>
#include <gdkmm/display.h>
#include <gdkmm/surface.h>
#include <glibmm/main.h>
#include <gtk4-layer-shell.h>
#include <gtkmm/eventcontrollermotion.h>
#include <gtkmm/fixed.h>
#include <gtkmm/gestureclick.h>
#include <gtkmm/settings.h>
#include <gtkmm/window.h>

namespace shelly::ui {

  namespace {

    using notifications::Event;
    using notifications::Notification;
    using notifications::ToastStack;

    constexpr log::Domain kLog{"toasts"};

    // ARCH-25: compositor rules (blur, animations) are written against this.
    constexpr const char* kNamespace = "shelly-toast";
    // Room around the stack for the toasts' shadow (DESIGN.md: 0 8px 24px), as panels.
    constexpr int kShadowBleed = tokens::space_8;
    // A toast is cut off at this height (× scale), as the reference's.
    constexpr int kMaxCardHeight = 320;

    bool animations_enabled() {
      const Glib::RefPtr<Gtk::Settings> settings = Gtk::Settings::get_default();
      return !settings || settings->property_gtk_enable_animations().get_value();
    }

    // The design's one curve, cubic-bezier(0.2, 0, 0, 1) (--shelly-motion-ease).
    double ease(double t) {
      const auto [x1, y1, x2, y2] = tokens::motion_ease;
      const auto bezier = [](double p1, double p2, double s) {
        const double u = 1.0 - s;
        return 3.0 * u * u * s * p1 + 3.0 * u * s * s * p2 + s * s * s;
      };
      double low = 0.0;
      double high = 1.0;
      for (int i = 0; i < 24; ++i) {
        const double mid = (low + high) / 2.0;
        (bezier(x1, x2, mid) < t ? low : high) = mid;
      }
      return bezier(y1, y2, (low + high) / 2.0);
    }

    const char* slide_class(const std::string& position) {
      if (position.ends_with("_left")) {
        return "from-left";
      }
      if (position == "top_center") {
        return "from-top";
      }
      if (position == "bottom_center") {
        return "from-bottom";
      }
      return "from-right";
    }

    Toast::Urgency toast_urgency(notifications::Urgency urgency) {
      switch (urgency) {
      case notifications::Urgency::Low:
        return Toast::Urgency::Low;
      case notifications::Urgency::Critical:
        return Toast::Urgency::Critical;
      case notifications::Urgency::Normal:
        break;
      }
      return Toast::Urgency::Normal;
    }

    std::int64_t now_ms() { return services::NotificationService::now_ms(); }

  } // namespace

  int ToastManager::Options::card_width() const { return static_cast<int>(std::lround(width * scale)); }

  int ToastManager::Options::gap() const { return static_cast<int>(std::lround(tokens::space_2 * scale)); }

  // ---- One output's surface ---------------------------------------------------------------------

  class ToastManager::ToastWindow : public Gtk::Window {
  public:
    ToastWindow(ToastManager& owner, const Glib::RefPtr<Gdk::Monitor>& monitor, const Options& options)
        : owner_(owner), monitor_(monitor), from_bottom_(options.from_bottom()), card_width_(options.card_width()) {
      add_css_class(kRootClass);
      add_css_class("shelly-toast-surface");
      add_css_class(slide_class(options.position));
      set_decorated(false);
      set_title("Shelly notifications");

      GtkWindow* window = gobj();
      gtk_layer_init_for_window(window);
      gtk_layer_set_namespace(window, kNamespace);
      gtk_layer_set_layer(window, options.overlay ? GTK_LAYER_SHELL_LAYER_OVERLAY : GTK_LAYER_SHELL_LAYER_TOP);
      gtk_layer_set_monitor(window, monitor_->gobj());
      gtk_layer_set_keyboard_mode(window, GTK_LAYER_SHELL_KEYBOARD_MODE_NONE);
      gtk_layer_set_exclusive_zone(window, 0);

      // Full height between the margins, against the side `position` names.
      const bool left = options.position.ends_with("_left");
      const bool centre = options.position.ends_with("_center");
      gtk_layer_set_anchor(window, GTK_LAYER_SHELL_EDGE_TOP, TRUE);
      gtk_layer_set_anchor(window, GTK_LAYER_SHELL_EDGE_BOTTOM, TRUE);
      gtk_layer_set_anchor(window, GTK_LAYER_SHELL_EDGE_LEFT, left ? TRUE : FALSE);
      gtk_layer_set_anchor(window, GTK_LAYER_SHELL_EDGE_RIGHT, !left && !centre ? TRUE : FALSE);

      // The card sits offset_x from its screen edge and offset_y from the top or bottom:
      // part of that is room for the shadow inside the surface, the rest is a layer
      // margin (docs/parity/notifications.md, point 3).
      const int margin_y = std::max(0, options.offset_y - kShadowBleed);
      pad_y_ = options.offset_y - margin_y;
      gtk_layer_set_margin(window, GTK_LAYER_SHELL_EDGE_TOP, margin_y);
      gtk_layer_set_margin(window, GTK_LAYER_SHELL_EDGE_BOTTOM, margin_y);
      int pad_near = kShadowBleed;
      if (!centre) {
        const int margin_x = std::max(0, options.offset_x - kShadowBleed);
        pad_near = options.offset_x - margin_x;
        gtk_layer_set_margin(window, left ? GTK_LAYER_SHELL_EDGE_LEFT : GTK_LAYER_SHELL_EDGE_RIGHT, margin_x);
      }
      card_x_ = left ? pad_near : kShadowBleed;
      const int width = card_width_ + pad_near + kShadowBleed;
      fixed_.set_size_request(width, 1);
      set_default_size(width, 1);
      set_child(fixed_);

      Gdk::Rectangle geometry;
      monitor_->get_geometry(geometry);
      estimate_ = std::max(0, geometry.get_height() - 2 * margin_y);

      signal_realize().connect([this] {
        if (const Glib::RefPtr<Gdk::Surface> surface = get_surface()) {
          layout_ = surface->signal_layout().connect([this](int, int height) {
            if (height != height_) {
              height_ = height;
              owner_.sync_room();
            }
            update_input_region();
          });
        }
        update_input_region();
      });
    }

    ~ToastWindow() override {
      layout_.disconnect();
      for (sigc::connection& timer : leaving_timers_) {
        timer.disconnect();
      }
      if (gobj() == nullptr) {
        return;
      }
      if (tick_ != 0) {
        remove_tick_callback(tick_);
      }
      unset_child();
    }

    ToastWindow(const ToastWindow&) = delete;
    ToastWindow& operator=(const ToastWindow&) = delete;

    [[nodiscard]] const Glib::RefPtr<Gdk::Monitor>& monitor() const { return monitor_; }
    [[nodiscard]] std::string connector() const { return monitor_->get_connector().raw(); }

    // The stack's room on this output.
    [[nodiscard]] int room() const { return std::max(0, (height_ > 0 ? height_ : estimate_) - 2 * pad_y_); }

    void add_view(std::uint32_t id, Toast& toast) {
      toast.add_css_class("concealed");
      toast.set_child_visible(false);
      fixed_.put(toast, card_x_, 0);
      views_[id] = View{&toast};
    }

    [[nodiscard]] Toast* view(std::uint32_t id) {
      const auto found = views_.find(id);
      return found == views_.end() ? nullptr : found->second.toast;
    }

    // Moves a toast to its place in the stack, or out of sight.
    void place(std::uint32_t id, std::optional<int> position, int height) {
      const auto found = views_.find(id);
      if (found == views_.end()) {
        return;
      }
      View& view = found->second;
      if (!position) {
        view.toast->set_child_visible(false);
        view.toast->add_css_class("concealed");
        view.shown = false;
        return;
      }
      const double target =
          from_bottom_ ? static_cast<double>(height_or_estimate() - pad_y_ - *position - height) : pad_y_ + *position;
      if (!view.shown) {
        // Appears where it belongs, fading and sliding in (DS-05).
        view.shown = true;
        view.y = target;
        view.target = target;
        view.toast->set_child_visible(true);
        fixed_.move(*view.toast, card_x_, view.y);
        reveal(*view.toast);
      } else if (target != view.target) {
        view.from = view.y;
        view.target = target;
        view.start_us = g_get_monotonic_time();
        view.moving = animations_enabled();
        if (!view.moving) {
          view.y = target;
          fixed_.move(*view.toast, card_x_, view.y);
        }
      }
      view.height = height;
      ensure_tick();
    }

    // Fades out, then goes.
    void leave(std::uint32_t id, bool animate) {
      const auto found = views_.find(id);
      if (found == views_.end()) {
        return;
      }
      Toast* toast = found->second.toast;
      views_.erase(found);
      toast->add_css_class("concealed");
      ++leaving_;
      const unsigned int delay = animate && animations_enabled() ? tokens::motion_popup_ms : 0;
      leaving_timers_.push_back(
          Glib::signal_timeout().connect(
              [this, toast] {
                fixed_.remove(*toast);
                --leaving_;
                update_input_region();
                owner_.schedule_drop();
                return false;
              },
              delay
          )
      );
      update_input_region();
    }

    [[nodiscard]] bool idle() const { return views_.empty() && leaving_ == 0; }

    // An inline reply needs the keyboard: on demand, only while one is open.
    void set_wants_keyboard(bool wants) {
      gtk_layer_set_keyboard_mode(
          gobj(), wants ? GTK_LAYER_SHELL_KEYBOARD_MODE_ON_DEMAND : GTK_LAYER_SHELL_KEYBOARD_MODE_NONE
      );
    }

    void ensure_tick() {
      if (tick_ == 0) {
        tick_ = add_tick_callback([this](const Glib::RefPtr<Gdk::FrameClock>&) { return on_tick(); });
      }
    }

    // Clicks pass through everywhere but the toasts (docs/parity/notifications.md,
    // "Surfaces and outputs").
    void update_input_region() {
      const Glib::RefPtr<Gdk::Surface> surface = get_surface();
      if (!surface) {
        return;
      }
      cairo_region_t* region = cairo_region_create();
      for (const auto& [id, view] : views_) {
        if (!view.shown) {
          continue;
        }
        const cairo_rectangle_int_t rect{
            card_x_, static_cast<int>(std::lround(view.y)), card_width_, std::max(1, view.height)
        };
        cairo_region_union_rectangle(region, &rect);
      }
      gdk_surface_set_input_region(surface->gobj(), region);
      cairo_region_destroy(region);
    }

  private:
    struct View {
      Toast* toast = nullptr;
      bool shown = false;
      double y = 0.0;
      double from = 0.0;
      double target = 0.0;
      std::int64_t start_us = 0;
      bool moving = false;
      int height = 0;
    };

    [[nodiscard]] int height_or_estimate() const { return height_ > 0 ? height_ : estimate_ + 2 * pad_y_; }

    // The concealed state has to be drawn once before it is lifted (as panels).
    void reveal(Toast& toast) {
      if (!animations_enabled()) {
        toast.remove_css_class("concealed");
        return;
      }
      reveal_pending_.push_back(&toast);
      ensure_tick();
    }

    bool on_tick() {
      bool again = false;
      // Lift the concealed state of toasts that appeared a frame ago.
      if (!reveal_pending_.empty()) {
        if (reveal_wait_) {
          for (Toast* toast : reveal_pending_) {
            toast->remove_css_class("concealed");
          }
          reveal_pending_.clear();
          reveal_wait_ = false;
        } else {
          reveal_wait_ = true;
          again = true;
        }
      }
      const std::int64_t now = g_get_monotonic_time();
      const double duration_us = tokens::motion_popup_ms * 1000.0;
      for (auto& [id, view] : views_) {
        if (view.moving) {
          const double t = std::clamp(static_cast<double>(now - view.start_us) / duration_us, 0.0, 1.0);
          view.y = view.from + (view.target - view.from) * ease(t);
          if (t >= 1.0) {
            view.moving = false;
            view.y = view.target;
          } else {
            again = true;
          }
          fixed_.move(*view.toast, card_x_, view.y);
        }
        if (view.shown) {
          const std::optional<double> progress = owner_.progress_of_id(id);
          view.toast->set_progress(progress);
          if (progress && owner_.counting(id)) {
            again = true;
          }
        }
      }
      update_input_region();
      if (!again) {
        tick_ = 0;
      }
      return again;
    }

    ToastManager& owner_;
    Glib::RefPtr<Gdk::Monitor> monitor_;
    bool from_bottom_;
    int card_width_;
    int card_x_ = 0;
    int pad_y_ = 0;
    int estimate_ = 0;
    int height_ = 0;
    Gtk::Fixed fixed_;
    std::map<std::uint32_t, View> views_;
    std::vector<Toast*> reveal_pending_;
    bool reveal_wait_ = false;
    int leaving_ = 0;
    std::vector<sigc::connection> leaving_timers_;
    sigc::connection layout_;
    guint tick_ = 0;
  };

  // ---- Cards ------------------------------------------------------------------------------------------

  struct ToastManager::Card {
    Notification notification;
    std::string stack;
    int height = 0;
    bool queued = false;
    int hovers = 0;
    bool replying = false;
    std::optional<std::int64_t> paused_remaining; // While the pointer is on it or a reply is open.
  };

  ToastManager::ToastManager(
      config::Store& config, compositor::Backend& compositor, services::NotificationService& notifications
  )
      : config_(config), compositor_(compositor), notifications_(notifications) {
    read_options();
    apply_style();

    for (const char* key :
         {"notification.position", "notification.layer", "notification.scale", "notification.width",
          "notification.offset_x", "notification.offset_y", "notification.follow_focused_output",
          "notification.monitors", "notification.newest_on_edge", "notification.collapse_on_dismiss",
          "notification.max_visible", "notification.show_app_name", "notification.show_actions",
          "notification.show_progress_bar"}) {
      connections_.push_back(config_.connect(key, [this] {
        read_options();
        apply_style();
        schedule_rebuild();
      }));
    }
    for (const char* key :
         {"notification.background_opacity", "notification.border", "notification.border_color",
          "notification.border_width"}) {
      connections_.push_back(config_.connect(key, [this] { apply_style(); }));
    }
    connections_.push_back(notifications_.signal_event().connect([this](const Notification& n, Event event) {
      on_event(n, event);
    }));
    connections_.push_back(notifications_.signal_state().connect([this] { on_state(); }));
    if (const Glib::RefPtr<Gdk::Display> display = Gdk::Display::get_default()) {
      // MON-04: hotplug moves toasts to the outputs that remain.
      connections_.push_back(display->get_monitors()->signal_items_changed().connect([this](guint, guint, guint) {
        schedule_rebuild();
      }));
    }
  }

  ToastManager::~ToastManager() {
    for (sigc::connection& connection : connections_) {
      connection.disconnect();
    }
    rebuild_idle_.disconnect();
    drop_idle_.disconnect();
    for (auto& [connector, window] : windows_) {
      window->close();
    }
    windows_.clear();
  }

  // ---- Settings ---------------------------------------------------------------------------------------

  void ToastManager::read_options() {
    const config::Snapshot& s = config_.snapshot();
    options_.position = s.get_string("notification.position");
    options_.overlay = s.get_string("notification.layer") == "overlay";
    options_.scale = s.get_number("notification.scale");
    options_.width = static_cast<int>(s.get_int("notification.width"));
    options_.offset_x = static_cast<int>(s.get_int("notification.offset_x"));
    options_.offset_y = static_cast<int>(s.get_int("notification.offset_y"));
    options_.follow_focused = s.get_bool("notification.follow_focused_output");
    options_.monitors = s.get_list("notification.monitors");
    options_.newest_on_edge = s.get_bool("notification.newest_on_edge");
    options_.collapse = s.get_bool("notification.collapse_on_dismiss");
    options_.max_visible = static_cast<int>(s.get_int("notification.max_visible"));
    options_.show_app_name = s.get_bool("notification.show_app_name");
    options_.show_actions = s.get_bool("notification.show_actions");
    options_.show_progress = s.get_bool("notification.show_progress_bar");
  }

  // NOT-02: size, fill and border reach the stylesheet as values on the toast class;
  // the static stylesheet only reads them (DS-10).
  void ToastManager::apply_style() {
    const config::Snapshot& s = config_.snapshot();
    const double scale = s.get_number("notification.scale");
    const bool border = s.get_bool("notification.border");
    const double width = border ? std::max(0.0, s.get_number("notification.border_width")) * scale : 0.0;
    const double critical = border
        ? std::max(static_cast<double>(tokens::toast_critical_border), s.get_number("notification.border_width"))
            * scale
        : 0.0;
    set_runtime_css(
        "toasts",
        std::format(
            ".shelly-toast.notification {{ --shelly-toast-scale: {}; background-color: {}; border-color: {}; "
            "border-width: {}px; }}\n"
            ".shelly-toast.notification.critical {{ border-color: {}; border-width: {}px; }}",
            scale, notification_ui::css_color("surface", s.get_number("notification.background_opacity")),
            notification_ui::css_color(s.get_string("notification.border_color")), width,
            notification_ui::css_color("error"), critical
        )
    );
  }

  void ToastManager::schedule_rebuild() {
    if (!rebuild_idle_.connected()) {
      rebuild_idle_ = Glib::signal_idle().connect([this] {
        rebuild();
        return false;
      });
    }
  }

  void ToastManager::schedule_drop() {
    if (!drop_idle_.connected()) {
      drop_idle_ = Glib::signal_idle().connect([this] {
        drop_idle_windows();
        return false;
      });
    }
  }

  void ToastManager::set_suppressed(bool suppressed) {
    if (suppressed == suppressed_) {
      return;
    }
    suppressed_ = suppressed;
    if (!suppressed_) {
      rebuild(); // Surfaces for every toast still live.
      return;
    }
    rebuild_idle_.disconnect();
    drop_idle_.disconnect();
    // Time held for a hovered or waiting toast runs again: nothing shows it now.
    for (auto& [id, card] : cards_) {
      if (card->hovers > 0 || card->queued || card->replying) {
        notifications_.resume_expiry(id, card->paused_remaining);
      }
      card->hovers = 0;
      card->queued = false;
      card->replying = false;
      card->paused_remaining.reset();
    }
    for (auto& [connector, window] : windows_) {
      window->close();
    }
    windows_.clear();
    stacks_.clear();
    stack_hovers_.clear();
  }

  // Placement, size or outputs changed: every toast is placed afresh on new surfaces.
  void ToastManager::rebuild() {
    if (suppressed_) {
      return;
    }
    std::vector<Card*> order;
    for (auto& [id, card] : cards_) {
      order.push_back(card.get());
    }
    std::ranges::sort(order, {}, [](const Card* card) { return card->notification.id; });
    for (auto& [connector, window] : windows_) {
      window->close();
    }
    windows_.clear();
    stacks_.clear();
    stack_hovers_.clear();
    for (Card* card : order) {
      card->hovers = 0;
      if (options_.follow_focused) {
        // A toast stays on its output while that is there (MON-04); else the focused one.
        if (card->stack.empty() || !notification_ui::monitor_named(card->stack)) {
          card->stack = stack_for_new();
        }
      } else {
        card->stack.clear();
      }
      ensure_windows(card->stack);
      for (ToastWindow* window : windows_of(card->stack)) {
        build_view(*card, *window);
      }
      card->height = measure(*card);
      apply(stacks_[card->stack].add(card->notification.id, card->height));
    }
    layout();
    schedule_drop();
  }

  // ---- Events -------------------------------------------------------------------------------------------

  void ToastManager::on_event(const Notification& notification, Event event) {
    const bool hidden = notifications_.dnd() && notification.dnd == notifications::DndPolicy::Respect;
    switch (event) {
    case Event::Added:
      if (!hidden) {
        add(notification);
      }
      break;
    case Event::Updated:
      if (cards_.contains(notification.id)) {
        update(notification);
      } else if (!hidden) {
        add(notification);
      }
      break;
    case Event::Closed:
      remove(notification.id, true);
      break;
    }
  }

  // Do Not Disturb turned on: toasts that respect it go at once; their time runs on.
  void ToastManager::on_state() {
    if (!notifications_.dnd()) {
      return;
    }
    std::vector<std::uint32_t> hide;
    for (const auto& [id, card] : cards_) {
      if (card->notification.dnd == notifications::DndPolicy::Respect) {
        hide.push_back(id);
      }
    }
    for (const std::uint32_t id : hide) {
      const Card& card = *cards_.at(id);
      if (card.paused_remaining || card.queued) {
        notifications_.resume_expiry(id, card.paused_remaining);
      }
      remove(id, false);
    }
  }

  std::string ToastManager::stack_for_new() const {
    if (!options_.follow_focused) {
      return {};
    }
    const std::string focused = compositor_.focused_output();
    if (!focused.empty() && notification_ui::monitor_named(focused)) {
      return focused;
    }
    const std::vector<Glib::RefPtr<Gdk::Monitor>> all = notification_ui::all_monitors();
    return all.empty() ? std::string{} : all.front()->get_connector().raw();
  }

  void ToastManager::add(const Notification& notification) {
    auto card = std::make_unique<Card>();
    card->notification = notification;
    card->stack = stack_for_new();
    Card& added = *card;
    cards_[notification.id] = std::move(card);
    if (suppressed_) {
      return; // Shown, if still live, when the session is unlocked (LOCK-24).
    }
    ensure_windows(added.stack);
    for (ToastWindow* window : windows_of(added.stack)) {
      build_view(added, *window);
    }
    added.height = measure(added);
    apply(stacks_[added.stack].add(notification.id, added.height));
    layout();
  }

  void ToastManager::update(const Notification& notification) {
    Card& card = *cards_.at(notification.id);
    card.notification = notification;
    if (suppressed_) {
      return;
    }
    for (ToastWindow* window : windows_of(card.stack)) {
      if (Toast* toast = window->view(notification.id)) {
        fill(*toast, card);
        // A short flash says it changed (docs/parity/notifications.md, point 2).
        toast->add_css_class("refreshed");
        Glib::signal_idle().connect_once([this, id = notification.id] {
          if (cards_.contains(id)) {
            for (ToastWindow* other : windows_of(cards_.at(id)->stack)) {
              if (Toast* view = other->view(id)) {
                view->remove_css_class("refreshed");
              }
            }
          }
        });
      }
    }
    // The manager restarted its time; one under the pointer stays paused.
    if (card.hovers > 0 || card.replying) {
      card.paused_remaining =
          notification.timeout_ms > 0 ? std::optional<std::int64_t>{notification.timeout_ms} : std::nullopt;
      notifications_.pause_expiry(notification.id);
    } else if (card.queued) {
      notifications_.pause_expiry(notification.id);
    }
    const int height = measure(card);
    if (height != card.height) {
      card.height = height;
      apply(stacks_[card.stack].resize(notification.id, height));
    }
    layout();
  }

  void ToastManager::remove(std::uint32_t id, bool animate) {
    const auto found = cards_.find(id);
    if (found == cards_.end()) {
      return;
    }
    if (suppressed_) {
      cards_.erase(found);
      return;
    }
    Card& card = *found->second;
    const std::string stack = card.stack;
    if (card.hovers > 0) {
      card.hovers = 0;
      if (--stack_hovers_[stack] <= 0) {
        stack_hovers_.erase(stack);
        apply(stacks_[stack].hold(false));
      }
    }
    const bool replying = card.replying;
    for (ToastWindow* window : windows_of(stack)) {
      window->leave(id, animate);
    }
    cards_.erase(found);
    if (replying) {
      for (ToastWindow* window : windows_of(stack)) {
        window->set_wants_keyboard(std::ranges::any_of(cards_, [&](const auto& entry) {
          return entry.second->stack == stack && entry.second->replying;
        }));
      }
    }
    apply(stacks_[stack].remove(id));
    if (stacks_[stack].empty()) {
      stacks_.erase(stack);
    }
    layout();
    schedule_drop();
  }

  // Waiting toasts keep their notification alive; one that comes back gets its full time
  // again, as in the reference.
  void ToastManager::apply(const ToastStack::Changes& changes) {
    for (const std::uint32_t id : changes.queued) {
      const auto found = cards_.find(id);
      if (found != cards_.end() && !found->second->queued) {
        found->second->queued = true;
        notifications_.pause_expiry(id);
      }
    }
    for (const std::uint32_t id : changes.shown) {
      const auto found = cards_.find(id);
      if (found != cards_.end() && found->second->queued) {
        found->second->queued = false;
        if (found->second->hovers == 0 && !found->second->replying) {
          notifications_.resume_expiry(id);
        }
      }
    }
  }

  // ---- Surfaces ---------------------------------------------------------------------------------------

  auto ToastManager::window_for(const Glib::RefPtr<Gdk::Monitor>& monitor) -> ToastWindow& {
    const std::string connector = monitor->get_connector().raw();
    auto found = windows_.find(connector);
    if (found == windows_.end()) {
      auto window = std::make_unique<ToastWindow>(*this, monitor, options_);
      window->present();
      found = windows_.emplace(connector, std::move(window)).first;
    }
    return *found->second;
  }

  void ToastManager::ensure_windows(const std::string& stack) {
    if (options_.follow_focused) {
      if (const Glib::RefPtr<Gdk::Monitor> monitor = notification_ui::monitor_named(stack)) {
        window_for(monitor);
      }
    } else {
      for (const Glib::RefPtr<Gdk::Monitor>& monitor : notification_ui::selected_monitors(options_.monitors)) {
        window_for(monitor);
      }
    }
    sync_stack_room(stack);
  }

  auto ToastManager::windows_of(const std::string& stack) -> std::vector<ToastWindow*> {
    std::vector<ToastWindow*> out;
    for (auto& [connector, window] : windows_) {
      if (!options_.follow_focused || connector == stack) {
        out.push_back(window.get());
      }
    }
    return out;
  }

  // Closes surfaces with nothing left on them.
  void ToastManager::drop_idle_windows() {
    for (auto it = windows_.begin(); it != windows_.end();) {
      const bool used = std::ranges::any_of(cards_, [&](const auto& entry) {
        return !options_.follow_focused || entry.second->stack == it->first;
      });
      if (!used && it->second->idle()) {
        it->second->close();
        it = windows_.erase(it);
      } else {
        ++it;
      }
    }
  }

  // The stack's room: the tallest of its outputs; a toast past a shorter one's end is
  // left off that output only (docs/parity/notifications.md, "Surfaces and outputs").
  void ToastManager::sync_stack_room(const std::string& stack) {
    int room = 0;
    for (ToastWindow* window : windows_of(stack)) {
      room = std::max(room, window->room());
    }
    ToastStack& model = stacks_[stack];
    ToastStack::Options wanted{options_.gap(), room, options_.newest_on_edge, options_.collapse, options_.max_visible};
    const ToastStack::Options& current = model.options();
    if (current.gap != wanted.gap
        || current.available != wanted.available
        || current.newest_on_edge != wanted.newest_on_edge
        || current.collapse != wanted.collapse
        || current.max_visible != wanted.max_visible) {
      apply(model.set_options(wanted));
    }
  }

  void ToastManager::sync_room() {
    for (auto& [key, stack] : stacks_) {
      sync_stack_room(key);
    }
    layout();
  }

  void ToastManager::layout() {
    for (auto& [connector, window] : windows_) {
      for (auto& [id, card] : cards_) {
        if (options_.follow_focused && card->stack != connector) {
          continue;
        }
        const ToastStack::Entry* entry = stacks_[card->stack].find(id);
        const bool fits = entry != nullptr && entry->placed() && entry->position + card->height <= window->room() + 1;
        window->place(id, fits ? std::optional<int>{entry->position} : std::nullopt, card->height);
      }
      window->update_input_region();
    }
  }

  // ---- A toast's content ---------------------------------------------------------------------------------

  Toast* ToastManager::build_view(Card& card, ToastWindow& window) {
    const std::uint32_t id = card.notification.id;
    auto* toast = Gtk::make_managed<Toast>("");
    toast->add_css_class("notification");
    fill(*toast, card);

    // Left click runs the default action; right click dismisses (docs/parity/notifications.md,
    // "Time, hover, dismissal"). Buttons inside claim their own clicks.
    const Glib::RefPtr<Gtk::GestureClick> click = Gtk::GestureClick::create();
    click->set_button(0);
    click->signal_released().connect([this, id, raw = click.get()](int, double, double) {
      const guint button = raw->get_current_button();
      if (button == GDK_BUTTON_SECONDARY) {
        notifications_.dismiss(id);
      } else if (button == GDK_BUTTON_PRIMARY) {
        const auto found = cards_.find(id);
        if (found != cards_.end() && found->second->notification.has_action(notifications::kDefaultAction)) {
          notifications_.invoke(id, std::string{notifications::kDefaultAction}, notification_ui::activation_token());
        }
      }
    });
    toast->add_controller(click);

    const Glib::RefPtr<Gtk::EventControllerMotion> motion = Gtk::EventControllerMotion::create();
    motion->signal_enter().connect([this, id](double, double) { hover(id, true); });
    motion->signal_leave().connect([this, id] { hover(id, false); });
    toast->add_controller(motion);

    toast->signal_dismissed().connect([this, id] { notifications_.dismiss(id); });
    toast->signal_reply().connect([this, id](const Glib::ustring& text) {
      notifications_.reply(id, text.raw(), notification_ui::activation_token());
    });
    window.add_view(id, *toast);
    return toast;
  }

  void ToastManager::fill(Toast& toast, const Card& card) {
    const Notification& n = card.notification;
    const double scale = options_.scale;
    toast.set_title(notifications::trim_leading_blank_lines(n.summary));
    toast.set_body(notifications::trim_leading_blank_lines(n.body));
    toast.set_app_name(options_.show_app_name ? notifications_.display_name(n) : std::string{});

    // One slot: a glyph of Shelly's own, the picture, a theme icon, else the bell.
    if (const std::optional<glyphs::Glyph> glyph = notification_ui::glyph_named(n.glyph)) {
      toast.set_glyph(*glyph);
    } else if (Glib::RefPtr<Gdk::Texture> texture = n.image ? notification_ui::texture_for(*n.image) : nullptr) {
      toast.set_picture(texture);
    } else if (n.icon.empty() || !toast.set_icon_name(n.icon)) {
      toast.set_glyph(glyphs::glyph("bell"));
    }
    toast.set_slot_size(static_cast<int>(std::lround(tokens::icon_size_hero * scale)));
    toast.set_urgency(toast_urgency(n.urgency));
    toast.set_progress(progress_of(card));

    toast.clear_actions();
    if (options_.show_actions) {
      for (std::size_t i = 0; i + 1 < n.actions.size(); i += 2) {
        const std::string& key = n.actions[i];
        const std::string& label = n.actions[i + 1];
        if (key == notifications::kDefaultAction) {
          continue; // A click on the toast runs it.
        }
        Button& button = toast.add_action(label);
        const std::uint32_t id = n.id;
        if (key == notifications::kInlineReplyAction) {
          button.signal_clicked().connect([this, id] { open_reply(id); });
        } else {
          button.signal_clicked().connect([this, id, key] {
            notifications_.invoke(id, key, notification_ui::activation_token());
          });
        }
      }
    }
    gtk_widget_set_cursor_from_name(
        GTK_WIDGET(toast.gobj()), n.has_action(notifications::kDefaultAction) ? "pointer" : nullptr
    );

    const int width = options_.card_width();
    toast.set_size_request(width, -1);
  }

  int ToastManager::measure(Card& card) {
    const int width = options_.card_width();
    const int limit = static_cast<int>(std::lround(kMaxCardHeight * options_.scale));
    int height = 0;
    for (ToastWindow* window : windows_of(card.stack)) {
      Toast* toast = window->view(card.notification.id);
      if (toast == nullptr) {
        continue;
      }
      toast->set_size_request(width, -1);
      int minimum = 0;
      int natural = 0;
      int baseline = 0;
      toast->measure(Gtk::Orientation::VERTICAL, width, minimum, natural, baseline, baseline);
      height = std::min(std::max(minimum, natural), limit);
      if (natural > limit) {
        toast->set_size_request(width, limit); // Clipped, as the reference's.
      }
    }
    return std::max(1, height);
  }

  void ToastManager::hover(std::uint32_t id, bool entered) {
    const auto found = cards_.find(id);
    if (found == cards_.end()) {
      return;
    }
    Card& card = *found->second;
    if (entered) {
      if (++card.hovers == 1) {
        // The time stops while the pointer is on the toast.
        if (const Notification* live = notifications_.manager().find(id); live != nullptr && live->expiry_ms) {
          card.paused_remaining = std::max<std::int64_t>(1, *live->expiry_ms - now_ms());
          notifications_.pause_expiry(id);
        }
        if (++stack_hovers_[card.stack] == 1) {
          apply(stacks_[card.stack].hold(true));
        }
      }
      return;
    }
    if (card.hovers == 0 || --card.hovers > 0) {
      return;
    }
    if (card.paused_remaining && !card.queued && !card.replying) {
      notifications_.resume_expiry(id, card.paused_remaining);
      card.paused_remaining.reset();
    }
    if (--stack_hovers_[card.stack] <= 0) {
      stack_hovers_.erase(card.stack);
      apply(stacks_[card.stack].hold(false));
      layout();
    }
  }

  void ToastManager::open_reply(std::uint32_t id) {
    const auto found = cards_.find(id);
    if (found == cards_.end()) {
      return;
    }
    Card& card = *found->second;
    card.replying = true;
    if (!card.paused_remaining) {
      if (const Notification* live = notifications_.manager().find(id); live != nullptr && live->expiry_ms) {
        card.paused_remaining = std::max<std::int64_t>(1, *live->expiry_ms - now_ms());
      }
    }
    notifications_.pause_expiry(id);
    std::string placeholder = "Type a reply";
    const Notification& n = card.notification;
    for (std::size_t i = 0; i + 1 < n.actions.size(); i += 2) {
      if (n.actions[i] == notifications::kInlineReplyAction && n.actions[i + 1] != "Action") {
        placeholder = n.actions[i + 1];
      }
    }
    for (ToastWindow* window : windows_of(card.stack)) {
      window->set_wants_keyboard(true);
      if (Toast* toast = window->view(id)) {
        toast->show_reply(placeholder);
      }
    }
    const int height = measure(card);
    if (height != card.height) {
      card.height = height;
      apply(stacks_[card.stack].resize(id, height));
    }
    layout();
  }

  std::optional<double> ToastManager::progress_of(const Card& card) const {
    const Notification& n = card.notification;
    const bool critical = n.urgency == notifications::Urgency::Critical;
    if (!options_.show_progress || (n.timeout_ms <= 0 && !critical)) {
      return std::nullopt;
    }
    if (n.timeout_ms <= 0) {
      return 1.0; // A critical toast that stays: a still, full strip.
    }
    std::int64_t remaining = n.timeout_ms;
    if (card.paused_remaining) {
      remaining = *card.paused_remaining;
    } else if (const Notification* live = notifications_.manager().find(n.id); live != nullptr && live->expiry_ms) {
      remaining = *live->expiry_ms - now_ms();
    }
    return std::clamp(static_cast<double>(remaining) / n.timeout_ms, 0.0, 1.0);
  }

  std::optional<double> ToastManager::progress_of_id(std::uint32_t id) const {
    const auto found = cards_.find(id);
    return found == cards_.end() ? std::nullopt : progress_of(*found->second);
  }

  bool ToastManager::counting(std::uint32_t id) const {
    const auto found = cards_.find(id);
    if (found == cards_.end()) {
      return false;
    }
    const Card& card = *found->second;
    return card.notification.timeout_ms > 0 && !card.paused_remaining && !card.queued;
  }

} // namespace shelly::ui
