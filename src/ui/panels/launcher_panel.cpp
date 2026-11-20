// The panel follows Noctalia v5.5.0's src/shell/launcher/launcher_panel.cpp (Simple layout).
// Copyright (c) 2026 noctalia-dev. MIT licence; see THIRD_PARTY_NOTICES.md.

#include "ui/panels/launcher_panel.hpp"

#include "core/glyphs.hpp"
#include "core/log.hpp"
#include "core/tokens.hpp"
#include "ui/components/icon.hpp"

#include <algorithm>
#include <gdk/gdk.h>
#include <gdkmm/display.h>
#include <gio/gdesktopappinfo.h>
#include <glibmm/main.h>
#include <gtk4-layer-shell.h>
#include <gtkmm/box.h>
#include <gtkmm/eventcontrollerkey.h>
#include <gtkmm/gestureclick.h>
#include <gtkmm/icontheme.h>
#include <gtkmm/image.h>
#include <gtkmm/listitem.h>
#include <gtkmm/signallistitemfactory.h>
#include <gtkmm/window.h>

namespace shelly::ui {

  namespace {

    constexpr log::Domain kLog{"launcher"};

    // The reference's grid: five tiles to a row.
    constexpr int kGridColumns = 5;
    // Rough heights of a row and a tile, for Page Up and Page Down.
    constexpr int kRowHeight = tokens::icon_size_hero + tokens::space_2;
    constexpr int kTileHeight =
        tokens::icon_size_hero + 2 * tokens::space_2 + 2 * tokens::launcher_font_size_description + tokens::space_1;

    // A file shown through GTK's icon loading: at the icon size, and recoloured with the
    // text colour when its name ends in "-symbolic.svg".
    void set_file_icon(Gtk::Image& image, const std::string& path) {
      GFile* file = g_file_new_for_path(path.c_str());
      GIcon* icon = g_file_icon_new(file);
      gtk_image_set_from_gicon(image.gobj(), icon);
      g_object_unref(icon);
      g_object_unref(file);
    }

    // The reference's fallback when an entry names no icon.
    constexpr const char* kDefaultIcon = "application-x-executable";

    // Line breaks and tabs pasted into the field become spaces (as the reference).
    std::string single_line(std::string text) {
      for (char& c : text) {
        if (c == '\n' || c == '\r' || c == '\t' || c == '\v' || c == '\f') {
          c = ' ';
        }
      }
      return text;
    }

    // An application's icon, or the app-window glyph when the theme has none.
    class AppIcon : public Gtk::Box {
    public:
      AppIcon() : glyph_(glyphs::glyph("app-window"), IconSize::Hero) {
        add_css_class("shelly-launcher-icon");
        image_.set_pixel_size(tokens::icon_size_hero);
        append(image_);
        append(glyph_);
        set_halign(Gtk::Align::CENTER);
        set_valign(Gtk::Align::CENTER);
      }

      void show_app(const std::string& icon) {
        const std::string name = icon.empty() ? kDefaultIcon : icon;
        bool shown = false;
        if (name.front() == '/') {
          set_file_icon(image_, name);
          shown = true;
        } else if (const Glib::RefPtr<Gtk::IconTheme> theme = Gtk::IconTheme::get_for_display(get_display());
                   theme && theme->has_icon(name)) {
          image_.set_from_icon_name(name);
          shown = true;
        }
        image_.set_visible(shown);
        glyph_.set_glyph(glyphs::glyph("app-window"));
        glyph_.set_visible(!shown);
      }

      void show_glyph(glyphs::Glyph glyph) {
        image_.set_visible(false);
        glyph_.set_glyph(glyph);
        glyph_.set_visible(true);
      }

    private:
      Gtk::Image image_;
      Icon glyph_;
    };

  } // namespace

  // One row of the results: an application or the calculation.
  class LauncherPanel::Item : public Glib::Object {
  public:
    enum class Kind { App, Calculation };

    static Glib::RefPtr<Item> app(std::size_t index) {
      auto item = Glib::make_refptr_for_instance<Item>(new Item());
      item->kind = Kind::App;
      item->index = index;
      return item;
    }

    static Glib::RefPtr<Item> calculation(services::Calculation value) {
      auto item = Glib::make_refptr_for_instance<Item>(new Item());
      item->kind = Kind::Calculation;
      item->result = std::move(value);
      return item;
    }

    Kind kind = Kind::App;
    std::size_t index = 0;
    services::Calculation result;

  protected:
    Item() : Glib::ObjectBase(typeid(Item)) {}
  };

  namespace {

    using Item = LauncherPanel::Item;

