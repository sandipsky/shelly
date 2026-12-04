#include "ui/panels/panel_manager.hpp"

#include "core/log.hpp"
#include "core/tokens.hpp"
#include "ui/components/stylesheet.hpp"

#include <algorithm>
#include <cmath>
#include <gdkmm/display.h>
#include <gdkmm/surface.h>
#include <glibmm/main.h>
#include <gtk4-layer-shell.h>
#include <gtkmm/box.h>
#include <gtkmm/eventcontrollerkey.h>
#include <gtkmm/gestureclick.h>
#include <gtkmm/settings.h>
#include <gtkmm/window.h>
#include <utility>

namespace shelly::ui {

  namespace {

    constexpr log::Domain kLog{"panels"};

    // ARCH-25: users write compositor layer rules (blur, animations) against the
    // namespaces. Panels name theirs in the request ("shelly-panel", "shelly-launcher").
    // The shield gets its own namespace, so a rule meant for panels (blur, say) never
    // covers the whole screen.
    constexpr const char* kShieldNamespace = "shelly-panel-shield";

    // DS-42: "near widget" is 8 px from the bar's edge, and stays this far from the
    // screen's other edges when clamped.
    constexpr int kGap = tokens::space_2;
    // Room around the panel for its shadow (DESIGN.md: 0 8px 24px), inside the surface.
    constexpr int kShadowBleed = tokens::space_8;

    bool animations_enabled() {
      const Glib::RefPtr<Gtk::Settings> settings = Gtk::Settings::get_default();
      return !settings || settings->property_gtk_enable_animations().get_value();
    }

    Glib::RefPtr<Gdk::Monitor> monitor_of(Gtk::Widget& widget) {
      auto* window = dynamic_cast<Gtk::Window*>(widget.get_root());
      if (window == nullptr || gtk_layer_is_layer_window(window->gobj()) == 0) {
        return {};
      }
      GdkMonitor* monitor = gtk_layer_get_monitor(window->gobj());
      return monitor != nullptr ? Glib::wrap(monitor, true) : Glib::RefPtr<Gdk::Monitor>{};
    }

    bool is_horizontal(Gtk::PositionType edge) {
      return edge == Gtk::PositionType::TOP || edge == Gtk::PositionType::BOTTOM;
    }

    const char* slide_class(PanelPlacement placement, Gtk::PositionType edge) {
      if (placement == PanelPlacement::Centre) {
        return "centred";
      }
      switch (edge) {
      case Gtk::PositionType::TOP:
        return "from-top";
      case Gtk::PositionType::BOTTOM:
        return "from-bottom";
      case Gtk::PositionType::LEFT:
        return "from-left";
      case Gtk::PositionType::RIGHT:
        return "from-right";
      }
      return "from-top";
    }

  } // namespace

  // ---- The panel's surface -------------------------------------------------------------

