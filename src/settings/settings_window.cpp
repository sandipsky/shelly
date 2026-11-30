#include "settings/settings_window.hpp"

#include "core/glyphs.hpp"
#include "core/paths.hpp"
#include "core/tokens.hpp"
#include "core/window_state.hpp"
#include "settings/layout.hpp"
#include "settings/settings_page.hpp"
#include "shelly_build_config.hpp"
#include "ui/components/icon.hpp"
#include "ui/components/stylesheet.hpp"

#include <algorithm>
#include <format>
#include <gtkmm/shortcutcontroller.h>
#include <gtkmm/windowhandle.h>

namespace shelly::settings {

  namespace {

    // SET-06.
    constexpr int kDefaultWidth = 960;
    constexpr int kDefaultHeight = 660;
    constexpr int kMinimumWidth = 720;
    constexpr int kMinimumHeight = 480;

    std::filesystem::path state_file() { return paths::state_dir() / "settings-window.ini"; }

    std::string page_name(const Location& location) {
      if (location.subpage.empty()) {
        return std::format("page-{}", static_cast<int>(location.page));
      }
      return std::format("page-{}-{}", static_cast<int>(location.page), location.subpage);
    }

  } // namespace

  SettingsWindow::SettingsWindow(config::Store& store, services::SystemFont& system_font)
      : availability_(store), context_{store, system_font, availability_, sounds_, {}},
        presence_banner_(Gtk::Orientation::HORIZONTAL, tokens::space_3),
        error_banner_(Gtk::Orientation::HORIZONTAL, tokens::space_3),
        error_dismiss_(glyphs::glyph("x"), "Dismiss", ui::IconButton::Size::Small) {
    add_css_class(ui::kRootClass);
    add_css_class("shelly-settings-window");
    set_title("Settings");
    set_icon_name(SHELLY_APP_ID_SETTINGS);
    set_size_request(kMinimumWidth, kMinimumHeight);
    restore_size();
    build_titlebar();

    context_.navigate = [this](const Location& location) { navigate(location); };

    auto* body = Gtk::make_managed<Gtk::Box>(Gtk::Orientation::HORIZONTAL, 0);
    // The sidebar keeps its width whatever it shows (a wide empty state, a long result).
    body->append(*Gtk::make_managed<Clamp>(sidebar_, tokens::settings_sidebar_width));
    build_pages();
    body->append(stack_);

    auto* content = Gtk::make_managed<Gtk::Box>(Gtk::Orientation::VERTICAL, 0);
    content->append(build_banners());
    content->append(*body);
    body->set_vexpand(true);
    set_child(*content);

    sidebar_.signal_page_selected().connect([this](config::Page page) { navigate(Location{page, {}}); });
    sidebar_.signal_result_chosen().connect([this](const config::Setting& setting) { reveal(setting); });

    // SET-20: Ctrl+F focuses the search field from anywhere in the window.
    const auto shortcuts = Gtk::ShortcutController::create();
    shortcuts->set_propagation_phase(Gtk::PropagationPhase::CAPTURE);
    shortcuts->add_shortcut(
        Gtk::Shortcut::create(
            Gtk::ShortcutTrigger::parse_string("<Control>f"),
            Gtk::CallbackAction::create([this](Gtk::Widget&, const Glib::VariantBase&) {
              sidebar_.focus_search();
              return true;
            })
        )
    );
    add_controller(shortcuts);

    connections_.push_back(presence_.signal_changed().connect([this] { refresh_banners(); }));
    connections_.push_back(store.signal_problems_changed().connect([this] { refresh_banners(); }));
    connections_.push_back(store.signal_write_failed().connect([this](const std::string& error) {
      write_error_ = error;
      refresh_banners();
    }));
    refresh_banners();

    signal_close_request().connect(
        [this] {
          save_size();
          return false;
        },
        false
    );

    navigate(Location{config::Page::Appearance, {}});
    sidebar_.focus_navigation();
  }

  SettingsWindow::~SettingsWindow() {
    for (sigc::connection& connection : connections_) {
      connection.disconnect();
    }
  }

  void SettingsWindow::build_titlebar() {
    // A drag handle (so the window moves when floating) holding the title and a close
    // button (SET-06).
    auto* bar = Gtk::make_managed<Gtk::Box>(Gtk::Orientation::HORIZONTAL, tokens::space_2);
    bar->add_css_class("shelly-settings-titlebar");

    auto* title = Gtk::make_managed<Gtk::Label>("Settings");
    title->add_css_class("shelly-settings-title");
    title->set_xalign(0.0F);
    title->set_hexpand(true);
    bar->append(*title);

    auto* close_button = Gtk::make_managed<ui::IconButton>(glyphs::glyph("x"), "Close");
    close_button->signal_clicked().connect([this] { close(); });
    bar->append(*close_button);

    auto* handle = Gtk::make_managed<Gtk::WindowHandle>();
    handle->set_child(*bar);
    set_titlebar(*handle);
  }

