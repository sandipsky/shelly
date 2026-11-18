#include "ui/panels/wallpaper_panel.hpp"

#include "core/glyphs.hpp"
#include "core/time_format.hpp"
#include "core/tokens.hpp"
#include "core/wallpaper.hpp"
#include "ui/components/icon.hpp"
#include "ui/components/thumbnail.hpp"
#include "ui/components/tooltip.hpp"

#include <algorithm>
#include <filesystem>
#include <format>
#include <gdkmm/frameclock.h>
#include <gdkmm/memorytexture.h>
#include <glibmm/miscutils.h>
#include <gtkmm/overlay.h>
#include <gtkmm/signallistitemfactory.h>
#include <gtkmm/stringobject.h>

namespace shelly::ui {

  namespace {

    // Thumbnails kept in memory while the popup is open.
    constexpr std::size_t kCachedThumbnails = 96;

    constexpr const char* kTransitionKey = "wallpaper.transition";
    constexpr const char* kSlideshowKey = "wallpaper.automation.enabled";
    constexpr const char* kIntervalKey = "wallpaper.automation.interval_seconds";

    Glib::RefPtr<Gdk::Texture> texture_of(const services::WallpaperService::ImagePtr& image) {
      if (!image || image->width <= 0 || image->height <= 0) {
        return {};
      }
      auto bytes = Glib::Bytes::create(image->pixels.data(), image->pixels.size());
      return Gdk::MemoryTexture::create(
          image->width, image->height, Gdk::MemoryTexture::Format::R8G8B8A8, bytes,
          static_cast<gsize>(image->width) * 4U
      );
    }

    std::string display_folder(const std::filesystem::path& folder) {
      const std::string home = Glib::get_home_dir();
      std::string text = folder.string();
      if (!home.empty() && text.starts_with(home)) {
        text = "~" + text.substr(home.size());
      }
      return text;
    }

  } // namespace

  // One wallpaper: its thumbnail, then its file name.
  class WallpaperPanel::Tile : public Gtk::Box {
  public:
    Tile()
        : Gtk::Box(Gtk::Orientation::VERTICAL, tokens::space_1),
          thumbnail(Glib::RefPtr<Gdk::Texture>{}, tokens::wallpaper_tile_width, tokens::wallpaper_tile_height),
          broken(glyphs::glyph("photo-off"), IconSize::Large) {
      add_css_class("shelly-wallpaper-tile");
      thumbnail.add_css_class("shelly-wallpaper-thumbnail");
      // A file that cannot be decoded keeps its tile, marked.
      broken.add_css_class("shelly-dim");
      broken.set_halign(Gtk::Align::CENTER);
      broken.set_valign(Gtk::Align::CENTER);
      broken.set_visible(false);
      frame.set_child(thumbnail);
      frame.add_overlay(broken);
      name.add_css_class("shelly-wallpaper-name");
      name.set_xalign(0.0F);
      name.set_ellipsize(Pango::EllipsizeMode::MIDDLE);
      name.set_width_chars(1);
      name.set_max_width_chars(1);
      name.set_hexpand(true);
      append(frame);
      append(name);
    }

    ~Tile() override {
      if (frame.gobj() != nullptr) {
        frame.unset_child();
      }
    }

    void show(const Glib::RefPtr<Gdk::Texture>& texture, bool failed) {
      thumbnail.set_texture(texture);
      broken.set_visible(failed);
    }

    std::string path;
    std::shared_ptr<int> token; // Ends a thumbnail request when the tile shows another path.
    Gtk::Overlay frame;
    Thumbnail thumbnail;
    Icon broken;
    Gtk::Label name;
  };