  // One layer surface holding the panel body. The surface is larger than the body by the
  // room its shadow needs; a press in that transparent margin counts as outside.
  class PanelManager::PanelWindow : public Gtk::Window {
  public:
    PanelWindow(
        const Glib::RefPtr<Gdk::Monitor>& monitor, PanelPlacement placement, Gtk::PositionType edge,
        const std::string& layer_namespace, Gtk::Widget& content, std::function<void()> on_dismiss
    )
        : monitor_(monitor), placement_(placement), edge_(edge), content_(content), on_dismiss_(std::move(on_dismiss)) {
      add_css_class(kRootClass);
      add_css_class("shelly-panel-surface");
      add_css_class(slide_class(placement_, edge_));
      add_css_class("concealed"); // Shown by the opening animation (DS-05).
      set_decorated(false);
      set_title("Shelly panel");

      GtkWindow* window = gobj();
      gtk_layer_init_for_window(window);
      gtk_layer_set_namespace(window, layer_namespace.c_str());
      gtk_layer_set_layer(window, GTK_LAYER_SHELL_LAYER_OVERLAY);
      if (monitor_) {
        gtk_layer_set_monitor(window, monitor_->gobj());
      }
      // DS-42: every panel has controls that need the keyboard (NFR-06), so it takes
      // focus while open. Closing it hands focus back to whatever had it.
      gtk_layer_set_keyboard_mode(window, GTK_LAYER_SHELL_KEYBOARD_MODE_EXCLUSIVE);
      // Zero: keep off the space bars reserve, so the margins below count from the bar.
      gtk_layer_set_exclusive_zone(window, 0);

      frame_.add_css_class("shelly-panel-frame");
      content_.set_halign(Gtk::Align::START);
      content_.set_valign(Gtk::Align::START);
      frame_.append(content_);
      set_child(frame_);

      // Escape closes (DS-42). Bubble phase: a control that uses Escape itself, such as
      // an open dropdown, gets it first.
      const auto keys = Gtk::EventControllerKey::create();
      keys->signal_key_pressed().connect(
          [this](guint keyval, guint, Gdk::ModifierType) {
            if (keyval == GDK_KEY_Escape) {
              on_dismiss_();
              return true;
            }
            return false;
          },
          false
      );
      add_controller(keys);

      // A press on the shadow margin is a press outside the panel. Capture phase, and
      // never claimed: presses on the panel itself go on to its controls.
      const auto press = Gtk::GestureClick::create();
      press->set_button(0);
      press->set_propagation_phase(Gtk::PropagationPhase::CAPTURE);
      press->signal_pressed().connect([this](int, double x, double y) {
        graphene_rect_t bounds;
        if (gtk_widget_compute_bounds(content_.gobj(), GTK_WIDGET(gobj()), &bounds) == 0) {
          return;
        }
        const graphene_point_t point = GRAPHENE_POINT_INIT(static_cast<float>(x), static_cast<float>(y));
        if (!graphene_rect_contains_point(&bounds, &point)) {
          on_dismiss_();
        }
      });
      add_controller(press);

      signal_realize().connect([this] {
        if (const Glib::RefPtr<Gdk::Surface> surface = get_surface()) {
          // The body can change size while open (a list fills in): keep it in place.
          layout_ = surface->signal_layout().connect([this](int, int) { place(); });
        }
      });
      signal_map().connect([this] { reveal(); });
      // NFR-06, NFR-07: where keyboard focus is, with --verbose.
      property_focus_widget().signal_changed().connect([this] {
        if (!log::verbose()) {
          return;
        }
        const Gtk::Widget* focus = get_focus();
        std::string classes;
        if (focus != nullptr) {
          for (const Glib::ustring& name : focus->get_css_classes()) {
            classes += " ." + name.raw();
          }
        }
        kLog.debug(
            "focus: {}{}{} flags {:#x} active {}", focus != nullptr ? G_OBJECT_TYPE_NAME(focus->gobj()) : "nothing",
            classes, get_focus_visible() ? " (focus-visible)" : "",
            focus != nullptr ? static_cast<unsigned>(focus->get_state_flags()) : 0U, is_active()
        );
      });
      property_focus_visible().signal_changed().connect([this] {
        kLog.debug("focus-visible {}", get_focus_visible() ? "on" : "off");
      });
    }

    ~PanelWindow() override {
      layout_.disconnect();
      if (gobj() == nullptr) {
        return;
      }
      if (reveal_tick_ != 0) {
        remove_tick_callback(reveal_tick_);
      }
      unset_child();
    }

    PanelWindow(const PanelWindow&) = delete;
    PanelWindow& operator=(const PanelWindow&) = delete;

    // The centre of the opening widget along the bar, in output coordinates.
    void set_anchor_centre(double centre) { anchor_centre_ = centre; }

    // The band an auto-hide bar occupies without reserving it (PanelManager::set_bar_band).
    void set_bar_band(int size) { bar_band_ = size; }