    // A result as a list row or a grid tile. The widget is reused for other results as
    // the view scrolls, so it keeps the item it shows now.
    class ResultView : public Gtk::Box {
    public:
      ResultView(bool tile, std::function<void(const Glib::RefPtr<Item>&)> activate)
          : Gtk::Box(
                tile ? Gtk::Orientation::VERTICAL : Gtk::Orientation::HORIZONTAL,
                tile ? tokens::space_1 : tokens::space_3
            ),
            tile_(tile), text_(Gtk::Orientation::VERTICAL, 0), activate_(std::move(activate)) {
        add_css_class(tile ? "shelly-launcher-tile" : "shelly-launcher-row");
        append(icon_);
        name_.add_css_class("shelly-launcher-name");
        name_.set_ellipsize(Pango::EllipsizeMode::END);
        if (tile_) {
          // The reference's app_grid: the name under the icon, on up to two lines.
          name_.set_justify(Gtk::Justification::CENTER);
          name_.set_wrap(true);
          name_.set_wrap_mode(Pango::WrapMode::WORD_CHAR);
          name_.set_lines(2);
          name_.set_max_width_chars(1);
          name_.set_hexpand(true);
          append(name_);
        } else {
          text_.set_valign(Gtk::Align::CENTER);
          text_.set_hexpand(true);
          name_.set_xalign(0.0F);
          description_.add_css_class("shelly-launcher-description");
          description_.set_xalign(0.0F);
          description_.set_ellipsize(Pango::EllipsizeMode::END);
          text_.append(name_);
          text_.append(description_);
          append(text_);
        }
        // Press selects, release on the same result launches (as the reference).
        const auto click = Gtk::GestureClick::create();
        click->set_button(GDK_BUTTON_PRIMARY);
        click->signal_released().connect([this](int, double, double) {
          if (item_) {
            activate_(item_);
          }
        });
        add_controller(click);
      }

      void show(const Glib::RefPtr<Item>& item, const std::vector<services::LaunchableApp>& apps) {
        item_ = item;
        if (item->kind == Item::Kind::Calculation) {
          icon_.show_glyph(glyphs::glyph("calculator"));
          name_.set_text("= " + item->result.value);
          description_.set_text(item->result.expression);
          description_.set_visible(!tile_);
          return;
        }
        if (item->index >= apps.size()) {
          return;
        }
        const services::LaunchableApp& app = apps[item->index];
        icon_.show_app(app.icon);
        name_.set_text(app.name);
        description_.set_text(app.description);
        description_.set_visible(!tile_ && !app.description.empty());
        set_tooltip_text(tile_ ? app.name : std::string{});
      }

    private:
      bool tile_;
      AppIcon icon_;
      Gtk::Box text_;
      Gtk::Label name_;
      Gtk::Label description_;
      Glib::RefPtr<Item> item_;
      std::function<void(const Glib::RefPtr<Item>&)> activate_;
    };

    std::string connector_of(Gtk::Widget& widget) {
      auto* window = dynamic_cast<Gtk::Window*>(widget.get_root());
      if (window == nullptr || gtk_layer_is_layer_window(window->gobj()) == 0) {
        return {};
      }
      GdkMonitor* monitor = gtk_layer_get_monitor(window->gobj());
      const char* connector = monitor != nullptr ? gdk_monitor_get_connector(monitor) : nullptr;
      return connector != nullptr ? std::string{connector} : std::string{};
    }

    // An xdg-activation token for the new window, asked while the launcher still has the
    // keyboard (LCH-07). Empty when the compositor offers none.
    std::string activation_token(const services::LaunchableApp& app) {
      GdkDisplay* display = gdk_display_get_default();
      if (display == nullptr) {
        return {};
      }
      GdkAppLaunchContext* context = gdk_display_get_app_launch_context(display);
      GDesktopAppInfo* info = app.path.empty() ? nullptr : g_desktop_app_info_new_from_filename(app.path.c_str());
      char* token = g_app_launch_context_get_startup_notify_id(
          G_APP_LAUNCH_CONTEXT(context), info != nullptr ? G_APP_INFO(info) : nullptr, nullptr
      );
      std::string result = token != nullptr ? std::string{token} : std::string{};
      g_free(token);
      if (info != nullptr) {
        g_object_unref(info);
      }
      g_object_unref(context);
      return result;
    }

  } // namespace

