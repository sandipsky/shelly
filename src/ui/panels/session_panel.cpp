#include "ui/panels/session_panel.hpp"

#include "core/glyphs.hpp"
#include "core/tokens.hpp"
#include "ui/components/empty_state.hpp"
#include "ui/components/icon.hpp"
#include "ui/components/tooltip.hpp"

#include <algorithm>
#include <glibmm/main.h>
#include <gtkmm/eventcontrollerkey.h>
#include <gtkmm/grid.h>
#include <gtkmm/label.h>
#include <string>

namespace shelly::ui {

  namespace {

    using services::SessionAction;

    // SES-03 "Multiple rows": the reference's default of three per row (point 9).
    constexpr int kMultipleRowColumns = 3;

  } // namespace

  SessionPanel::SessionPanel(config::Store& config, services::SessionService& session, std::function<void()> close)
      : config_(config), session_(session), close_(std::move(close)), body_(Gtk::Orientation::VERTICAL, 0) {
    add_css_class("shelly-session-panel");
    add(body_);

    // The panel holds the keyboard itself: no button takes focus, so nothing is
    // selected until an arrow key is pressed (docs/parity/session.md, point 7).
    set_focusable(true);
    const auto keys = Gtk::EventControllerKey::create();
    keys->signal_key_pressed().connect(
        [this](guint keyval, guint, Gdk::ModifierType) {
          switch (keyval) {
          case GDK_KEY_Left:
          case GDK_KEY_KP_Left:
            move(-1, 0);
            return true;
          case GDK_KEY_Right:
          case GDK_KEY_KP_Right:
            move(1, 0);
            return true;
          case GDK_KEY_Up:
          case GDK_KEY_KP_Up:
            move(0, -1);
            return true;
          case GDK_KEY_Down:
          case GDK_KEY_KP_Down:
            move(0, 1);
            return true;
          case GDK_KEY_Return:
          case GDK_KEY_KP_Enter:
          case GDK_KEY_space:
          case GDK_KEY_KP_Space:
            if (selected_ >= 0 && selected_ < static_cast<int>(entries_.size())) {
              const Entry& entry = entries_[static_cast<std::size_t>(selected_)];
              if (entry.button->get_sensitive()) {
                activate(entry.action);
              }
            }
            return true;
          default:
            return false;
          }
        },
        false
    );
    add_controller(keys);
    connections_.push_back(signal_map().connect([this] { grab_focus(); }));

    for (const char* key :
         {"widget.session.actions", "widget.session.hidden_actions", "widget.session.display",
          "widget.session.grid_rows", "lockscreen.enabled"}) {
      connections_.push_back(config_.connect(key, [this] { rebuild(); }));
    }
    connections_.push_back(session_.signal_changed().connect([this] { refresh_availability(); }));
    session_.refresh();
    rebuild();
  }

  SessionPanel::~SessionPanel() {
    for (sigc::connection& connection : connections_) {
      connection.disconnect();
    }
  }