  Gtk::Widget& SettingsWindow::build_banners() {
    auto* banners = Gtk::make_managed<Gtk::Box>(Gtk::Orientation::VERTICAL, 0);

    // SET-14: quiet, and only while the shell is away.
    presence_banner_.add_css_class("shelly-settings-banner");
    presence_banner_.append(*Gtk::make_managed<ui::Icon>(glyphs::glyph("info-circle"), ui::IconSize::Panel));
    auto* presence_text =
        Gtk::make_managed<Gtk::Label>("Shelly is not running. Changes are saved and apply when it starts.");
    presence_text->set_xalign(0.0F);
    presence_text->set_hexpand(true);
    presence_text->set_wrap(true);
    presence_banner_.append(*presence_text);
    presence_banner_.set_visible(false);
    banners->append(presence_banner_);

    error_banner_.add_css_class("shelly-settings-banner");
    error_banner_.add_css_class("error");
    error_banner_.append(*Gtk::make_managed<ui::Icon>(glyphs::glyph("alert-circle"), ui::IconSize::Panel));
    error_text_.set_xalign(0.0F);
    error_text_.set_hexpand(true);
    error_text_.set_wrap(true);
    error_banner_.append(error_text_);
    error_dismiss_.signal_clicked().connect([this] {
      write_error_.clear();
      refresh_banners();
    });
    error_banner_.append(error_dismiss_);
    error_banner_.set_visible(false);
    banners->append(error_banner_);

    return *banners;
  }

  void SettingsWindow::build_pages() {
    stack_.add_css_class("shelly-settings-stack");
    stack_.set_hexpand(true);
    stack_.set_vexpand(true);
    stack_.set_transition_duration(tokens::motion_page_ms);

    std::vector<Location> locations;
    for (const config::Page page : config::kPages) {
      locations.push_back(Location{page, {}});
    }
    // Sub-pages (SET-34) for every widget with settings that exist yet.
    for (const config::Setting& setting : config::Schema::instance().settings()) {
      if (setting.subpage.empty() || !setting.is_built() || setting.control == config::Control::Custom) {
        continue;
      }
      const Location location{setting.page, setting.subpage};
      if (std::ranges::find(locations, location) == locations.end()) {
        locations.push_back(location);
      }
    }

    for (const Location& location : locations) {
      auto* page = Gtk::make_managed<SettingsPage>(context_, location);
      stack_.add(*page, page_name(location));
      pages_.push_back(page);
    }
  }

  SettingsPage* SettingsWindow::page_at(const Location& location) const {
    for (SettingsPage* page : pages_) {
      if (page->location() == location) {
        return page;
      }
    }
    return nullptr;
  }

  void SettingsWindow::navigate(const Location& location) {
    Location target = location;
    if (page_at(target) == nullptr) {
      target.subpage.clear();
    }
    // Into a sub-page slides forward, back out slides back; between pages crossfades.
    Gtk::StackTransitionType transition = Gtk::StackTransitionType::CROSSFADE;
    if (target.page == current_.page && target.subpage != current_.subpage) {
      transition =
          target.subpage.empty() ? Gtk::StackTransitionType::SLIDE_RIGHT : Gtk::StackTransitionType::SLIDE_LEFT;
    }
    stack_.set_visible_child(page_name(target), transition);
    current_ = target;
    sidebar_.select_page(target.page);
  }

  void SettingsWindow::reveal(const config::Setting& setting) {
    // A setting lives on its sub-page, unless only the page itself can show it: the
    // widget editor's lanes and eyes are on the Bar page. A bespoke editor on a sub-page
    // (the launcher's icon, the session actions, the place search) is found there.
    if (!setting.subpage.empty()) {
      const Location sub{setting.page, setting.subpage};
      if (SettingsPage* page = page_at(sub); page != nullptr && page->row_for(setting.key) != nullptr) {
        navigate(sub);
        page->reveal(setting.key);
        return;
      }
    }
    navigate(Location{setting.page, {}});
    if (SettingsPage* page = page_at(current_)) {
      page->reveal(setting.key);
    }
  }

  void SettingsWindow::refresh_banners() {
    // Hidden until the bus has answered, so it does not flash up at start.
    const std::optional<bool> running = presence_.running();
    presence_banner_.set_visible(running.has_value() && !*running);

    const config::Store& store = context_.store;
    const bool broken = store.file_is_broken();
    if (broken) {
      std::string detail;
      for (const config::Problem& problem : store.problems()) {
        if (problem.severity == config::Problem::Severity::Error) {
          detail = problem.line > 0 ? std::format("line {}: {}", problem.line, problem.message) : problem.message;
          break;
        }
      }
      // D14: a file with a syntax error is never overwritten, so edits here would be lost.
      error_text_.set_text(
          std::format(
              "{} cannot be read ({}). Settings show the last readable version and cannot be changed until the file is "
              "fixed.",
              store.file().filename().string(), detail
          )
      );
      error_dismiss_.set_visible(false);
    } else if (!write_error_.empty()) {
      error_text_.set_text(std::format("The last change could not be saved: {}", write_error_));
      error_dismiss_.set_visible(true);
    }
    error_banner_.set_visible(broken || !write_error_.empty());
    stack_.set_sensitive(!broken);
  }

  void SettingsWindow::restore_size() {
    // SET-06: remembered between runs, in the state directory (CFG-01).
    const std::optional<WindowState> state = load_window_state(state_file());
    if (!state) {
      set_default_size(kDefaultWidth, kDefaultHeight);
      return;
    }
    set_default_size(std::max(state->width, kMinimumWidth), std::max(state->height, kMinimumHeight));
    if (state->maximized) {
      maximize();
    }
  }

  void SettingsWindow::save_size() const {
    // The default size follows the window while it is neither maximized nor tiled, so it
    // is the size to come back to.
    int width = 0;
    int height = 0;
    get_default_size(width, height);
    save_window_state(state_file(), WindowState{width, height, is_maximized()});
  }

} // namespace shelly::settings
