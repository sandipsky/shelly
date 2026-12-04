#include "ui/osd/osd_manager.hpp"

#include "core/log.hpp"
#include "core/tokens.hpp"
#include "ui/components/icon.hpp"
#include "ui/components/progress_bar.hpp"
#include "ui/components/stylesheet.hpp"
#include "ui/notifications/notification_ui.hpp"

#include <algorithm>
#include <cairo.h>
#include <cmath>
#include <format>
#include <gdkmm/display.h>
#include <gdkmm/surface.h>
#include <glibmm/main.h>
#include <gtk4-layer-shell.h>
#include <gtkmm/box.h>
#include <gtkmm/label.h>
#include <gtkmm/settings.h>
#include <gtkmm/window.h>
#include <set>

namespace shelly::ui {

  namespace {

    constexpr log::Domain kLog{"osd"};

    // ARCH-25: compositor rules are written against this.
    constexpr const char* kNamespace = "shelly-osd";
    // Room around the card for its shadow, as toasts and panels.
    constexpr int kShadowBleed = tokens::space_8;

    bool animations_enabled() {
      const Glib::RefPtr<Gtk::Settings> settings = Gtk::Settings::get_default();
      return !settings || settings->property_gtk_enable_animations().get_value();
    }

    std::int64_t now_ms() { return g_get_monotonic_time() / 1000; }

    osd::AudioTracker::Device device_of(const services::AudioDevice& device) {
      return osd::AudioTracker::Device{device.present, device.id,    device.label,
                                       device.level,   device.muted, device.headphones};
    }

    // How a position anchors (docs/parity/osd.md, "Surface").
    struct Anchors {
      bool top = false;
      bool bottom = false;
      bool left = false;
      bool right = false;
    };

    Anchors anchors_of(std::string_view position) {
      Anchors a;
      if (position == "center") {
        return a;
      }
      a.top = position.starts_with("top_");
      a.bottom = position.starts_with("bottom_");
      a.left = position.ends_with("_left");
      a.right = position.ends_with("_right");
      return a;
    }

    const char* slide_class(std::string_view position) {
      if (position.ends_with("_left")) {
        return "from-left";
      }
      if (position.ends_with("_right")) {
        return "from-right";
      }
      if (position == "bottom_center") {
        return "from-bottom";
      }
      return "from-top";
    }

  } // namespace

  // ---- One output's surface -------------------------------------------------------------------------

  class OsdManager::OsdWindow : public Gtk::Window {
  public:
    struct Layout {
      std::string position;
      bool vertical = false;
      bool level = false;
      double scale = 1.0;
      int offset_x = 0;
      int offset_y = 0;
    };