  LauncherPanel::LauncherPanel(LauncherDependencies dependencies)
      : deps_(std::move(dependencies)), search_(glyphs::glyph("search")), alive_(std::make_shared<bool>(true)) {
    add_css_class("shelly-launcher");

    search_.set_placeholder("Search applications…");
    search_.add_css_class("shelly-launcher-search");
    search_.add_css_class("large");
    search_.signal_changed().connect([this](const Glib::ustring&) { run_query(); });
    add(search_);

    store_ = Gio::ListStore<Item>::create();
    selection_ = Gtk::SingleSelection::create(store_);
    selection_->set_autoselect(true);
    selection_->set_can_unselect(false);

    const auto make_factory = [this](bool tile) {
      auto factory = Gtk::SignalListItemFactory::create();
      factory->signal_setup().connect([this, tile](const Glib::RefPtr<Gtk::ListItem>& list_item) {
        list_item->set_child(*Gtk::make_managed<ResultView>(tile, [this](const Glib::RefPtr<Item>& item) {
          activate(item);
        }));
      });
      factory->signal_bind().connect([this](const Glib::RefPtr<Gtk::ListItem>& list_item) {
        auto* view = dynamic_cast<ResultView*>(list_item->get_child());
        auto item = std::dynamic_pointer_cast<Item>(list_item->get_item());
        if (view != nullptr && item) {
          view->show(item, deps_.launcher.apps());
        }
      });
      return factory;
    };

    list_.set_model(selection_);
    list_.set_factory(make_factory(false));
    list_.add_css_class("shelly-launcher-list");
    list_.set_focusable(false);
    list_scroll_.set_child(list_);
    list_scroll_.set_policy(Gtk::PolicyType::NEVER, Gtk::PolicyType::AUTOMATIC);
    list_scroll_.add_css_class("shelly-scroll-area");

    grid_.set_model(selection_);
    grid_.set_factory(make_factory(true));
    grid_.set_min_columns(kGridColumns);
    grid_.set_max_columns(kGridColumns);
    grid_.add_css_class("shelly-launcher-grid");
    grid_.set_focusable(false);
    grid_scroll_.set_child(grid_);
    grid_scroll_.set_policy(Gtk::PolicyType::NEVER, Gtk::PolicyType::AUTOMATIC);
    grid_scroll_.add_css_class("shelly-scroll-area");

    empty_.add_css_class("shelly-launcher-empty");
    empty_.add_css_class("shelly-dim");
    empty_.set_valign(Gtk::Align::START);
    empty_.set_margin_top(tokens::space_6);

    views_.add(list_scroll_, "list");
    views_.add(grid_scroll_, "grid");
    views_.add(empty_, "empty");
    views_.set_vexpand(true);
    views_.add_css_class("shelly-launcher-results");
    add(views_);

    // LCH-06. Capture phase: the keys work while the search field has the focus.
    const auto keys = Gtk::EventControllerKey::create();
    keys->set_propagation_phase(Gtk::PropagationPhase::CAPTURE);
    keys->signal_key_pressed().connect(
        [this](guint keyval, guint, Gdk::ModifierType) {
          const bool grid = grid_shown();
          switch (keyval) {
          case GDK_KEY_Up:
          case GDK_KEY_KP_Up:
            move_selection(grid ? -kGridColumns : -1);
            return true;
          case GDK_KEY_Down:
          case GDK_KEY_KP_Down:
            move_selection(grid ? kGridColumns : 1);
            return true;
          case GDK_KEY_Left:
          case GDK_KEY_KP_Left:
            if (grid) {
              move_selection(-1);
              return true;
            }
            return false; // The caret in the field.
          case GDK_KEY_Right:
          case GDK_KEY_KP_Right:
            if (grid) {
              move_selection(1);
              return true;
            }
            return false;
          case GDK_KEY_Page_Up:
          case GDK_KEY_KP_Page_Up:
            move_selection(-page_size());
            return true;
          case GDK_KEY_Page_Down:
          case GDK_KEY_KP_Page_Down:
            move_selection(page_size());
            return true;
          case GDK_KEY_Return:
          case GDK_KEY_KP_Enter:
          case GDK_KEY_ISO_Enter:
            activate_selected();
            return true;
          default:
            return false;
          }
        },
        false
    );
    add_controller(keys);

    connections_.push_back(deps_.config.connect("launcher.display", [this] { show_results(); }));
    connections_.push_back(deps_.config.connect("launcher.recent_first", [this] { run_query(); }));
    // Applications installed or removed while it is open (LCH-03): the rows point into
    // the list, so the query runs again.
    connections_.push_back(deps_.launcher.signal_apps_changed().connect([this] { run_query(); }));

    // The field has the keyboard on opening (LCH-02).
    connections_.push_back(signal_map().connect([this] { search_.entry().grab_focus(); }));

    deps_.calculator.prepare(); // Definitions load while the user starts typing.
    run_query();
  }

  LauncherPanel::~LauncherPanel() {
    alive_.reset();
    for (sigc::connection& connection : connections_) {
      connection.disconnect();
    }
  }