  WallpaperPanel::WallpaperPanel(Dependencies dependencies)
      : Panel("Wallpaper"), deps_(std::move(dependencies)), empty_(glyphs::glyph("photo-off"), "No wallpapers here"),
        controls_(Gtk::Orientation::VERTICAL, 0),
        effects_row_("Transition", "Effects a change picks from at random. None chosen changes at once."),
        slideshow_row_("Auto slideshow", "Change the wallpaper on a timer."),
        interval_row_("Slideshow interval", "Time between wallpaper changes."), interval_(1, 86400, 60) {
    add_css_class("shelly-wallpaper-panel");

    // 1. The grid.
    paths_ = Gtk::StringList::create(std::vector<Glib::ustring>{});
    selection_ = Gtk::SingleSelection::create(paths_);
    selection_->set_autoselect(false);
    selection_->set_can_unselect(true);

    auto factory = Gtk::SignalListItemFactory::create();
    factory->signal_setup().connect([this](const Glib::RefPtr<Gtk::ListItem>& item) {
      auto* tile = Gtk::make_managed<Tile>();
      item->set_child(*tile);
      tiles_.insert(tile);
    });
    std::weak_ptr<int> alive = alive_;
    factory->signal_teardown().connect([this, alive](const Glib::RefPtr<Gtk::ListItem>& item) {
      if (!alive.expired()) {
        tiles_.erase(dynamic_cast<Tile*>(item->get_child()));
      }
    });
    factory->signal_bind().connect([this](const Glib::RefPtr<Gtk::ListItem>& item) {
      auto* tile = dynamic_cast<Tile*>(item->get_child());
      auto text = std::dynamic_pointer_cast<Gtk::StringObject>(item->get_item());
      if (tile != nullptr && text) {
        bind_tile(*tile, text->get_string().raw());
      }
    });
    factory->signal_unbind().connect([](const Glib::RefPtr<Gtk::ListItem>& item) {
      if (auto* tile = dynamic_cast<Tile*>(item->get_child())) {
        tile->token.reset();
        tile->path.clear();
        tile->show({}, false);
      }
    });

    grid_.set_model(selection_);
    grid_.set_factory(factory);
    grid_.set_min_columns(static_cast<guint>(tokens::wallpaper_grid_columns));
    grid_.set_max_columns(static_cast<guint>(tokens::wallpaper_grid_columns));
    grid_.set_single_click_activate(true);
    grid_.add_css_class("shelly-wallpaper-grid");
    gtk_accessible_update_property(GTK_ACCESSIBLE(grid_.gobj()), GTK_ACCESSIBLE_PROPERTY_LABEL, "Wallpapers", -1);
    grid_.signal_activate().connect([this](guint position) { apply(position); });
    scroll_.set_child(grid_);
    scroll_.set_policy(Gtk::PolicyType::NEVER, Gtk::PolicyType::AUTOMATIC);

    spinner_.set_spinning(true);
    spinner_.set_halign(Gtk::Align::CENTER);
    spinner_.set_valign(Gtk::Align::CENTER);

    views_.add(spinner_, "loading");
    views_.add(scroll_, "grid");
    views_.add(empty_, "empty");
    views_.set_visible_child("loading");
    views_.set_size_request(-1, tokens::wallpaper_grid_height);
    views_.add_css_class("shelly-wallpaper-views");
    add(views_);

    // 2 to 4. The controls shared with the Wallpaper page (WPW-03).
    controls_.add_css_class("shelly-wallpaper-controls");
    std::vector<ChipGroup::Option> effects;
    for (const wallpaper::TransitionInfo& info : wallpaper::kTransitions) {
      effects.push_back({std::string{info.name}, std::string{info.label}});
    }
    effects_.set_options(effects);
    effects_.signal_changed().connect([this](const std::vector<std::string>& ids) {
      if (!updating_) {
        deps_.config.set(kTransitionKey, config::Value{config::StringList(ids.begin(), ids.end())});
      }
    });
    gtk_accessible_update_property(GTK_ACCESSIBLE(effects_.gobj()), GTK_ACCESSIBLE_PROPERTY_LABEL, "Transition", -1);
    effects_row_.set_detail(effects_);
    controls_.append(effects_row_);

    slideshow_row_.set_control(slideshow_);
    gtk_accessible_update_property(
        GTK_ACCESSIBLE(slideshow_.gobj()), GTK_ACCESSIBLE_PROPERTY_LABEL, "Auto slideshow", -1
    );
    slideshow_.property_active().signal_changed().connect([this] {
      if (!updating_) {
        deps_.config.set(kSlideshowKey, slideshow_.get_active());
      }
    });
    interval_.set_format([](int seconds) { return time_format::duration(seconds); });
    interval_.signal_value_changed().connect([this](int seconds) {
      if (!updating_) {
        deps_.config.set(kIntervalKey, static_cast<std::int64_t>(seconds));
      }
    });
    interval_row_.set_control(interval_);
    controls_.append(slideshow_row_);
    controls_.append(interval_row_);
    add(controls_);

    for (const char* key : {kTransitionKey, kSlideshowKey, kIntervalKey}) {
      connections_.push_back(deps_.config.connect(key, [this] { sync_controls(); }));
    }
    for (const char* key :
         {"wallpaper.directory", "wallpaper.per_monitor_directories", "wallpaper.monitor",
          "wallpaper.automation.recursive"}) {
      connections_.push_back(deps_.config.connect(key, [this] { rescan(); }));
    }
    connections_.push_back(deps_.wallpaper.signal_selection_changed().connect([this] { refresh_current(); }));
    sync_controls();

    // The output is known once the popup is open on it (WPW-04).
    connections_.push_back(signal_map().connect([this] {
      const Glib::RefPtr<Gdk::Monitor> monitor = deps_.monitor ? deps_.monitor() : Glib::RefPtr<Gdk::Monitor>{};
      connector_ = monitor ? monitor->get_connector().raw() : std::string{};
      rescan();
    }));
  }

  WallpaperPanel::~WallpaperPanel() {
    for (sigc::connection& connection : connections_) {
      connection.disconnect();
    }
  }

  void WallpaperPanel::sync_controls() {
    const config::Snapshot& s = deps_.config.snapshot();
    updating_ = true;
    effects_.set_selected(s.get_list(kTransitionKey));
    slideshow_.set_active(s.get_bool(kSlideshowKey));
    interval_.set_value(static_cast<int>(s.get_int(kIntervalKey)));
    interval_row_.set_visible(s.get_bool(kSlideshowKey)); // WPW-02: only while the slideshow is on.
    updating_ = false;
  }