    // Sets anchors and margins for the body's current size. Cheap when nothing changed.
    void place() {
      GtkWindow* window = gobj();
      int min = 0;
      int width = 0;
      int height = 0;
      int baseline = 0;
      content_.measure(Gtk::Orientation::HORIZONTAL, -1, min, width, baseline, baseline);
      content_.measure(Gtk::Orientation::VERTICAL, width, min, height, baseline, baseline);

      if (placement_ == PanelPlacement::Centre) {
        set_frame_margins(kShadowBleed, kShadowBleed, kShadowBleed, kShadowBleed);
        for (const auto edge :
             {GTK_LAYER_SHELL_EDGE_TOP, GTK_LAYER_SHELL_EDGE_BOTTOM, GTK_LAYER_SHELL_EDGE_LEFT,
              GTK_LAYER_SHELL_EDGE_RIGHT}) {
          gtk_layer_set_anchor(window, edge, FALSE);
        }
        fit_to_content();
        return;
      }

      Gdk::Rectangle output;
      if (monitor_) {
        monitor_->get_geometry(output);
      }
      const bool horizontal = is_horizontal(edge_);
      const int extent = horizontal ? output.get_width() : output.get_height();
      const int size = horizontal ? width : height;

      // Centred on the widget, clamped so the body stays kGap away from the screen's ends.
      const int desired = static_cast<int>(std::lround(anchor_centre_ - size / 2.0));
      const int start = std::clamp(desired, kGap, std::max(kGap, extent - size - kGap));
      // The shadow's room on either side along the bar, without pushing the surface off
      // the screen (the compositor would then move it).
      const int before = std::min(kShadowBleed, start);
      const int after = std::clamp(extent - start - size, 0, kShadowBleed);

      // Anchored to the bar's edge and to the start of the bar (left or top).
      const GtkLayerShellEdge bar_side = edge_ == Gtk::PositionType::TOP ? GTK_LAYER_SHELL_EDGE_TOP
          : edge_ == Gtk::PositionType::BOTTOM                           ? GTK_LAYER_SHELL_EDGE_BOTTOM
          : edge_ == Gtk::PositionType::LEFT                             ? GTK_LAYER_SHELL_EDGE_LEFT
                                                                         : GTK_LAYER_SHELL_EDGE_RIGHT;
      const GtkLayerShellEdge along = horizontal ? GTK_LAYER_SHELL_EDGE_LEFT : GTK_LAYER_SHELL_EDGE_TOP;
      for (const auto edge :
           {GTK_LAYER_SHELL_EDGE_TOP, GTK_LAYER_SHELL_EDGE_BOTTOM, GTK_LAYER_SHELL_EDGE_LEFT,
            GTK_LAYER_SHELL_EDGE_RIGHT}) {
        gtk_layer_set_anchor(window, edge, edge == bar_side || edge == along);
        if (edge != along) {
          // An auto-hide bar reserves nothing: count from its far side instead (DS-42).
          set_layer_margin(edge, edge == bar_side ? bar_band_ : 0);
        }
      }
      set_layer_margin(along, start - before);

      switch (edge_) {
      case Gtk::PositionType::TOP:
        set_frame_margins(kGap, after, kShadowBleed, before);
        break;
      case Gtk::PositionType::BOTTOM:
        set_frame_margins(kShadowBleed, after, kGap, before);
        break;
      case Gtk::PositionType::LEFT:
        set_frame_margins(before, kShadowBleed, after, kGap);
        break;
      case Gtk::PositionType::RIGHT:
        set_frame_margins(before, kGap, after, kShadowBleed);
        break;
      }
      fit_to_content();
    }

    // Plays the closing animation; the owner destroys the window once it has run.
    void conceal() { add_css_class("concealed"); }

  private:
    // Once a window is mapped GTK keeps its size and only grows it to the content's
    // minimum, not its natural size. A list in a scroll area has a minimum of a few
    // pixels, so a list that filled in after the panel opened (a Bluetooth scan) stayed
    // squeezed into the height the empty text had. Asking for the natural height as the
    // default makes the surface follow the body, taller and shorter (D302). The width
    // stays GTK's: the natural one when the panel opens, then the one it has, so text
    // that wraps (an error line) never widens an open panel.
    void fit_to_content() {
      int min_width = 0;
      int natural_width = 0;
      int min_height = 0;
      int height = 0;
      int baseline = 0;
      measure(Gtk::Orientation::HORIZONTAL, -1, min_width, natural_width, baseline, baseline);
      int default_width = 0;
      int default_height = 0;
      get_default_size(default_width, default_height); // GTK keeps them at the window's size.
      const int width = default_width > 0 ? std::max(default_width, min_width) : natural_width;
      measure(Gtk::Orientation::VERTICAL, width, min_height, height, baseline, baseline);
      if (default_width != width || default_height != height) {
        set_default_size(width, height);
      }
    }

    void set_layer_margin(GtkLayerShellEdge edge, int margin) {
      if (gtk_layer_get_margin(gobj(), edge) != margin) {
        gtk_layer_set_margin(gobj(), edge, margin);
      }
    }

    void set_frame_margins(int top, int right, int bottom, int left) {
      if (frame_.get_margin_top() != top) {
        frame_.set_margin_top(top);
      }
      if (frame_.get_margin_end() != right) {
        frame_.set_margin_end(right);
      }
      if (frame_.get_margin_bottom() != bottom) {
        frame_.set_margin_bottom(bottom);
      }
      if (frame_.get_margin_start() != left) {
        frame_.set_margin_start(left);
      }
    }