    OsdWindow(const Glib::RefPtr<Gdk::Monitor>& monitor, const Layout& layout)
        : card_(layout.vertical ? Gtk::Orientation::VERTICAL : Gtk::Orientation::HORIZONTAL, tokens::space_3),
          icon_(glyphs::glyph("volume"), IconSize::Large) {
      add_css_class(kRootClass);
      add_css_class("shelly-osd-surface");
      add_css_class(slide_class(layout.position));
      set_decorated(false);
      set_title("Shelly OSD");
      set_can_target(false);

      GtkWindow* window = gobj();
      gtk_layer_init_for_window(window);
      gtk_layer_set_namespace(window, kNamespace);
      gtk_layer_set_layer(window, GTK_LAYER_SHELL_LAYER_OVERLAY);
      gtk_layer_set_monitor(window, monitor->gobj());
      gtk_layer_set_keyboard_mode(window, GTK_LAYER_SHELL_KEYBOARD_MODE_NONE);
      // Centred, it ignores the space bars reserve (the reference's −1).
      gtk_layer_set_exclusive_zone(window, layout.position == "center" ? -1 : 0);

      const Anchors anchors = anchors_of(layout.position);
      gtk_layer_set_anchor(window, GTK_LAYER_SHELL_EDGE_TOP, anchors.top ? TRUE : FALSE);
      gtk_layer_set_anchor(window, GTK_LAYER_SHELL_EDGE_BOTTOM, anchors.bottom ? TRUE : FALSE);
      gtk_layer_set_anchor(window, GTK_LAYER_SHELL_EDGE_LEFT, anchors.left ? TRUE : FALSE);
      gtk_layer_set_anchor(window, GTK_LAYER_SHELL_EDGE_RIGHT, anchors.right ? TRUE : FALSE);

      // The card sits offset_x and offset_y from the edges it is anchored to: room for
      // the shadow inside the surface, the rest as layer margins.
      const auto split = [](int offset) {
        const int margin = std::max(0, offset - kShadowBleed);
        return std::pair{margin, offset - margin};
      };
      const auto [margin_y, pad_y] = split(layout.offset_y);
      const auto [margin_x, pad_x] = split(layout.offset_x);
      gtk_layer_set_margin(window, GTK_LAYER_SHELL_EDGE_TOP, anchors.top ? margin_y : 0);
      gtk_layer_set_margin(window, GTK_LAYER_SHELL_EDGE_BOTTOM, anchors.bottom ? margin_y : 0);
      gtk_layer_set_margin(window, GTK_LAYER_SHELL_EDGE_LEFT, anchors.left ? margin_x : 0);
      gtk_layer_set_margin(window, GTK_LAYER_SHELL_EDGE_RIGHT, anchors.right ? margin_x : 0);
      frame_.set_margin_top(anchors.top ? pad_y : kShadowBleed);
      frame_.set_margin_bottom(anchors.bottom ? pad_y : kShadowBleed);
      frame_.set_margin_start(anchors.left ? pad_x : kShadowBleed);
      frame_.set_margin_end(anchors.right ? pad_x : kShadowBleed);

      // DESIGN.md: a Panel-like card holding a 24 px glyph, a 4 px bar and the value.
      card_.add_css_class("shelly-osd");
      card_.add_css_class("concealed");
      const auto scaled = [&layout](int pixels) { return static_cast<int>(std::lround(pixels * layout.scale)); };
      if (layout.vertical) {
        card_.set_size_request(scaled(tokens::osd_vertical_width), scaled(tokens::osd_width));
      } else {
        card_.set_size_request(scaled(tokens::osd_width), scaled(tokens::osd_thickness));
      }
      icon_.add_css_class("shelly-osd-glyph");
      icon_.set_halign(Gtk::Align::CENTER);
      icon_.set_valign(Gtk::Align::CENTER);
      card_.append(icon_);
      if (layout.level) {
        bar_.add_css_class("shelly-osd-bar");
        if (layout.vertical) {
          bar_.set_orientation(Gtk::Orientation::VERTICAL);
          bar_.set_inverted(true); // Fills from the bottom.
          bar_.set_hexpand(false);
          bar_.set_vexpand(true);
          bar_.set_valign(Gtk::Align::FILL); // The component centres itself for a horizontal bar.
          bar_.set_halign(Gtk::Align::CENTER);
        }
        card_.append(bar_);
      }
      value_.add_css_class("shelly-osd-value");
      if (layout.level) {
        // Tabular figures, as wide as "100 %": nothing moves as the level changes (DS-04).
        value_.add_css_class("shelly-numeric");
        value_.set_width_chars(5);
        value_.set_xalign(layout.vertical ? 0.5F : 1.0F);
      } else {
        // A text OSD: glyph and text centred as a pair (both halves take the same spare
        // room), the text cut short with an ellipsis.
        icon_.set_hexpand(true);
        icon_.set_halign(Gtk::Align::END);
        value_.set_ellipsize(Pango::EllipsizeMode::END);
        value_.set_hexpand(true);
        value_.set_halign(Gtk::Align::START);
        value_.set_xalign(0.0F);
      }
      card_.append(value_);
      frame_.append(card_);
      set_child(frame_);

      // Never takes a click (docs/parity/osd.md, "Surface").
      signal_realize().connect([this] {
        if (const Glib::RefPtr<Gdk::Surface> surface = get_surface()) {
          clear_input();
          layout_ = surface->signal_layout().connect([this](int, int) { clear_input(); });
        }
      });
    }

