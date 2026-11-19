#include "settings/settings_page.hpp"

#include "core/glyphs.hpp"
#include "core/tokens.hpp"
#include "settings/filters_editor.hpp"
#include "settings/launcher_icon_picker.hpp"
#include "settings/layout.hpp"
#include "settings/location_picker.hpp"
#include "settings/monitor_folders_editor.hpp"
#include "settings/monitors_editor.hpp"
#include "settings/night_light_schedule_row.hpp"
#include "settings/pages.hpp"
#include "settings/session_actions_editor.hpp"
#include "settings/setting_row.hpp"
#include "settings/wallpaper_picker_row.hpp"
#include "settings/widget_editor.hpp"
#include "ui/components/card.hpp"
#include "ui/components/empty_state.hpp"
#include "ui/components/icon_button.hpp"

#include <algorithm>
#include <format>
#include <glibmm/main.h>
#include <gtkmm/eventcontrollerkey.h>
#include <gtkmm/label.h>
#include <vector>

namespace shelly::settings {

  namespace {

    // How many frames reveal() waits for a page that has just been shown to be laid out.
    constexpr int kRevealAttempts = 30;

    constexpr std::string_view kWidgetsGroup = "Widgets";
    constexpr std::string_view kFilterOrderKey = "notification.filter_order";

    // A setting edited by a bespoke editor inside its group, or nothing (Control::Custom
    // settings without one are edited elsewhere: the lanes, the eyes, the place search).
    Gtk::Widget* make_custom_editor(Context& context, const config::Setting& setting) {
      if (setting.key == "widget.launcher.icon") {
        return Gtk::make_managed<LauncherIconPicker>(context); // LW-02
      }
      if (setting.key == "widget.session.actions") {
        return Gtk::make_managed<SessionActionsEditor>(context); // SES-01, with hidden_actions
      }
      if (setting.key == "notification.monitors"
          || setting.key == "osd.monitors"
          || setting.key == "lockscreen.monitors") {
        return Gtk::make_managed<MonitorsEditor>(context, setting.key); // NOT-02, OSD-01, LOCK-07
      }
      if (setting.key == kFilterOrderKey) {
        return Gtk::make_managed<FiltersEditor>(context); // NOT-07, with every notification.filter.<name>
      }
      if (setting.key == "wallpaper.monitor.<name>.directory") {
        return Gtk::make_managed<MonitorFoldersEditor>(context); // WALL-02, every wallpaper.monitor.<name>
      }
      return nullptr;
    }

  } // namespace

  SettingsPage::SettingsPage(Context& context, Location location)
      : Gtk::Box(Gtk::Orientation::VERTICAL, 0), context_(context), location_(std::move(location)) {
    add_css_class("shelly-settings-page");

    // Managed: the clamp owns it.
    content_ = Gtk::make_managed<Gtk::Box>(Gtk::Orientation::VERTICAL, tokens::space_6);
    content_->add_css_class("shelly-settings-page-content");
    build_header();
    build_groups();

    scroll_.set_child(*Gtk::make_managed<Clamp>(*content_, tokens::settings_content_max_width));
    scroll_.set_hexpand(true);
    scroll_.set_vexpand(true);
    scroll_.enable_drag_autoscroll(); // SET-32: dragging a widget near an edge scrolls the page.
    append(scroll_);
  }

  SettingsPage::~SettingsPage() {
    if (reveal_tick_ != 0) {
      remove_tick_callback(reveal_tick_);
    }
    stop_highlight();
  }