    // The opening animation (DS-05): the body fades in and slides 8 px away from the
    // bar. The concealed state has to be drawn once before it is lifted, or there is
    // nothing to animate from.
    void reveal() {
      int frames = 0;
      reveal_tick_ = add_tick_callback([this, frames](const Glib::RefPtr<Gdk::FrameClock>&) mutable {
        if (++frames < 2) {
          return true;
        }
        remove_css_class("concealed");
        reveal_tick_ = 0;
        return false;
      });
    }

    Glib::RefPtr<Gdk::Monitor> monitor_;
    PanelPlacement placement_;
    Gtk::PositionType edge_;
    Gtk::Widget& content_;
    std::function<void()> on_dismiss_;
    Gtk::Box frame_;
    double anchor_centre_ = 0.0;
    int bar_band_ = 0;
    sigc::connection layout_;
    guint reveal_tick_ = 0;
  };

  // ---- The click shield ------------------------------------------------------------------

  // A transparent layer surface over one output that turns a click outside the panel
  // into "close" (D8). It sits on the `top` layer, below the panel on `overlay`, and its
  // exclusive zone of 0 keeps it off the bars, which therefore still take clicks.
  class PanelManager::ShieldWindow : public Gtk::Window {
  public:
    ShieldWindow(
        const Glib::RefPtr<Gdk::Monitor>& monitor, bool exclusive_keyboard, bool scrim, std::function<void()> on_press
    )
        : monitor_(monitor), on_press_(std::move(on_press)) {
      add_css_class("shelly-panel-shield");
      if (scrim) {
        add_css_class("scrim"); // Behind a centred panel (DS-11).
      }
      set_decorated(false);
      set_title("Shelly panel shield");

      GtkWindow* window = gobj();
      gtk_layer_init_for_window(window);
      gtk_layer_set_namespace(window, kShieldNamespace);
      gtk_layer_set_layer(window, GTK_LAYER_SHELL_LAYER_TOP);
      gtk_layer_set_monitor(window, monitor_->gobj());
      for (const auto edge :
           {GTK_LAYER_SHELL_EDGE_TOP, GTK_LAYER_SHELL_EDGE_BOTTOM, GTK_LAYER_SHELL_EDGE_LEFT,
            GTK_LAYER_SHELL_EDGE_RIGHT}) {
        gtk_layer_set_anchor(window, edge, TRUE);
      }
      gtk_layer_set_exclusive_zone(window, 0);
      gtk_layer_set_keyboard_mode(
          window, exclusive_keyboard ? GTK_LAYER_SHELL_KEYBOARD_MODE_EXCLUSIVE : GTK_LAYER_SHELL_KEYBOARD_MODE_NONE
      );

      fill_.set_hexpand(true);
      fill_.set_vexpand(true);
      set_child(fill_);

      const auto press = Gtk::GestureClick::create();
      press->set_button(0);
      press->signal_pressed().connect([this](int, double, double) {
        kLog.debug("a click outside the panel");
        on_press_();
      });
      add_controller(press);

      // With exclusive keyboard interactivity the shield may hold the keyboard.
      const auto keys = Gtk::EventControllerKey::create();
      keys->signal_key_pressed().connect(
          [this](guint keyval, guint, Gdk::ModifierType) {
            if (keyval == GDK_KEY_Escape) {
              on_press_();
              return true;
            }
            return false;
          },
          false
      );
      add_controller(keys);
    }

    ~ShieldWindow() override {
      if (gobj() != nullptr) {
        unset_child();
      }
    }

    ShieldWindow(const ShieldWindow&) = delete;
    ShieldWindow& operator=(const ShieldWindow&) = delete;

    [[nodiscard]] const Glib::RefPtr<Gdk::Monitor>& monitor() const { return monitor_; }

    // Leaves out the band of an auto-hide bar, which reserves no space (set_bar_band).
    void leave_out(Gtk::PositionType edge, int size) {
      GtkWindow* window = gobj();
      for (const auto [position, layer_edge] :
           {std::pair{Gtk::PositionType::TOP, GTK_LAYER_SHELL_EDGE_TOP},
            std::pair{Gtk::PositionType::BOTTOM, GTK_LAYER_SHELL_EDGE_BOTTOM},
            std::pair{Gtk::PositionType::LEFT, GTK_LAYER_SHELL_EDGE_LEFT},
            std::pair{Gtk::PositionType::RIGHT, GTK_LAYER_SHELL_EDGE_RIGHT}}) {
        const int margin = position == edge ? size : 0;
        if (gtk_layer_get_margin(window, layer_edge) != margin) {
          gtk_layer_set_margin(window, layer_edge, margin);
        }
      }
    }