    ~OsdWindow() override {
      layout_.disconnect();
      if (gobj() == nullptr) {
        return;
      }
      if (reveal_tick_ != 0) {
        remove_tick_callback(reveal_tick_);
      }
      unset_child();
    }

    OsdWindow(const OsdWindow&) = delete;
    OsdWindow& operator=(const OsdWindow&) = delete;

    void set_content(const osd::Content& content) {
      icon_.set_glyph(content.glyph);
      value_.set_text(content.text);
      if (content.level) {
        bar_.set_fraction(*content.level);
      }
      card_.remove_css_class("inactive");
      card_.remove_css_class("over-limit");
      if (content.over_limit) {
        card_.add_css_class("over-limit");
      } else if (content.inactive) {
        card_.add_css_class("inactive");
      }
    }

    [[nodiscard]] bool shown() const { return shown_; }

    // Fades and slides in; the concealed state is drawn once first.
    void reveal() {
      shown_ = true;
      if (!animations_enabled()) {
        card_.remove_css_class("concealed");
        return;
      }
      if (reveal_tick_ != 0) {
        return;
      }
      int frames = 0;
      reveal_tick_ = add_tick_callback([this, frames](const Glib::RefPtr<Gdk::FrameClock>&) mutable {
        if (++frames < 2) {
          return true;
        }
        card_.remove_css_class("concealed");
        reveal_tick_ = 0;
        return false;
      });
    }

    void conceal() {
      shown_ = false;
      card_.add_css_class("concealed");
    }

  private:
    void clear_input() {
      if (const Glib::RefPtr<Gdk::Surface> surface = get_surface()) {
        cairo_region_t* empty = cairo_region_create();
        gdk_surface_set_input_region(surface->gobj(), empty);
        cairo_region_destroy(empty);
      }
    }

    Gtk::Box frame_;
    Gtk::Box card_;
    Icon icon_;
    ProgressBar bar_;
    Gtk::Label value_;
    bool shown_ = false;
    guint reveal_tick_ = 0;
    sigc::connection layout_;
  };

  // ---- The manager ------------------------------------------------------------------------------------

  OsdManager::OsdManager(config::Store& config, compositor::Backend& compositor, Sources sources)
      : config_(config), compositor_(compositor), sources_(sources) {
    apply_style();
    for (const char* key :
         {"osd.scale", "osd.background_opacity", "osd.border", "osd.border_color", "osd.border_width"}) {
      connections_.push_back(config_.connect(key, [this] { apply_style(); }));
    }
    for (const char* key : {"osd.enabled", "osd.kinds.lock_keys"}) {
      connections_.push_back(config_.connect(key, [this] { sync_lock_keys(); }));
    }
    connections_.push_back(config_.connect("osd.enabled", [this] {
      if (!config_.snapshot().get_bool("osd.enabled")) {
        close_windows(); // Off shows nothing at once.
      }
    }));

    // OSD-04: whatever changed, whoever changed it. Each tracker takes the first value
    // as its baseline.
    connections_.push_back(sources_.audio.signal_changed().connect([this] { on_audio(); }));
    connections_.push_back(sources_.audio.signal_preview().connect([this](services::AudioService::Direction d) {
      on_audio_preview(d);
    }));
    connections_.push_back(sources_.brightness.signal_changed().connect([this] { on_brightness(); }));
    const auto on_bluetooth = [this](bool initial) {
      if (!sources_.bluetooth.available()) {
        bluetooth_.reset();
        return;
      }
      const bool powered = sources_.bluetooth.adapter().powered;
      if (bluetooth_.update(powered) && !initial) {
        show(osd::bluetooth_content(powered));
      }
    };
    connections_.push_back(sources_.bluetooth.signal_changed().connect([on_bluetooth] { on_bluetooth(false); }));
    const auto on_profile = [this](bool initial) {
      const std::string& active = sources_.power_profiles.active();
      if (!sources_.power_profiles.available() || active.empty()) {
        profile_.reset();
        return;
      }
      if (profile_.update(active) && !initial) {
        show(osd::power_profile_content(active));
      }
    };
    connections_.push_back(sources_.power_profiles.signal_changed().connect([on_profile] { on_profile(false); }));
    const auto on_dnd = [this](bool initial) {
      const bool dnd = sources_.notifications.dnd();
      if (dnd_.update(dnd) && !initial) {
        show(osd::dnd_content(dnd));
      }
    };
    connections_.push_back(sources_.notifications.signal_state().connect([on_dnd] { on_dnd(false); }));
    // Night light: its explicit toggles, never the schedule (docs/parity/nightlight.md).
    connections_.push_back(sources_.night_light.signal_toggled().connect([this] {
      show(
          osd::night_light_content(
              sources_.night_light.enabled(), sources_.night_light.forced(), sources_.night_light.night()
          )
      );
    }));
    connections_.push_back(sources_.lock_keys.signal_changed().connect([this] {
      if (const std::optional<osd::Content> content = lock_keys_.update(sources_.lock_keys.state())) {
        show(*content);
      }
    }));
    if (const Glib::RefPtr<Gdk::Display> display = Gdk::Display::get_default()) {
      // MON-04: an output that comes or goes while it shows.
      connections_.push_back(display->get_monitors()->signal_items_changed().connect([this](guint, guint, guint) {
        if (!windows_.empty() && content_) {
          const osd::Content content = *content_;
          close_windows();
          show(content);
        }
      }));
    }

    on_audio();
    on_brightness();
    on_bluetooth(true);
    on_profile(true);
    on_dnd(true);
    sync_lock_keys();
  }