  void SessionPanel::rebuild() {
    const config::Snapshot& settings = config_.snapshot();
    const std::vector<std::string> hidden = settings.get_list("widget.session.hidden_actions");
    std::vector<SessionAction> actions;
    for (const std::string& id : settings.get_list("widget.session.actions")) {
      const std::optional<SessionAction> action = services::session_action_from_id(id);
      // Lock leaves the panel while the lock screen is off (docs/parity/session.md, point 5).
      if (action && std::ranges::find(hidden, id) == hidden.end() && !session_.hidden(*action)) {
        actions.push_back(*action);
      }
    }
    grid_ = settings.get_string("widget.session.display") != "list";
    const int count = static_cast<int>(actions.size());
    columns_ = !grid_ ? 1
        : settings.get_string("widget.session.grid_rows") == "multiple"
        ? std::min(kMultipleRowColumns, std::max(count, 1))
        : std::max(count, 1);

    const std::optional<SessionAction> previous = selected_ >= 0 && selected_ < static_cast<int>(entries_.size())
        ? std::optional<SessionAction>{entries_[static_cast<std::size_t>(selected_)].action}
        : std::nullopt;
    entries_.clear();
    selected_ = -1;
    while (Gtk::Widget* child = body_.get_first_child()) {
      body_.remove(*child);
    }

    if (actions.empty()) {
      body_.append(*Gtk::make_managed<EmptyState>(
          glyphs::glyph("power"), "No session actions", "Choose them in Settings, under Bar › Widgets › Session."
      ));
      return;
    }

    auto* grid = Gtk::make_managed<Gtk::Grid>();
    grid->add_css_class(grid_ ? "shelly-session-grid" : "shelly-session-list");
    grid->set_row_spacing(grid_ ? tokens::space_3 : tokens::space_1);
    grid->set_column_spacing(tokens::space_3);
    grid->set_row_homogeneous(grid_);
    grid->set_column_homogeneous(grid_);
    for (int index = 0; index < count; ++index) {
      const SessionAction action = actions[static_cast<std::size_t>(index)];
      auto* button = Gtk::make_managed<Gtk::Button>();
      button->add_css_class(grid_ ? "shelly-session-tile" : "shelly-session-row");
      // The one action that ends everything is marked (docs/parity/session.md, point 11).
      if (action == SessionAction::Shutdown) {
        button->add_css_class("destructive");
      }
      button->set_focusable(false);
      auto* content = Gtk::make_managed<Gtk::Box>(
          grid_ ? Gtk::Orientation::VERTICAL : Gtk::Orientation::HORIZONTAL, grid_ ? tokens::space_2 : tokens::space_3
      );
      content->set_halign(grid_ ? Gtk::Align::CENTER : Gtk::Align::START);
      content->set_valign(Gtk::Align::CENTER);
      auto* icon =
          Gtk::make_managed<Icon>(services::session_action_glyph(action), grid_ ? IconSize::Large : IconSize::Panel);
      icon->set_halign(Gtk::Align::CENTER);
      content->append(*icon);
      auto* label = Gtk::make_managed<Gtk::Label>(std::string{services::session_action_label(action)});
      label->set_ellipsize(Pango::EllipsizeMode::END);
      content->append(*label);
      button->set_child(*content);
      button->signal_clicked().connect([this, action] { activate(action); });
      grid->attach(*button, index % columns_, index / columns_);
      entries_.push_back(Entry{action, button});
    }
    body_.append(*grid);
    refresh_availability();

    if (previous) {
      for (std::size_t index = 0; index < entries_.size(); ++index) {
        if (entries_[index].action == *previous) {
          select(static_cast<int>(index));
        }
      }
    }
  }

  void SessionPanel::refresh_availability() {
    for (std::size_t index = 0; index < entries_.size(); ++index) {
      const Entry& entry = entries_[index];
      const std::optional<std::string> reason = session_.unavailable_reason(entry.action);
      entry.button->set_sensitive(!reason);
      if (reason) {
        set_tooltip(*entry.button, *reason);
      } else {
        clear_tooltip(*entry.button);
      }
      if (reason && static_cast<int>(index) == selected_) {
        select(-1);
      }
    }
  }

  // SES-07; docs/parity/session.md, points 7 and 10. No wrap; an action that cannot run
  // is passed over.
  void SessionPanel::move(int dx, int dy) {
    const int count = static_cast<int>(entries_.size());
    if (count == 0) {
      return;
    }
    const auto usable = [this](int index) { return entries_[static_cast<std::size_t>(index)].button->get_sensitive(); };
    if (selected_ < 0) {
      // The first press: Right and Down from the start, Left and Up from the end.
      const bool forward = dx > 0 || dy > 0;
      for (int step = 0; step < count; ++step) {
        const int index = forward ? step : count - 1 - step;
        if (usable(index)) {
          select(index);
          return;
        }
      }
      return;
    }
    // In a list every arrow moves by one; in a grid Up and Down move by a row.
    const int stride = !grid_ ? 1 : (dy != 0 ? columns_ : 1);
    const int direction = (dx + dy) > 0 ? 1 : -1;
    for (int index = selected_ + direction * stride; index >= 0 && index < count; index += direction * stride) {
      if (usable(index)) {
        select(index);
        return;
      }
    }
  }

  void SessionPanel::select(int index) {
    if (selected_ >= 0 && selected_ < static_cast<int>(entries_.size())) {
      entries_[static_cast<std::size_t>(selected_)].button->remove_css_class("selected");
    }
    selected_ = index;
    if (selected_ >= 0 && selected_ < static_cast<int>(entries_.size())) {
      entries_[static_cast<std::size_t>(selected_)].button->add_css_class("selected");
    }
  }

  // SES-06: at once, no confirmation. The panel goes first; the action runs on the next
  // turn of the main loop, once however often it is pressed (docs/parity/session.md).
  void SessionPanel::activate(SessionAction action) {
    if (done_ || session_.unavailable_reason(action)) {
      return;
    }
    done_ = true;
    services::SessionService& session = session_;
    close_();
    Glib::signal_idle().connect_once([&session, action] { session.run(action); });
  }

} // namespace shelly::ui