  void LauncherPanel::run_query() {
    query_ = single_line(search_.text().raw());
    calculation_.reset();
    activate_when_ready_ = false;

    std::vector<Glib::RefPtr<Item>> items;
    for (const launcher::Ranked& ranked : deps_.launcher.query(query_, deps_.config.snapshot().get_bool("launcher.recent_first"))) {
      items.push_back(Item::app(ranked.index));
    }
    store_->splice(0, store_->get_n_items(), items);
    selection_->set_selected(0);
    show_results();

    // LCH-05: the calculation joins when the worker has it, if the text is still the same.
    calculation_pending_ = true;
    deps_.calculator.evaluate(
        query_,
        [this, query = query_, alive = std::weak_ptr<bool>{alive_}](std::optional<services::Calculation> result) {
          if (alive.expired() || query != query_) {
            return;
          }
          calculation_pending_ = false;
          if (result) {
            calculation_ = std::move(result);
            store_->insert(0, Item::calculation(*calculation_));
            selection_->set_selected(0); // The calculation is the first row.
            show_results();
          }
          if (activate_when_ready_) {
            activate_when_ready_ = false;
            activate_selected();
          }
        }
    );
  }

  bool LauncherPanel::grid_shown() const {
    // LCH-01, point 2: rows while a calculation is shown.
    return deps_.config.snapshot().get_string("launcher.display") == "grid" && !calculation_;
  }

  void LauncherPanel::show_results() {
    if (store_->get_n_items() == 0) {
      empty_.set_text(query_.empty() ? "Type to search…" : "No results found");
      views_.set_visible_child("empty");
      return;
    }
    views_.set_visible_child(grid_shown() ? "grid" : "list");
    const guint selected = selection_->get_selected();
    if (selected != GTK_INVALID_LIST_POSITION) {
      if (grid_shown()) {
        grid_.scroll_to(selected, Gtk::ListScrollFlags::NONE);
      } else {
        list_.scroll_to(selected, Gtk::ListScrollFlags::NONE);
      }
    }
  }

  int LauncherPanel::page_size() const {
    if (grid_shown()) {
      const int rows = std::max(1, grid_scroll_.get_height() / kTileHeight);
      return rows * kGridColumns;
    }
    return std::max(1, list_scroll_.get_height() / kRowHeight);
  }

  void LauncherPanel::move_selection(int delta) {
    const auto count = static_cast<int>(store_->get_n_items());
    if (count == 0) {
      return;
    }
    const guint current = selection_->get_selected();
    const int from = current == GTK_INVALID_LIST_POSITION ? 0 : static_cast<int>(current);
    // Clamped, never wrapping (as the reference).
    const int to = std::clamp(from + delta, 0, count - 1);
    selection_->set_selected(static_cast<guint>(to));
    if (grid_shown()) {
      grid_.scroll_to(static_cast<guint>(to), Gtk::ListScrollFlags::NONE);
    } else {
      list_.scroll_to(static_cast<guint>(to), Gtk::ListScrollFlags::NONE);
    }
  }

  void LauncherPanel::activate_selected() {
    // Enter while the calculation of this very text is on its way waits for it, so that
    // "2+2" Enter copies 4 rather than launching an application (point 11).
    if (calculation_pending_ && services::CalculatorEngine::looks_like_math(query_)) {
      activate_when_ready_ = true;
      return;
    }
    const guint selected = selection_->get_selected();
    if (selected == GTK_INVALID_LIST_POSITION || selected >= store_->get_n_items()) {
      return;
    }
    activate(store_->get_item(selected));
  }

  void LauncherPanel::activate(const Glib::RefPtr<Item>& item) {
    if (!item || busy_) {
      return;
    }
    if (item->kind == Item::Kind::Calculation) {
      // LCH-05: Enter copies the result and closes; a failed copy keeps it open.
      if (deps_.copy_text(item->result.value)) {
        deps_.close();
      } else {
        kLog.warning("could not copy the calculation");
      }
      return;
    }
    const std::vector<services::LaunchableApp>& apps = deps_.launcher.apps();
    if (item->index >= apps.size()) {
      return;
    }
    const services::LaunchableApp app = apps[item->index];
    busy_ = true;
    // Asked while the launcher has the keyboard, before it closes (LCH-07).
    std::string token = activation_token(app);
    deps_.compositor.focus_output(connector_of(*this));
    deps_.launcher.launch(app, std::move(token), [this, alive = std::weak_ptr<bool>{alive_}](bool ok) {
      if (alive.expired()) {
        return;
      }
      busy_ = false;
      if (ok) {
        deps_.close();
      }
    });
  }

} // namespace shelly::ui