  OsdManager::~OsdManager() {
    for (sigc::connection& connection : connections_) {
      connection.disconnect();
    }
    hide_timer_.disconnect();
    close_timer_.disconnect();
    for (auto& [connector, window] : windows_) {
      window->close();
    }
  }

  bool OsdManager::kind_enabled(osd::Kind kind) const {
    const config::Snapshot& s = config_.snapshot();
    if (!s.get_bool("osd.enabled")) {
      return false;
    }
    if ((kind == osd::Kind::VolumeOutput || kind == osd::Kind::VolumeInput) && !s.get_bool("osd.kinds.volume")) {
      return false;
    }
    return s.get_bool(std::format("osd.kinds.{}", osd::kind_key(kind)));
  }

  // OSD-01: size, fill and border reach the stylesheet as values on the card class.
  void OsdManager::apply_style() {
    const config::Snapshot& s = config_.snapshot();
    const double scale = s.get_number("osd.scale");
    const double border = s.get_bool("osd.border") ? std::max(0.0, s.get_number("osd.border_width")) * scale : 0.0;
    set_runtime_css(
        "osd",
        std::format(
            ".shelly-osd {{ --shelly-osd-scale: {}; background-color: {}; border-color: {}; border-width: {}px; }}",
            scale, notification_ui::css_color("surface", s.get_number("osd.background_opacity")),
            notification_ui::css_color(s.get_string("osd.border_color")), border
        )
    );
  }

  // NFR-02: the lock-key LEDs are read only while their OSD can show.
  void OsdManager::sync_lock_keys() {
    const config::Snapshot& s = config_.snapshot();
    const bool active = s.get_bool("osd.enabled") && s.get_bool("osd.kinds.lock_keys");
    if (!active) {
      lock_keys_.reset();
    }
    sources_.lock_keys.set_active(active);
  }

  void OsdManager::on_audio() {
    services::AudioService& audio = sources_.audio;
    if (!audio.available()) {
      audio_.set_connected(false, now_ms());
      return;
    }
    audio_.set_connected(true, now_ms());
    if (const std::optional<osd::Content> content =
            audio_.update(device_of(audio.output()), device_of(audio.input()), now_ms())) {
      show(*content);
    }
  }

  void OsdManager::on_audio_preview(services::AudioService::Direction direction) {
    const bool input = direction == services::AudioService::Direction::Input;
    if (const std::optional<osd::Content> content =
            audio_.preview(input, device_of(sources_.audio.device(direction)), now_ms())) {
      show(*content);
    }
  }