  private:
    Glib::RefPtr<Gdk::Monitor> monitor_;
    std::function<void()> on_press_;
    Gtk::Box fill_;
  };

  // ---- The manager -----------------------------------------------------------------------

  struct PanelManager::Open {
    std::string id;
    Gtk::Widget* anchor = nullptr; // Cleared when the anchor is destroyed.
    Glib::RefPtr<Gdk::Monitor> monitor;
    PanelPlacement placement = PanelPlacement::NearWidget;
    std::unique_ptr<PanelWindow> window;
    std::vector<sigc::connection> connections;

    ~Open() {
      for (sigc::connection& connection : connections) {
        connection.disconnect();
      }
    }
  };

  PanelManager::PanelManager(Gtk::Application& application, bool exclusive_shield)
      : application_(application), exclusive_shield_(exclusive_shield) {
    if (const Glib::RefPtr<Gdk::Display> display = Gdk::Display::get_default()) {
      monitors_ = display->get_monitors();
      connections_.push_back(monitors_->signal_items_changed().connect([this](guint, guint, guint) {
        if (!open_) {
          return;
        }
        // MON-01: the panel's output went away; nothing is left to show it on.
        bool still_there = false;
        for (guint i = 0; i < monitors_->get_n_items(); ++i) {
          auto monitor = std::dynamic_pointer_cast<Gdk::Monitor>(monitors_->get_object(i));
          still_there = still_there || (monitor && monitor->gobj() == open_->monitor->gobj());
        }
        if (!still_there) {
          close_now();
          return;
        }
        sync_shields();
      }));
    }
  }

  PanelManager::~PanelManager() {
    for (sigc::connection& connection : connections_) {
      connection.disconnect();
    }
    closing_timer_.disconnect();
    open_.reset();
    closing_.reset();
    shields_.clear();
  }

  bool PanelManager::is_open() const { return static_cast<bool>(open_); }

  std::string PanelManager::open_id() const { return open_ ? open_->id : std::string{}; }

  bool PanelManager::is_open(std::string_view id, const Gtk::Widget* anchor) const {
    return open_ && open_->id == id && open_->anchor == anchor;
  }

  Glib::RefPtr<Gdk::Monitor> PanelManager::monitor() const {
    return open_ ? open_->monitor : Glib::RefPtr<Gdk::Monitor>{};
  }

  Gtk::Widget* PanelManager::anchor() const { return open_ ? open_->anchor : nullptr; }

  void PanelManager::set_bar_band(Gtk::PositionType edge, int size) {
    if (edge == band_edge_ && size == band_size_) {
      return;
    }
    band_edge_ = edge;
    band_size_ = std::max(size, 0);
    if (open_) {
      open_->window->set_bar_band(band_size_);
      open_->window->place();
    }
    for (const std::unique_ptr<ShieldWindow>& shield : shields_) {
      shield->leave_out(band_edge_, band_size_);
    }
  }

  void PanelManager::toggle(PanelRequest request) {
    if (is_open(request.id, request.anchor)) {
      close();
      return;
    }
    open(std::move(request));
  }

  void PanelManager::set_locked(bool locked) {
    locked_ = locked;
    if (locked_ && (open_ || closing_)) {
      close_now();
      destroy_closing();
    }
  }

