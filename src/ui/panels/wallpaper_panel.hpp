#pragma once

#include "core/config/store.hpp"
#include "services/wallpaper_service.hpp"
#include "ui/components/chip_group.hpp"
#include "ui/components/empty_state.hpp"
#include "ui/components/panel.hpp"
#include "ui/components/row.hpp"
#include "ui/components/scroll_area.hpp"
#include "ui/components/spinner.hpp"
#include "ui/components/stepper.hpp"
#include "ui/components/switch.hpp"

#include <functional>
#include <gdkmm/monitor.h>
#include <gdkmm/texture.h>
#include <gtkmm/gridview.h>
#include <gtkmm/label.h>
#include <gtkmm/singleselection.h>
#include <gtkmm/stack.h>
#include <gtkmm/stringlist.h>
#include <list>
#include <map>
#include <set>
#include <sigc++/connection.h>
#include <string>
#include <vector>

namespace shelly::ui {

  // The wallpaper popup (WPW-01 to WPW-04; docs/parity/wallpaper.md, point 5), in WPW-02's
  // order:
  //
  //   1. The wallpaper folder as a grid of thumbnails with the file names, the current
  //      wallpaper highlighted. A click or Enter applies one with the configured
  //      transition; the popup stays open. Only the tiles on screen exist, and each loads
  //      its thumbnail when it appears, from the cache when it can (NFR-01).
  //   2. Transition: the effect pool as chips.
  //   3. Auto slideshow.
  //   4. Slideshow interval, shown only while the slideshow is on.
  //
  // Items 2 to 4 edit the same keys as the Wallpaper page and follow them live (WPW-03).
  // The folder and the output a pick applies to are those of the output the popup is on
  // (WPW-04).
  class WallpaperPanel : public Panel {
  public:
    struct Dependencies {
      config::Store& config;
      services::WallpaperService& wallpaper;
      // The output the popup is open on, once it is.
      std::function<Glib::RefPtr<Gdk::Monitor>()> monitor;
    };

    explicit WallpaperPanel(Dependencies dependencies);
    ~WallpaperPanel() override;
    WallpaperPanel(const WallpaperPanel&) = delete;
    WallpaperPanel& operator=(const WallpaperPanel&) = delete;

  private:
    class Tile;

    void rescan();
    void scanned(std::uint64_t generation, std::vector<std::string> paths);
    void refresh_current();
    void apply(guint position);
    void sync_controls();
    void bind_tile(Tile& tile, const std::string& path);
    [[nodiscard]] std::string current_path() const;
    // Thumbnails seen while the popup is open, so scrolling back does not decode again.
    [[nodiscard]] Glib::RefPtr<Gdk::Texture> cached(const std::string& path) const;
    void remember(const std::string& path, const Glib::RefPtr<Gdk::Texture>& texture);

    Dependencies deps_;
    std::string connector_;
    std::uint64_t generation_ = 0;

    Gtk::Stack views_;
    ScrollArea scroll_;
    Gtk::GridView grid_;
    Glib::RefPtr<Gtk::StringList> paths_;
    Glib::RefPtr<Gtk::SingleSelection> selection_;
    EmptyState empty_;
    Spinner spinner_;
    std::set<Tile*> tiles_;

    Gtk::Box controls_;
    Row effects_row_;
    ChipGroup effects_;
    Row slideshow_row_;
    Switch slideshow_;
    Row interval_row_;
    Stepper interval_;
    bool updating_ = false;

    std::list<std::string> cache_order_;
    std::map<std::string, Glib::RefPtr<Gdk::Texture>> cache_;
    std::vector<sigc::connection> connections_;
    std::shared_ptr<int> alive_ = std::make_shared<int>(0);
  };

} // namespace shelly::ui