  void SettingsPage::build_header() {
    if (location_.subpage.empty()) {
      auto* title = Gtk::make_managed<Gtk::Label>(std::string{config::page_title(location_.page)});
      title->add_css_class("shelly-settings-page-title");
      title->set_xalign(0.0F);
      title->set_ellipsize(Pango::EllipsizeMode::END);
      content_->append(*title);
      return;
    }

    // SET-34: a back button and the breadcrumb "Bar › Widgets › Workspaces".
    auto* header = Gtk::make_managed<Gtk::Box>(Gtk::Orientation::HORIZONTAL, tokens::space_2);
    header->add_css_class("shelly-settings-subpage-header");
    const std::string parent{config::page_title(location_.page)};
    auto* back = Gtk::make_managed<ui::IconButton>(glyphs::glyph("chevron-left"), std::format("Back to {}", parent));
    const auto go_back = [this] { context_.navigate(Location{location_.page, {}}); };
    back->signal_clicked().connect(go_back);
    header->append(*back);

    auto* trail = Gtk::make_managed<Gtk::Label>(std::format("{} › Widgets ›", parent));
    trail->add_css_class("shelly-settings-page-title");
    trail->add_css_class("shelly-settings-breadcrumb-parent");
    header->append(*trail);

    auto* current = Gtk::make_managed<Gtk::Label>(location_.subpage);
    current->add_css_class("shelly-settings-page-title");
    current->set_xalign(0.0F);
    current->set_hexpand(true);
    current->set_ellipsize(Pango::EllipsizeMode::END);
    header->append(*current);
    content_->append(*header);

    // Alt+Left goes back, as in other applications with pages (SET-13).
    const auto keys = Gtk::EventControllerKey::create();
    keys->signal_key_pressed().connect(
        [go_back](guint keyval, guint, Gdk::ModifierType state) {
          const bool alt = (static_cast<unsigned>(state) & static_cast<unsigned>(Gdk::ModifierType::ALT_MASK)) != 0;
          if (alt && (keyval == GDK_KEY_Left || keyval == GDK_KEY_KP_Left)) {
            go_back();
            return true;
          }
          return false;
        },
        false
    );
    add_controller(keys);
  }

  void SettingsPage::build_groups() {
    const std::vector<config::Setting>& all = config::Schema::instance().settings();
    const auto here = [this](const config::Setting& setting) {
      return setting.page == location_.page && setting.subpage == location_.subpage && setting.is_built();
    };

    // Groups in the order the schema first names them (SET-04).
    std::vector<std::string> groups;
    for (const config::Setting& setting : all) {
      if (here(setting) && std::ranges::find(groups, setting.group) == groups.end()) {
        groups.push_back(setting.group);
      }
    }

    bool any = false;
    for (const std::string& group : groups) {
      if (location_.page == config::Page::Bar && location_.subpage.empty() && group == kWidgetsGroup) {
        // BAR-08: the lanes are edited by the widget editor (SET-30).
        auto* section = Gtk::make_managed<Gtk::Box>(Gtk::Orientation::VERTICAL, tokens::space_2);
        auto* title = Gtk::make_managed<Gtk::Label>(group);
        title->add_css_class("shelly-card-title");
        title->set_xalign(0.0F);
        section->append(*title);
        editor_ = Gtk::make_managed<WidgetEditor>(context_);
        section->append(*editor_);
        content_->append(*section);
        any = true;
        continue;
      }

      if (location_.page == config::Page::Bar && location_.subpage == "Weather" && group == "Location") {
        // WX-01: the place is chosen by searching, not typed as coordinates.
        auto* picker = Gtk::make_managed<LocationPicker>(context_);
        location_picker_ = picker;
        content_->append(*picker);
        any = true;
        continue;
      }

      ui::Card* card = nullptr;
      const auto ensure_card = [&] {
        if (card != nullptr) {
          return;
        }
        card = Gtk::make_managed<ui::Card>(group);
        // WALL-04: the picker's button heads the Wallpaper page.
        if (location_.page == config::Page::Wallpaper && location_.subpage.empty() && group == "General") {
          card->add(*Gtk::make_managed<WallpaperPickerRow>());
        }
        // NL-11: what the schedule follows, or where to choose a place.
        if (location_.page == config::Page::NightLight && group == "Schedule") {
          card->add(*Gtk::make_managed<NightLightScheduleRow>(context_));
        }
      };
      for (const config::Setting& setting : all) {
        if (!here(setting) || setting.group != group) {
          continue;
        }
        if (setting.control == config::Control::Custom) {
          Gtk::Widget* editor = make_custom_editor(context_, setting);
          if (editor == nullptr) {
            continue;
          }
          ensure_card();
          card->add(*editor);
          custom_rows_.emplace(setting.key, editor);
          continue;
        }
        ensure_card();
        auto* row = Gtk::make_managed<SettingRow>(context_, setting);
        card->add(*row);
        rows_.emplace(setting.key, row);
      }
      if (card != nullptr) {
        content_->append(*card);
        any = true;
      }
    }

    if (!any) {
      const std::string title{config::page_title(location_.page)};
      content_->append(*Gtk::make_managed<ui::EmptyState>(
          page_glyph(location_.page), "Nothing to set yet",
          std::format("{} settings arrive with milestone M{}.", title, page_milestone(location_.page))
      ));
    }
  }