  void PanelManager::open(PanelRequest request) {
    if (!request.build || locked_) {
      return;
    }
    Glib::RefPtr<Gdk::Monitor> monitor = request.monitor;
    if (!monitor && request.anchor != nullptr) {
      monitor = monitor_of(*request.anchor);
    }
    if (!monitor && request.anchor == nullptr && focused_monitor_) {
      monitor = focused_monitor_(); // IPC-02
    }
    if (!monitor && monitors_ && monitors_->get_n_items() > 0) {
      monitor = std::dynamic_pointer_cast<Gdk::Monitor>(monitors_->get_object(0));
    }
    if (!monitor) {
      kLog.warning("no output to open the {} panel on", request.id);
      return;
    }
    const PanelPlacement placement = request.anchor != nullptr ? request.placement : PanelPlacement::Centre;

    // DS-42: one at a time.
    close_now();

    Gtk::Widget* content = request.build();
    if (content == nullptr) {
      return;
    }

    auto open = std::make_unique<Open>();
    open->id = request.id;
    open->anchor = request.anchor;
    open->monitor = monitor;
    open->placement = placement;
    // Dismissal arrives from inside the panel's own event handlers; the window is only
    // destroyed later, by close()'s timer.
    open->window =
        std::make_unique<PanelWindow>(monitor, placement, request.bar_edge, request.layer_namespace, *content, [this] {
          close();
        });

    if (request.anchor != nullptr) {
      graphene_rect_t bounds;
      auto* root = dynamic_cast<Gtk::Widget*>(request.anchor->get_root());
      if (root != nullptr && gtk_widget_compute_bounds(request.anchor->gobj(), root->gobj(), &bounds) != 0) {
        const bool horizontal = is_horizontal(request.bar_edge);
        open->window->set_anchor_centre(
            horizontal ? bounds.origin.x + bounds.size.width / 2.0 : bounds.origin.y + bounds.size.height / 2.0
        );
      }
      // DS-40: the widget keeps its hover tint while its panel is open.
      request.anchor->add_css_class("open");
      Open* raw = open.get();
      // The bar can be rebuilt under an open panel (BAR-17): close with it.
      open->connections.push_back(request.anchor->signal_destroy().connect([this, raw] {
        raw->anchor = nullptr;
        close_now();
      }));
      open->connections.push_back(request.anchor->signal_unmap().connect([this] { close_now(); }));
    }

    open->window->set_bar_band(band_size_);
    open->window->place();
    open_ = std::move(open);
    sync_shields();
    open_->window->present();
    kLog.debug("opened the {} panel on {}", open_->id, monitor->get_connector().raw());
    signal_changed_.emit();
  }

  void PanelManager::close() {
    if (!open_) {
      return;
    }
    kLog.debug("closing the {} panel", open_->id);
    std::unique_ptr<Open> open = std::move(open_);
    if (open->anchor != nullptr) {
      open->anchor->remove_css_class("open");
    }
    for (sigc::connection& connection : open->connections) {
      connection.disconnect();
    }

    // Shields go at once, so the next click reaches whatever is under them. Hidden now,
    // destroyed later: this may run inside a shield's own click handler.
    for (const std::unique_ptr<ShieldWindow>& shield : shields_) {
      shield->set_visible(false);
    }

    destroy_closing();
    closing_ = std::move(open->window);
    closing_->conceal();
    closing_timer_ = Glib::signal_timeout().connect(
        [this] {
          destroy_closing();
          return false;
        },
        animations_enabled() ? tokens::motion_popup_ms : 0
    );
    signal_changed_.emit();
  }

  // Closes without the animation, for an anchor or an output that is going away.
  void PanelManager::close_now() {
    if (!open_) {
      return;
    }
    close();
    destroy_closing();
  }

  void PanelManager::destroy_closing() {
    closing_timer_.disconnect();
    closing_.reset();
    if (!open_) {
      shields_.clear();
    }
  }

  // One shield per output while a panel is open; the scrim only behind a centred one.
  void PanelManager::sync_shields() {
    if (!open_ || !monitors_) {
      shields_.clear();
      return;
    }
    std::vector<Glib::RefPtr<Gdk::Monitor>> present;
    for (guint i = 0; i < monitors_->get_n_items(); ++i) {
      if (auto monitor = std::dynamic_pointer_cast<Gdk::Monitor>(monitors_->get_object(i))) {
        present.push_back(std::move(monitor));
      }
    }
    std::erase_if(shields_, [&present](const std::unique_ptr<ShieldWindow>& shield) {
      return std::ranges::none_of(present, [&shield](const Glib::RefPtr<Gdk::Monitor>& monitor) {
        return monitor->gobj() == shield->monitor()->gobj();
      });
    });
    for (const Glib::RefPtr<Gdk::Monitor>& monitor : present) {
      const bool has_shield = std::ranges::any_of(shields_, [&monitor](const std::unique_ptr<ShieldWindow>& shield) {
        return shield->monitor()->gobj() == monitor->gobj();
      });
      if (has_shield) {
        continue;
      }
      const bool scrim = open_->placement == PanelPlacement::Centre && monitor->gobj() == open_->monitor->gobj();
      auto shield = std::make_unique<ShieldWindow>(monitor, exclusive_shield_, scrim, [this] {
        // Deferred: this runs inside the shield's own handler.
        Glib::signal_idle().connect_once([this] { close(); });
      });
      shield->leave_out(band_edge_, band_size_);
      shield->present();
      kLog.debug("click shield on {}", monitor->get_connector().raw());
      shields_.push_back(std::move(shield));
    }
  }

} // namespace shelly::ui