  void OsdManager::on_brightness() {
    std::map<std::string, double> levels;
    for (const Glib::RefPtr<Gdk::Monitor>& monitor : notification_ui::all_monitors()) {
      const std::string connector = monitor->get_connector().raw();
      if (const std::optional<double> level = sources_.brightness.level(connector)) {
        levels.emplace(connector, *level);
      }
    }
    if (const std::optional<osd::Content> content = brightness_.update(levels)) {
      show(*content);
    }
  }

  void OsdManager::set_suppressed(bool suppressed) {
    suppressed_ = suppressed;
    if (suppressed_) {
      close_windows();
      content_.reset();
    }
  }

  void OsdManager::show(const osd::Content& content) {
    if (suppressed_ || !kind_enabled(content.kind)) {
      return;
    }
    const config::Snapshot& s = config_.snapshot();
    OsdWindow::Layout layout;
    layout.level = content.level.has_value();
    // Text OSDs stay horizontal (docs/parity/osd.md, Settings).
    layout.vertical = layout.level && s.get_string("osd.orientation") == "vertical";
    layout.position = s.get_string(layout.vertical ? "osd.position_vertical" : "osd.position");
    layout.scale = s.get_number("osd.scale");
    layout.offset_x = static_cast<int>(s.get_int("osd.offset_x"));
    layout.offset_y = static_cast<int>(s.get_int("osd.offset_y"));
    const bool follow = s.get_bool("osd.follow_focused_output");
    const std::vector<std::string>& selectors = s.get_list("osd.monitors");

    std::string shape = std::format(
        "{}|{}|{}|{}|{}|{}|{}", layout.position, layout.vertical, layout.level, layout.scale, layout.offset_x,
        layout.offset_y, follow
    );
    for (const std::string& selector : selectors) {
      shape += "|" + selector;
    }
    if (shape != shape_) {
      close_windows(); // A new shape is a new surface (the reference rebuilds too).
      shape_ = std::move(shape);
    }
    close_timer_.disconnect();
    content_ = content;

    // Where it shows: the focused output, chosen while nothing shows, or the selection.
    std::vector<Glib::RefPtr<Gdk::Monitor>> monitors;
    if (follow) {
      if (target_.empty() || !notification_ui::monitor_named(target_)) {
        target_ = compositor_.focused_output();
        if (target_.empty() || !notification_ui::monitor_named(target_)) {
          const auto all = notification_ui::all_monitors();
          target_ = all.empty() ? std::string{} : all.front()->get_connector().raw();
        }
      }
      if (const Glib::RefPtr<Gdk::Monitor> monitor = notification_ui::monitor_named(target_)) {
        monitors.push_back(monitor);
      }
    } else {
      monitors = notification_ui::selected_monitors(selectors);
    }
    std::set<std::string> wanted;
    for (const Glib::RefPtr<Gdk::Monitor>& monitor : monitors) {
      const std::string connector = monitor->get_connector().raw();
      wanted.insert(connector);
      auto found = windows_.find(connector);
      if (found == windows_.end()) {
        auto window = std::make_unique<OsdWindow>(monitor, layout);
        window->present();
        found = windows_.emplace(connector, std::move(window)).first;
      }
      found->second->set_content(content);
      if (!found->second->shown()) {
        found->second->reveal();
      }
    }
    for (auto it = windows_.begin(); it != windows_.end();) {
      if (!wanted.contains(it->first)) {
        it->second->close();
        it = windows_.erase(it);
      } else {
        ++it;
      }
    }

    // Every change holds it up for the whole delay again.
    hide_timer_.disconnect();
    hide_timer_ = Glib::signal_timeout().connect(
        [this] {
          hide();
          return false;
        },
        static_cast<unsigned int>(s.get_int("osd.hide_delay_ms"))
    );
  }

  void OsdManager::hide() {
    for (auto& [connector, window] : windows_) {
      window->conceal();
    }
    close_timer_ = Glib::signal_timeout().connect(
        [this] {
          close_windows();
          return false;
        },
        animations_enabled() ? tokens::motion_popup_ms : 0
    );
  }

  void OsdManager::close_windows() {
    hide_timer_.disconnect();
    close_timer_.disconnect();
    for (auto& [connector, window] : windows_) {
      window->close();
    }
    windows_.clear();
    target_.clear();
  }

} // namespace shelly::ui
