#include "settings/session_actions_editor.hpp"

#include "core/config/snapshot.hpp"
#include "core/tokens.hpp"
#include "services/session_service.hpp"
#include "ui/components/icon.hpp"

#include <algorithm>
#include <glibmm/main.h>
#include <gtkmm/label.h>

namespace shelly::settings {

  namespace {

    constexpr const char* kActionsKey = "widget.session.actions";
    constexpr const char* kHiddenKey = "widget.session.hidden_actions";

  } // namespace

  SessionActionsEditor::SessionActionsEditor(Context& context)
      : Gtk::Box(Gtk::Orientation::VERTICAL, 0), context_(context) {
    add_css_class("shelly-settings-session-actions");
    list_.set_placeholder("No actions");
    // A move is written once the list has settled.
    list_.signal_changed().connect([this] {
      if (!commit_idle_.connected()) {
        commit_idle_ = Glib::signal_idle().connect([this] {
          commit_order();
          return false;
        });
      }
    });
    append(list_);

    connections_.push_back(context_.store.connect(kActionsKey, [this] {
      if (!commit_idle_.connected() && list_.ids() != context_.store.snapshot().get_list(kActionsKey)) {
        rebuild();
      }
    }));
    connections_.push_back(context_.store.connect(kHiddenKey, [this] { refresh_eyes(); }));
    rebuild();
  }

  SessionActionsEditor::~SessionActionsEditor() {
    for (sigc::connection& connection : connections_) {
      connection.disconnect();
    }
    if (commit_idle_.connected()) {
      commit_idle_.disconnect();
      commit_order(); // A move made just before the window closed is still written.
    }
  }

  void SessionActionsEditor::rebuild() {
    list_.remove_all_rows();
    eyes_.clear();
    bodies_.clear();
    for (const std::string& id : context_.store.snapshot().get_list(kActionsKey)) {
      const std::optional<services::SessionAction> action = services::session_action_from_id(id);
      if (!action) {
        continue;
      }
      auto* row = Gtk::make_managed<Gtk::Box>(Gtk::Orientation::HORIZONTAL, tokens::space_2);
      row->add_css_class("shelly-settings-widget-row");
      auto* body = Gtk::make_managed<Gtk::Box>(Gtk::Orientation::HORIZONTAL, tokens::space_2);
      body->set_hexpand(true);
      body->append(*Gtk::make_managed<ui::Icon>(services::session_action_glyph(*action), ui::IconSize::Panel));
      auto* name = Gtk::make_managed<Gtk::Label>(std::string{services::session_action_label(*action)});
      name->set_xalign(0.0F);
      name->set_hexpand(true);
      name->set_ellipsize(Pango::EllipsizeMode::END);
      body->append(*name);
      row->append(*body);
      auto* eye =
          Gtk::make_managed<ui::IconButton>(glyphs::glyph("eye"), "Hide from the panel", ui::IconButton::Size::Small);
      eye->signal_clicked().connect([this, id] {
        std::vector<std::string> hidden = context_.store.snapshot().get_list(kHiddenKey);
        if (std::ranges::find(hidden, id) != hidden.end()) {
          std::erase(hidden, id);
        } else {
          hidden.push_back(id);
        }
        context_.store.set(kHiddenKey, config::Value{hidden});
      });
      row->append(*eye);
      list_.append_row(id, *row);
      eyes_[id] = eye;
      bodies_[id] = body;
    }
    refresh_eyes();
  }

  void SessionActionsEditor::refresh_eyes() {
    const std::vector<std::string> hidden = context_.store.snapshot().get_list(kHiddenKey);
    for (const auto& [id, eye] : eyes_) {
      const bool shown = std::ranges::find(hidden, id) == hidden.end();
      eye->set_glyph(shown ? glyphs::glyph("eye") : glyphs::glyph("eye-off"));
      eye->set_name_text(shown ? "Hide from the panel" : "Show in the panel");
      Gtk::Widget* body = bodies_[id];
      if (shown) {
        body->remove_css_class("shelly-settings-dimmed");
      } else {
        body->add_css_class("shelly-settings-dimmed");
      }
    }
  }

  void SessionActionsEditor::commit_order() {
    commit_idle_.disconnect();
    const std::vector<std::string> ids = list_.ids();
    if (ids != context_.store.snapshot().get_list(kActionsKey)
        && !context_.store.set(kActionsKey, config::Value{ids})) {
      rebuild(); // Refused: show what is really in effect.
    }
  }

} // namespace shelly::settings
