#pragma once

#include "core/config/store.hpp"
#include "services/clipboard_service.hpp"
#include "ui/components/button.hpp"
#include "ui/components/icon_button.hpp"
#include "ui/components/panel.hpp"
#include "ui/components/text_field.hpp"

#include <functional>
#include <gdkmm/texture.h>
#include <giomm/liststore.h>
#include <gtkmm/box.h>
#include <gtkmm/label.h>
#include <gtkmm/listview.h>
#include <gtkmm/picture.h>
#include <gtkmm/scrolledwindow.h>
#include <gtkmm/singleselection.h>
#include <gtkmm/stack.h>
#include <map>
#include <memory>
#include <set>
#include <sigc++/connection.h>
#include <string>
#include <vector>

namespace shelly {
  class SerialWorker;
}

namespace shelly::ui {

  // The clipboard panel (CLW-01, CLW-02; docs/parity/clipboard.md, "Panel"): centred, the
  // history on the left with a search field, the selected entry on the right.
  //
  //   - Up, Down, Page Up and Page Down move the selection; Enter (or a click on the
  //     selected row, or Copy) copies the entry and closes, then auto-paste types the
  //     paste chord; Delete deletes, asking first unless confirmation is off and the
  //     entry is not pinned; Escape closes. These keys work while the search field has
  //     the keyboard. Tab reaches every button (point 12).
  //   - Pin, delete, clear (keep pinned or everything) and the image action.
  //   - Images decode off the main loop (NFR-01).
  class ClipboardPanel : public Panel {
  public:
    struct Dependencies {
      services::ClipboardService& clipboard;
      config::Store& config;
      // Closes the panel; `immediately` skips the animation, so the keyboard returns to
      // the window that will receive the paste.
      std::function<void(bool immediately)> close;
    };

    explicit ClipboardPanel(Dependencies dependencies);
    ~ClipboardPanel() override;
    ClipboardPanel(const ClipboardPanel&) = delete;
    ClipboardPanel& operator=(const ClipboardPanel&) = delete;

    class Item;

  private:
    void rebuild_list();
    void refresh_details();
    void load_preview();
    void move_selection(int delta);
    void activate_selected();
    void activate(const std::string& id);
    void ask_delete();
    void delete_selected();
    void ask_clear();
    void disarm();
    void request_thumbnail(const std::string& id);
    void decode(const std::string& id, std::shared_ptr<const std::string> data, int max_size, bool thumbnail);
    [[nodiscard]] const clipboard::Entry* selected_entry() const;
    [[nodiscard]] std::string selected_id() const;

    Dependencies deps_;
    // Left column.
    Gtk::Box confirm_;
    Gtk::Label confirm_title_;
    Gtk::Label confirm_text_;
    Gtk::Box confirm_buttons_;
    Gtk::Box columns_;
    Gtk::Box left_;
    Gtk::Label title_;
    IconButton clear_;
    TextField search_;
    Gtk::Stack list_stack_;
    Gtk::ScrolledWindow list_scroll_;
    Gtk::ListView list_;
    Gtk::Label list_empty_;
    Glib::RefPtr<Gio::ListStore<Item>> store_;
    Glib::RefPtr<Gtk::SingleSelection> selection_;
    // Right column.
    Gtk::Box right_;
    Gtk::Label detail_title_;
    IconButton copy_;
    IconButton image_action_;
    IconButton pin_;
    IconButton delete_;
    Gtk::Label meta_;
    Gtk::ScrolledWindow preview_scroll_;
    Gtk::Box preview_;

    std::string query_;
    std::string armed_delete_; // The entry whose delete waits for confirmation.
    bool armed_clear_ = false;
    std::string shown_id_;
    std::map<std::string, Glib::RefPtr<Gdk::Texture>> thumbnails_;
    // The rows on screen, by entry id, to give them their thumbnail when it is ready.
    std::map<std::string, Gtk::Widget*> bound_rows_;
    std::set<std::string> thumbnails_pending_;
    std::string preview_dimensions_;
    sigc::connection search_debounce_;
    sigc::connection preview_debounce_;
    std::vector<sigc::connection> connections_;
    std::shared_ptr<bool> alive_;
    std::unique_ptr<SerialWorker> decoder_;
  };

} // namespace shelly::ui