  Gtk::Widget* SettingsPage::row_for(std::string_view key) const {
    const auto found = rows_.find(key);
    if (found != rows_.end()) {
      Gtk::Widget* row = found->second;
      // A row hidden by "shown only when" points at the setting that would show it.
      if (!row->get_visible()) {
        const config::Setting* setting = config::Schema::instance().find(key);
        if (setting != nullptr && setting->visible_when) {
          return row_for(setting->visible_when->key);
        }
      }
      return row;
    }
    if (location_picker_ != nullptr && key.starts_with("location.")) {
      return location_picker_;
    }
    // The hidden actions are the eyes of the session action list; every field of every
    // notification filter is in the filter editor, which edits the order.
    std::string_view custom_key = key;
    if (key == "widget.session.hidden_actions") {
      custom_key = "widget.session.actions";
    } else if (key.starts_with("notification.filter")) {
      custom_key = kFilterOrderKey;
    } else if (key.starts_with("wallpaper.monitor.")) {
      custom_key = "wallpaper.monitor.<name>.directory";
    }
    if (const auto custom = custom_rows_.find(custom_key); custom != custom_rows_.end()) {
      // A picker hidden by "shown only when" points at the setting that would show it.
      if (!custom->second->get_visible()) {
        const config::Setting* setting = config::Schema::instance().find(custom_key);
        if (setting != nullptr && setting->visible_when) {
          return row_for(setting->visible_when->key);
        }
      }
      return custom->second;
    }
    return editor_ != nullptr ? editor_->row_for(key) : nullptr;
  }

  bool SettingsPage::reveal(const std::string& key) {
    if (row_for(key) == nullptr) {
      return false;
    }
    if (reveal_tick_ != 0) {
      remove_tick_callback(reveal_tick_);
    }
    // The page may only just have been shown: wait until the row has a place.
    int attempts = 0;
    reveal_tick_ = add_tick_callback([this, key, attempts](const Glib::RefPtr<Gdk::FrameClock>&) mutable {
      Gtk::Widget* target = row_for(key);
      if (target == nullptr) {
        reveal_tick_ = 0;
        return false;
      }
      if (!scroll_.scroll_to(*target) && ++attempts < kRevealAttempts) {
        return true;
      }
      reveal_tick_ = 0;
      highlight(*target);
      // Keyboard users land on the control they asked for (NFR-06), not on its reset
      // button; editor rows take the focus themselves.
      if (auto* row = dynamic_cast<SettingRow*>(target)) {
        row->focus_control();
      } else {
        target->child_focus(Gtk::DirectionType::TAB_FORWARD);
      }
      return false;
    });
    return true;
  }

  void SettingsPage::highlight(Gtk::Widget& row) {
    stop_highlight();
    highlighted_ = &row;
    highlighted_destroyed_ = row.signal_destroy().connect([this] {
      highlighted_ = nullptr;
      stop_highlight();
    });
    row.add_css_class("shelly-settings-highlight");
    highlight_timer_ = Glib::signal_timeout().connect(
        [this] {
          stop_highlight();
          return false;
        },
        tokens::motion_highlight_ms
    );
  }

  void SettingsPage::stop_highlight() {
    highlight_timer_.disconnect();
    highlighted_destroyed_.disconnect();
    if (highlighted_ != nullptr) {
      highlighted_->remove_css_class("shelly-settings-highlight");
      highlighted_ = nullptr;
    }
  }

} // namespace shelly::settings