  std::string WallpaperPanel::current_path() const { return deps_.wallpaper.path_for(connector_); }

  void WallpaperPanel::rescan() {
    const std::uint64_t generation = ++generation_;
    const std::filesystem::path folder = deps_.wallpaper.folder_for(connector_);
    const bool recursive = deps_.config.snapshot().get_bool("wallpaper.automation.recursive");
    empty_.set_description(
        std::format(
            "{} has no PNG, JPEG or WebP images. Choose another folder in Settings › Wallpaper.", display_folder(folder)
        )
    );
    std::weak_ptr<int> alive = alive_;
    deps_.wallpaper.scan(folder, recursive, [this, alive, generation](std::vector<std::string> paths) {
      if (!alive.expired()) {
        scanned(generation, std::move(paths));
      }
    });
  }

  void WallpaperPanel::scanned(std::uint64_t generation, std::vector<std::string> paths) {
    if (generation != generation_) {
      return; // A newer scan is on its way.
    }
    std::vector<Glib::ustring> items(paths.begin(), paths.end());
    paths_->splice(0, paths_->get_n_items(), items);
    if (paths.empty()) {
      views_.set_visible_child("empty");
      return;
    }
    views_.set_visible_child("grid");
    // The current wallpaper selected and in view, with the keyboard on it: the grid is the
    // popup's first control (WPW-02). Again once idle, after the window's own first focus,
    // which would otherwise land on the first chip.
    const auto found = std::ranges::find(paths, current_path());
    const auto index = static_cast<guint>(found != paths.end() ? std::distance(paths.begin(), found) : 0);
    grid_.scroll_to(index, Gtk::ListScrollFlags::SELECT);
    // The tiles exist only after the next layout: focus then.
    grid_.add_tick_callback([this, index](const Glib::RefPtr<Gdk::FrameClock>&) {
      if (index < paths_->get_n_items()) {
        grid_.scroll_to(index, Gtk::ListScrollFlags::FOCUS | Gtk::ListScrollFlags::SELECT);
        if (gtk_widget_get_focus_child(GTK_WIDGET(grid_.gobj())) == nullptr) {
          grid_.grab_focus();
        }
      }
      return false;
    });
  }

  void WallpaperPanel::bind_tile(Tile& tile, const std::string& path) {
    tile.path = path;
    const std::string name = std::filesystem::path(path).filename().string();
    tile.name.set_text(name);
    set_tooltip(tile, name);
    gtk_accessible_update_property(GTK_ACCESSIBLE(tile.gobj()), GTK_ACCESSIBLE_PROPERTY_LABEL, name.c_str(), -1);
    if (path == current_path()) {
      tile.add_css_class("current");
    } else {
      tile.remove_css_class("current");
    }

    if (const Glib::RefPtr<Gdk::Texture> texture = cached(path)) {
      tile.show(texture, false);
      return;
    }
    tile.show({}, false);
    tile.token = std::make_shared<int>(0);
    const int scale = std::max(1, get_scale_factor());
    std::weak_ptr<int> alive = alive_;
    Tile* target = &tile;
    // Lazy (WPW-02): only a tile on screen asks, and a tile that moved on cancels its request.
    deps_.wallpaper.thumbnail(
        path, tokens::wallpaper_tile_width * scale, tokens::wallpaper_tile_height * scale,
        std::weak_ptr<void>(tile.token),
        [this, alive, target, path](const services::WallpaperService::ImagePtr& image) {
          if (alive.expired()) {
            return;
          }
          const Glib::RefPtr<Gdk::Texture> texture = texture_of(image);
          if (texture) {
            remember(path, texture);
          }
          if (target->path == path) {
            target->show(texture, !texture);
          }
        }
    );
  }

  void WallpaperPanel::refresh_current() {
    const std::string current = current_path();
    for (Tile* tile : tiles_) {
      if (!tile->path.empty() && tile->path == current) {
        tile->add_css_class("current");
      } else {
        tile->remove_css_class("current");
      }
    }
  }

  void WallpaperPanel::apply(guint position) {
    if (position >= paths_->get_n_items()) {
      return;
    }
    const std::string path = paths_->get_string(position).raw();
    // WPW-04: every output, or with per-monitor folders this popup's output.
    deps_.wallpaper.choose(path, connector_);
  }

  Glib::RefPtr<Gdk::Texture> WallpaperPanel::cached(const std::string& path) const {
    const auto found = cache_.find(path);
    return found != cache_.end() ? found->second : Glib::RefPtr<Gdk::Texture>{};
  }

  void WallpaperPanel::remember(const std::string& path, const Glib::RefPtr<Gdk::Texture>& texture) {
    if (cache_.insert_or_assign(path, texture).second) {
      cache_order_.push_back(path);
    }
    while (cache_order_.size() > kCachedThumbnails) {
      cache_.erase(cache_order_.front());
      cache_order_.pop_front();
    }
  }

} // namespace shelly::ui
