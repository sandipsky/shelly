// The panel follows Noctalia v5.5.0's src/shell/clipboard/clipboard_panel.cpp.
// Copyright (c) 2026 noctalia-dev. MIT licence; see THIRD_PARTY_NOTICES.md.

#include "ui/panels/clipboard_panel.hpp"

#include "core/glyphs.hpp"
#include "core/main_context.hpp"
#include "core/serial_worker.hpp"
#include "core/tokens.hpp"
#include "ui/components/icon.hpp"
#include "ui/components/swatch.hpp"
#include "ui/components/tooltip.hpp"

#include <algorithm>
#include <chrono>
#include <format>
#include <gdk-pixbuf/gdk-pixbuf.h>
#include <gdk/gdk.h>
#include <glibmm/main.h>
#include <gtkmm/eventcontrollerkey.h>
#include <gtkmm/gestureclick.h>
#include <gtkmm/listitem.h>
#include <gtkmm/signallistitemfactory.h>

namespace shelly::ui {

  namespace {

    // The reference's timings and limits (docs/parity/clipboard.md, "Constants").
    constexpr unsigned int kSearchDebounceMs = 120;
    constexpr unsigned int kPreviewDebounceMs = 75;
    constexpr std::size_t kPreviewTextBytes = 8000;
    constexpr int kPreviewTextLines = 200;
    // Auto-paste waits this long after the panel has gone (animFast 100 + 30).
    constexpr unsigned int kPasteDelayMs = 130;
    constexpr int kRowHeight = tokens::icon_size_hero + tokens::space_2;
    // Decoded sizes: list thumbnails, and the preview.
    constexpr int kThumbnailSize = tokens::icon_size_hero;
    constexpr int kPreviewImageSize = 640;

    std::int64_t now_ms() {
      return std::chrono::duration_cast<std::chrono::milliseconds>(std::chrono::system_clock::now().time_since_epoch())
          .count();
    }

    std::string make_valid(std::string_view text) {
      gchar* valid = g_utf8_make_valid(text.data(), static_cast<gssize>(text.size()));
      std::string result = valid != nullptr ? std::string{valid} : std::string{};
      g_free(valid);
      return result;
    }

    // The row title: the preview with runs of white space as one space.
    std::string collapse_spaces(std::string_view text) {
      std::string out;
      bool space = false;
      for (const char c : text) {
        if (c == ' ' || c == '\t' || c == '\n' || c == '\r') {
          space = !out.empty();
          continue;
        }
        if (space) {
          out.push_back(' ');
          space = false;
        }
        out.push_back(c);
      }
      return out;
    }

    std::string list_title(const clipboard::Entry& entry) {
      return entry.is_text() ? collapse_spaces(make_valid(entry.preview)) : std::string{"Image"};
    }

    std::string casefold(std::string_view text) {
      const std::string valid = make_valid(text);
      gchar* folded = g_utf8_casefold(valid.c_str(), -1);
      std::string result = folded != nullptr ? std::string{folded} : std::string{};
      g_free(folded);
      return result;
    }

    // A text entry that is a colour gets a swatch, as in the reference.
    std::optional<Rgba> colour_of(const clipboard::Entry& entry) {
      if (!entry.is_text() || entry.preview.size() > 64) {
        return std::nullopt;
      }
      std::string text = collapse_spaces(entry.preview);
      GdkRGBA rgba;
      if (text.empty() || gdk_rgba_parse(&rgba, text.c_str()) == 0) {
        return std::nullopt;
      }
      const auto channel = [](float value) {
        return static_cast<std::uint8_t>(std::clamp(value, 0.0F, 1.0F) * 255.0F + 0.5F);
      };
      return Rgba{channel(rgba.red), channel(rgba.green), channel(rgba.blue), channel(rgba.alpha)};
    }

    std::string kind_label(std::string_view mime) {
      std::string subtype{mime.substr(mime.find('/') + 1)};
      subtype = subtype.substr(0, subtype.find('+'));
      std::ranges::transform(subtype, subtype.begin(), [](unsigned char c) {
        return static_cast<char>(std::toupper(c));
      });
      return subtype;
    }

    struct Decoding {
      int limit = 0;
      bool square = false; // A thumbnail: cover the square, cropped to its centre.
      int width = 0;       // The image's own size, before scaling.
      int height = 0;
    };

    // Decodes on the worker, scaled down to fit `size.limit`; null when it cannot be read.
    GdkTexture* decode_image(const std::string& bytes, Decoding& size) {
      GdkPixbufLoader* loader = gdk_pixbuf_loader_new();
      g_signal_connect(
          loader, "size-prepared", G_CALLBACK(+[](GdkPixbufLoader* self, int width, int height, gpointer data) {
            auto* decoding = static_cast<Decoding*>(data);
            decoding->width = width;
            decoding->height = height;
            const int limit = decoding->limit;
            if (width > limit || height > limit) {
              const double fit_width = static_cast<double>(limit) / width;
              const double fit_height = static_cast<double>(limit) / height;
              const double scale = decoding->square ? std::max(fit_width, fit_height) : std::min(fit_width, fit_height);
              gdk_pixbuf_loader_set_size(
                  self, std::max(1, static_cast<int>(width * scale)), std::max(1, static_cast<int>(height * scale))
              );
            }
          }),
          &size
      );
      const bool written =
          gdk_pixbuf_loader_write(loader, reinterpret_cast<const guchar*>(bytes.data()), bytes.size(), nullptr) != 0;
      const bool closed = gdk_pixbuf_loader_close(loader, nullptr) != 0;
      GdkTexture* texture = nullptr;
      GdkPixbuf* pixbuf = written && closed ? gdk_pixbuf_loader_get_pixbuf(loader) : nullptr;
      GdkPixbuf* cropped = nullptr;
      if (pixbuf != nullptr && size.square) {
        const int width = gdk_pixbuf_get_width(pixbuf);
        const int height = gdk_pixbuf_get_height(pixbuf);
        const int side = std::min({width, height, size.limit});
        cropped = gdk_pixbuf_new_subpixbuf(pixbuf, (width - side) / 2, (height - side) / 2, side, side);
        pixbuf = cropped;
      }
      if (pixbuf != nullptr) {
        GBytes* pixels = gdk_pixbuf_read_pixel_bytes(pixbuf);
        texture = gdk_memory_texture_new(
            gdk_pixbuf_get_width(pixbuf), gdk_pixbuf_get_height(pixbuf),
            gdk_pixbuf_get_has_alpha(pixbuf) != 0 ? GDK_MEMORY_R8G8B8A8 : GDK_MEMORY_R8G8B8, pixels,
            static_cast<gsize>(gdk_pixbuf_get_rowstride(pixbuf))
        );
        g_bytes_unref(pixels);
      }
      if (cropped != nullptr) {
        g_object_unref(cropped);
      }
      g_object_unref(loader);
      return texture;
    }

  } // namespace

  // One history entry in the list, by id.
  class ClipboardPanel::Item : public Glib::Object {
  public:
    static Glib::RefPtr<Item> create(std::string id) {
      auto item = Glib::make_refptr_for_instance<Item>(new Item());
      item->id = std::move(id);
      return item;
    }
    std::string id;

  protected:
    Item() : Glib::ObjectBase(typeid(Item)) {}
  };

  namespace {

    using Item = ClipboardPanel::Item;

    // A list row: thumbnail, swatch or glyph; the title and "5 min ago  •  1.2 KB"; a pin.
    class EntryRow : public Gtk::Box {
    public:
      explicit EntryRow(std::function<void(const std::string&)> pressed)
          : Gtk::Box(Gtk::Orientation::HORIZONTAL, tokens::space_3), leading_(Gtk::Orientation::HORIZONTAL, 0),
            glyph_(glyphs::glyph("file-text"), IconSize::Large), text_(Gtk::Orientation::VERTICAL, 0),
            pin_(glyphs::glyph("pin"), IconSize::Small), pressed_(std::move(pressed)) {
        add_css_class("shelly-clipboard-row");
        leading_.add_css_class("shelly-clipboard-leading");
        leading_.set_size_request(tokens::icon_size_hero, tokens::icon_size_hero);
        thumbnail_.set_content_fit(Gtk::ContentFit::COVER);
        thumbnail_.set_size_request(tokens::icon_size_hero, tokens::icon_size_hero);
        thumbnail_.add_css_class("shelly-clipboard-thumbnail");
        swatch_.set_content_width(tokens::icon_size_hero * 82 / 100);
        swatch_.set_content_height(tokens::icon_size_hero * 82 / 100);
        for (Gtk::Widget* part : std::initializer_list<Gtk::Widget*>{&thumbnail_, &swatch_, &glyph_}) {
          part->set_halign(Gtk::Align::CENTER);
          part->set_valign(Gtk::Align::CENTER);
          part->set_hexpand(true);
          part->set_vexpand(true);
          leading_.append(*part);
        }
        // The slot keeps its size: its centred children must not make the row's first
        // column grow.
        leading_.set_hexpand(false);
        leading_.set_vexpand(false);
        append(leading_);
        title_.add_css_class("shelly-clipboard-title");
        title_.set_xalign(0.0F);
        title_.set_ellipsize(Pango::EllipsizeMode::END);
        title_.set_single_line_mode(true);
        meta_.add_css_class("shelly-caption");
        meta_.add_css_class("shelly-dim");
        meta_.set_xalign(0.0F);
        meta_.set_ellipsize(Pango::EllipsizeMode::END);
        text_.set_valign(Gtk::Align::CENTER);
        text_.set_hexpand(true);
        text_.append(title_);
        text_.append(meta_);
        append(text_);
        pin_.set_valign(Gtk::Align::CENTER);
        append(pin_);
        const auto click = Gtk::GestureClick::create();
        click->set_button(GDK_BUTTON_PRIMARY);
        click->signal_pressed().connect([this](int, double, double) {
          if (!id_.empty()) {
            pressed_(id_);
          }
        });
        add_controller(click);
      }

      void show(const clipboard::Entry& entry, const Glib::RefPtr<Gdk::Texture>& thumbnail) {
        id_ = entry.id;
        title_.set_text(list_title(entry));
        meta_.set_text(
            std::format(
                "{}  •  {}", clipboard::relative_time(entry.captured_ms, now_ms()), clipboard::format_size(entry.size)
            )
        );
        pin_.set_visible(entry.pinned);
        const std::optional<Rgba> colour = colour_of(entry);
        thumbnail_.set_visible(!entry.is_text() && thumbnail);
        if (!entry.is_text() && thumbnail) {
          thumbnail_.set_paintable(thumbnail);
        }
        swatch_.set_visible(colour.has_value());
        swatch_.set_color(colour);
        glyph_.set_visible(entry.is_text() ? !colour : !thumbnail);
        glyph_.set_glyph(entry.is_text() ? glyphs::glyph("file-text") : glyphs::glyph("photo"));
        if (entry.is_text()) {
          glyph_.remove_css_class("image");
        } else {
          glyph_.add_css_class("image");
        }
      }

    private:
      Gtk::Box leading_;
      Gtk::Picture thumbnail_;
      Swatch swatch_;
      Icon glyph_;
      Gtk::Box text_;
      Gtk::Label title_;
      Gtk::Label meta_;
      Icon pin_;
      std::string id_;
      std::function<void(const std::string&)> pressed_;
    };

  } // namespace

  ClipboardPanel::ClipboardPanel(Dependencies dependencies)
      : deps_(std::move(dependencies)), confirm_(Gtk::Orientation::VERTICAL, tokens::space_2),
        confirm_buttons_(Gtk::Orientation::HORIZONTAL, tokens::space_2),
        columns_(Gtk::Orientation::HORIZONTAL, tokens::space_4), left_(Gtk::Orientation::VERTICAL, tokens::space_2),
        clear_(glyphs::glyph("trash"), "Clear history"), search_(glyphs::glyph("search")),
        right_(Gtk::Orientation::VERTICAL, tokens::space_2), copy_(glyphs::glyph("copy"), "Copy"),
        image_action_(glyphs::glyph("photo-edit"), "Open with the image action"), pin_(glyphs::glyph("pin"), "Pin"),
        delete_(glyphs::glyph("trash"), "Delete"), preview_(Gtk::Orientation::VERTICAL, tokens::space_2),
        alive_(std::make_shared<bool>(true)), decoder_(std::make_unique<SerialWorker>()) {
    add_css_class("shelly-clipboard-panel");

    // Confirmations sit above both columns, inline rather than in a dialog.
    confirm_.add_css_class("shelly-clipboard-confirm");
    confirm_title_.add_css_class("shelly-title");
    confirm_title_.set_xalign(0.0F);
    confirm_text_.add_css_class("shelly-caption");
    confirm_text_.set_xalign(0.0F);
    confirm_text_.set_wrap(true);
    confirm_buttons_.set_halign(Gtk::Align::END);
    confirm_.append(confirm_title_);
    confirm_.append(confirm_text_);
    confirm_.append(confirm_buttons_);
    confirm_.set_visible(false);
    add(confirm_);

    // ---- Left: header, search, list.
    auto* header = Gtk::make_managed<Gtk::Box>(Gtk::Orientation::HORIZONTAL, tokens::space_2);
    title_.set_text("Clipboard");
    title_.add_css_class("shelly-panel-title");
    title_.set_hexpand(true);
    title_.set_xalign(0.0F);
    header->append(title_);
    clear_.add_css_class("destructive");
    clear_.signal_clicked().connect([this] { ask_clear(); });
    header->append(clear_);
    left_.append(*header);

    search_.set_placeholder("Filter clipboard…");
    search_.signal_changed().connect([this](const Glib::ustring&) {
      search_debounce_.disconnect();
      search_debounce_ = Glib::signal_timeout().connect(
          [this] {
            query_ = casefold(search_.text().raw());
            rebuild_list();
            return false;
          },
          kSearchDebounceMs
      );
    });
    left_.append(search_);

    store_ = Gio::ListStore<Item>::create();
    selection_ = Gtk::SingleSelection::create(store_);
    selection_->set_autoselect(true);
    selection_->set_can_unselect(false);
    connections_.push_back(selection_->property_selected().signal_changed().connect([this] {
      disarm();
      refresh_details();
    }));
    auto factory = Gtk::SignalListItemFactory::create();
    factory->signal_setup().connect([this](const Glib::RefPtr<Gtk::ListItem>& list_item) {
      list_item->set_child(*Gtk::make_managed<EntryRow>([this](const std::string& id) {
        // A press on the selected row copies it; on another row, selects it.
        if (id == selected_id()) {
          activate(id);
          return;
        }
        for (guint position = 0; position < store_->get_n_items(); ++position) {
          if (store_->get_item(position)->id == id) {
            selection_->set_selected(position);
          }
        }
      }));
    });
    factory->signal_bind().connect([this](const Glib::RefPtr<Gtk::ListItem>& list_item) {
      auto* row = dynamic_cast<EntryRow*>(list_item->get_child());
      auto item = std::dynamic_pointer_cast<Item>(list_item->get_item());
      if (row == nullptr || !item) {
        return;
      }
      bound_rows_[item->id] = row;
      for (const clipboard::Entry& entry : deps_.clipboard.entries()) {
        if (entry.id == item->id) {
          const auto found = thumbnails_.find(entry.id);
          const Glib::RefPtr<Gdk::Texture> thumbnail = found != thumbnails_.end() ? found->second : nullptr;
          row->show(entry, thumbnail);
          if (!entry.is_text() && !thumbnail) {
            request_thumbnail(entry.id);
          }
          break;
        }
      }
    });
    factory->signal_unbind().connect([this](const Glib::RefPtr<Gtk::ListItem>& list_item) {
      std::erase_if(bound_rows_, [&list_item](const auto& pair) { return pair.second == list_item->get_child(); });
    });
    list_.set_model(selection_);
    list_.set_factory(factory);
    list_.add_css_class("shelly-clipboard-list");
    list_.set_focusable(false);
    list_scroll_.set_child(list_);
    list_scroll_.set_policy(Gtk::PolicyType::NEVER, Gtk::PolicyType::AUTOMATIC);
    list_scroll_.set_vexpand(true);
    list_empty_.add_css_class("shelly-caption");
    list_empty_.add_css_class("shelly-dim");
    list_empty_.set_valign(Gtk::Align::START);
    list_empty_.set_margin_top(tokens::space_6);
    list_stack_.add(list_scroll_, "list");
    list_stack_.add(list_empty_, "empty");
    list_stack_.set_vexpand(true);
    left_.append(list_stack_);
    left_.add_css_class("shelly-clipboard-left");
    columns_.append(left_);

    // ---- Right: the selected entry.
    auto* detail_header = Gtk::make_managed<Gtk::Box>(Gtk::Orientation::HORIZONTAL, tokens::space_1);
    detail_title_.add_css_class("shelly-panel-title");
    detail_title_.set_hexpand(true);
    detail_title_.set_xalign(0.0F);
    detail_title_.set_ellipsize(Pango::EllipsizeMode::END);
    detail_header->append(detail_title_);
    copy_.signal_clicked().connect([this] { activate(selected_id()); });
    image_action_.signal_clicked().connect([this] {
      const std::string command = deps_.config.snapshot().get_string("widget.clipboard.image_action_command");
      deps_.clipboard.run_image_action(selected_id(), command);
      deps_.close(false);
    });
    pin_.signal_clicked().connect([this] {
      if (const clipboard::Entry* entry = selected_entry()) {
        deps_.clipboard.set_pinned(entry->id, !entry->pinned);
      }
    });
    delete_.add_css_class("destructive");
    delete_.signal_clicked().connect([this] { ask_delete(); });
    for (IconButton* button : {&copy_, &image_action_, &pin_, &delete_}) {
      detail_header->append(*button);
    }
    right_.append(*detail_header);
    meta_.add_css_class("shelly-caption");
    meta_.add_css_class("shelly-dim");
    meta_.set_xalign(0.0F);
    meta_.set_ellipsize(Pango::EllipsizeMode::END);
    right_.append(meta_);
    preview_.add_css_class("shelly-clipboard-preview");
    preview_scroll_.set_child(preview_);
    preview_scroll_.set_policy(Gtk::PolicyType::NEVER, Gtk::PolicyType::AUTOMATIC);
    preview_scroll_.set_vexpand(true);
    preview_scroll_.add_css_class("shelly-clipboard-preview-card");
    right_.append(preview_scroll_);
    right_.add_css_class("shelly-clipboard-right");
    right_.set_hexpand(true);
    columns_.append(right_);
    columns_.set_vexpand(true);
    add(columns_);

    // The reference's keys reach the list before the search field (capture phase).
    const auto keys = Gtk::EventControllerKey::create();
    keys->set_propagation_phase(Gtk::PropagationPhase::CAPTURE);
    keys->signal_key_pressed().connect(
        [this](guint keyval, guint, Gdk::ModifierType) {
          if (store_->get_n_items() == 0) {
            return false; // Nothing listed: the field edits as usual.
          }
          const int page = std::max(1, list_scroll_.get_height() / kRowHeight);
          switch (keyval) {
          case GDK_KEY_Up:
          case GDK_KEY_KP_Up:
            move_selection(-1);
            return true;
          case GDK_KEY_Down:
          case GDK_KEY_KP_Down:
            move_selection(1);
            return true;
          case GDK_KEY_Page_Up:
          case GDK_KEY_KP_Page_Up:
            move_selection(-page);
            return true;
          case GDK_KEY_Page_Down:
          case GDK_KEY_KP_Page_Down:
            move_selection(page);
            return true;
          case GDK_KEY_Return:
          case GDK_KEY_KP_Enter:
          case GDK_KEY_ISO_Enter:
            activate_selected();
            return true;
          case GDK_KEY_Delete:
          case GDK_KEY_KP_Delete:
            ask_delete();
            return true;
          default:
            return false;
          }
        },
        false
    );
    add_controller(keys);

    // A new copy, a trim or a clear refreshes the list and disarms both confirmations.
    connections_.push_back(deps_.clipboard.signal_changed().connect([this] {
      disarm();
      rebuild_list();
    }));
    connections_.push_back(signal_map().connect([this] { search_.entry().grab_focus(); }));
    rebuild_list();
  }

  ClipboardPanel::~ClipboardPanel() {
    alive_.reset();
    search_debounce_.disconnect();
    preview_debounce_.disconnect();
    for (sigc::connection& connection : connections_) {
      connection.disconnect();
    }
    decoder_.reset();
    // Closing drops every payload from memory (as the reference).
    deps_.clipboard.release_payloads();
  }

  const clipboard::Entry* ClipboardPanel::selected_entry() const {
    const std::string id = selected_id();
    for (const clipboard::Entry& entry : deps_.clipboard.entries()) {
      if (entry.id == id) {
        return &entry;
      }
    }
    return nullptr;
  }

  std::string ClipboardPanel::selected_id() const {
    const guint position = selection_->get_selected();
    if (position == GTK_INVALID_LIST_POSITION || position >= store_->get_n_items()) {
      return {};
    }
    return store_->get_item(position)->id;
  }

  void ClipboardPanel::rebuild_list() {
    // The selected entry stays selected across changes, by id (point 13).
    const std::string keep = selected_id();
    const guint old_position = selection_->get_selected();
    std::vector<Glib::RefPtr<Item>> items;
    for (const clipboard::Entry& entry : deps_.clipboard.entries()) {
      // Point 7: case folded beyond ASCII, over the preview as the reference searches it.
      if (!query_.empty()
          && casefold(entry.is_text() ? entry.preview : std::string{"Image"}).find(query_) == std::string::npos) {
        continue;
      }
      items.push_back(Item::create(entry.id));
    }
    store_->splice(0, store_->get_n_items(), items);
    guint position = 0;
    bool found = false;
    for (guint index = 0; index < items.size(); ++index) {
      if (items[index]->id == keep) {
        position = index;
        found = true;
      }
    }
    if (!found && old_position != GTK_INVALID_LIST_POSITION && !keep.empty()) {
      position = std::min<guint>(old_position, items.empty() ? 0 : static_cast<guint>(items.size() - 1));
    }
    if (!items.empty()) {
      selection_->set_selected(position);
      list_.scroll_to(position, Gtk::ListScrollFlags::NONE);
    }

    const bool empty_history = deps_.clipboard.entries().empty();
    clear_.set_visible(!empty_history);
    list_empty_.set_text(empty_history ? "Clipboard history is empty" : "No matching entries");
    list_stack_.set_visible_child(items.empty() ? "empty" : "list");
    refresh_details();
  }

  void ClipboardPanel::refresh_details() {
    const clipboard::Entry* entry = selected_entry();
    for (IconButton* button : {&copy_, &image_action_, &pin_, &delete_}) {
      button->set_visible(entry != nullptr);
    }
    if (entry == nullptr) {
      shown_id_.clear();
      detail_title_.set_text("Clipboard entry");
      meta_.set_text(
          deps_.clipboard.entries().empty() ? "No entries in the clipboard history."
                                            : "No entries match the current filter."
      );
      while (Gtk::Widget* child = preview_.get_first_child()) {
        preview_.remove(*child);
      }
      return;
    }
    detail_title_.set_text(entry->is_text() ? "Text entry" : "Image entry");
    image_action_.set_visible(
        !entry->is_text() && !deps_.config.snapshot().get_string("widget.clipboard.image_action_command").empty()
    );
    pin_.set_glyph(entry->pinned ? glyphs::glyph("pinned-off") : glyphs::glyph("pin"));
    pin_.set_name_text(entry->pinned ? "Unpin" : "Pin");
    if (entry->pinned) {
      pin_.add_css_class("active");
    } else {
      pin_.remove_css_class("active");
    }
    const bool armed = armed_delete_ == entry->id;
    delete_.set_glyph(armed ? glyphs::glyph("exclamation-circle") : glyphs::glyph("trash"));

    std::string meta = std::format(
        "{}  •  {}", clipboard::relative_time(entry->captured_ms, now_ms()), clipboard::format_size(entry->size)
    );
    if (!entry->is_text()) {
      meta += "  •  " + kind_label(entry->data_mime);
      if (shown_id_ == entry->id && !preview_dimensions_.empty()) {
        meta += "  •  " + preview_dimensions_;
      }
    }
    meta_.set_text(meta);

    if (shown_id_ != entry->id) {
      shown_id_ = entry->id;
      preview_dimensions_.clear();
      while (Gtk::Widget* child = preview_.get_first_child()) {
        preview_.remove(*child);
      }
      auto* loading = Gtk::make_managed<Gtk::Label>("Loading preview…");
      loading->add_css_class("shelly-caption");
      loading->add_css_class("shelly-dim");
      preview_.append(*loading);
      // The payload of a newly selected entry loads once the selection rests.
      preview_debounce_.disconnect();
      preview_debounce_ = Glib::signal_timeout().connect(
          [this] {
            load_preview();
            return false;
          },
          kPreviewDebounceMs
      );
    }
  }

  void ClipboardPanel::load_preview() {
    const clipboard::Entry* entry = selected_entry();
    if (entry == nullptr) {
      return;
    }
    const std::string id = entry->id;
    const bool text = entry->is_text();
    const std::optional<Rgba> colour = colour_of(*entry);
    deps_.clipboard.load_payload(
        id, [this, id, text, colour, alive = std::weak_ptr<bool>{alive_}](std::shared_ptr<const std::string> data) {
          if (alive.expired() || shown_id_ != id) {
            return;
          }
          while (Gtk::Widget* child = preview_.get_first_child()) {
            preview_.remove(*child);
          }
          if (!data) {
            auto* missing = Gtk::make_managed<Gtk::Label>("This entry cannot be read.");
            missing->add_css_class("shelly-caption");
            missing->add_css_class("shelly-dim");
            preview_.append(*missing);
            return;
          }
          if (!text) {
            auto* placeholder = Gtk::make_managed<Icon>(glyphs::glyph("photo"), IconSize::Hero);
            placeholder->add_css_class("shelly-dim");
            preview_.append(*placeholder);
            decode(id, data, kPreviewImageSize, false);
            return;
          }
          if (colour) {
            auto* swatch = Gtk::make_managed<Swatch>(colour);
            swatch->set_content_width(tokens::space_8 * 2);
            swatch->set_content_height(tokens::space_8 * 2);
            swatch->set_halign(Gtk::Align::START);
            preview_.append(*swatch);
          }
          // At most 8000 bytes and 200 lines, tabs as four spaces (as the reference).
          std::string shown = make_valid(std::string_view{*data}.substr(0, std::min(data->size(), kPreviewTextBytes)));
          bool truncated = data->size() > kPreviewTextBytes;
          int lines = 0;
          for (std::size_t at = 0; at < shown.size(); ++at) {
            if (shown[at] == '\n' && ++lines >= kPreviewTextLines) {
              shown.resize(at);
              truncated = true;
              break;
            }
          }
          std::string expanded;
          for (const char c : shown) {
            expanded += c == '\t' ? std::string(4, ' ') : std::string(1, c);
          }
          auto* label = Gtk::make_managed<Gtk::Label>(expanded.empty() ? "(empty text payload)" : expanded);
          label->add_css_class("shelly-clipboard-text");
          label->set_xalign(0.0F);
          label->set_yalign(0.0F);
          label->set_wrap(true);
          label->set_wrap_mode(Pango::WrapMode::WORD_CHAR);
          label->set_selectable(false);
          preview_.append(*label);
          if (truncated) {
            auto* more = Gtk::make_managed<Gtk::Label>("… truncated");
            more->add_css_class("shelly-caption");
            more->add_css_class("shelly-dim");
            more->set_xalign(0.0F);
            preview_.append(*more);
          }
        }
    );
  }

  void ClipboardPanel::request_thumbnail(const std::string& id) {
    if (!thumbnails_pending_.insert(id).second) {
      return;
    }
    deps_.clipboard.load_payload(
        id, [this, id, alive = std::weak_ptr<bool>{alive_}](std::shared_ptr<const std::string> data) {
          if (alive.expired() || !data) {
            return;
          }
          decode(id, data, kThumbnailSize, true);
        }
    );
  }

  void
  ClipboardPanel::decode(const std::string& id, std::shared_ptr<const std::string> data, int max_size, bool thumbnail) {
    GMainContext* context = g_main_context_default();
    decoder_->post([this, id, data, max_size, thumbnail, context, alive = std::weak_ptr<bool>{alive_}] {
      Decoding size{.limit = max_size, .square = thumbnail};
      GdkTexture* texture = decode_image(*data, size);
      post_to_main_context(context, [this, id, thumbnail, texture, alive, size] {
        Glib::RefPtr<Gdk::Texture> owned = texture != nullptr ? Glib::wrap(texture, false) : nullptr;
        if (alive.expired()) {
          return;
        }
        if (thumbnail) {
          if (!owned) {
            return; // The glyph stays (HEIC without a decoder, a broken image).
          }
          thumbnails_[id] = owned;
          const auto row = bound_rows_.find(id);
          if (row == bound_rows_.end()) {
            return; // Scrolled away; the next bind finds the picture.
          }
          for (const clipboard::Entry& entry : deps_.clipboard.entries()) {
            if (entry.id == id) {
              static_cast<EntryRow*>(row->second)->show(entry, owned);
            }
          }
          return;
        }
        if (shown_id_ != id || !owned) {
          return;
        }
        while (Gtk::Widget* child = preview_.get_first_child()) {
          preview_.remove(*child);
        }
        auto* picture = Gtk::make_managed<Gtk::Picture>(owned);
        picture->set_content_fit(Gtk::ContentFit::CONTAIN);
        picture->set_can_shrink(true);
        picture->add_css_class("shelly-clipboard-image");
        picture->set_vexpand(true);
        preview_.append(*picture);
        preview_dimensions_ = std::format("{}x{}", size.width, size.height);
        refresh_details();
      });
    });
  }

  void ClipboardPanel::move_selection(int delta) {
    const auto count = static_cast<int>(store_->get_n_items());
    if (count == 0) {
      return;
    }
    const guint current = selection_->get_selected();
    const int from = current == GTK_INVALID_LIST_POSITION ? 0 : static_cast<int>(current);
    const int to = std::clamp(from + delta, 0, count - 1); // No wrap.
    selection_->set_selected(static_cast<guint>(to));
    list_.scroll_to(static_cast<guint>(to), Gtk::ListScrollFlags::NONE);
  }

  void ClipboardPanel::activate_selected() { activate(selected_id()); }

  // Copies the entry and closes. With auto-paste the panel goes at once, so the keyboard
  // is back with the window, then the chord follows (docs/parity/clipboard.md).
  void ClipboardPanel::activate(const std::string& id) {
    const clipboard::Entry* entry = selected_entry();
    if (id.empty() || entry == nullptr || entry->id != id) {
      return;
    }
    const bool image = !entry->is_text();
    services::ClipboardService& clipboard = deps_.clipboard;
    const std::string mode = deps_.config.snapshot().get_string("widget.clipboard.auto_paste");
    const std::function<void(bool)> close = deps_.close;
    clipboard.activate(id, [&clipboard, close, mode, image, alive = std::weak_ptr<bool>{alive_}](bool copied) {
      if (alive.expired()) {
        return;
      }
      const bool paste = copied && mode != "off";
      close(paste);
      if (paste) {
        clipboard.paste_later(mode, image, kPasteDelayMs);
      }
    });
  }

  void ClipboardPanel::disarm() {
    if (armed_delete_.empty() && !armed_clear_) {
      return;
    }
    armed_delete_.clear();
    armed_clear_ = false;
    confirm_.set_visible(false);
    clear_.set_glyph(glyphs::glyph("trash"));
    delete_.set_glyph(glyphs::glyph("trash"));
  }

  void ClipboardPanel::ask_delete() {
    const clipboard::Entry* entry = selected_entry();
    if (entry == nullptr) {
      return;
    }
    const bool confirm = deps_.config.snapshot().get_bool("widget.clipboard.confirm_clear_history");
    // A pinned entry always asks; an unpinned one only with confirmation on.
    if (!confirm && !entry->pinned) {
      delete_selected();
      return;
    }
    if (armed_delete_ == entry->id) {
      disarm(); // A second press takes the question back.
      return;
    }
    disarm();
    armed_delete_ = entry->id;
    delete_.set_glyph(glyphs::glyph("exclamation-circle"));
    confirm_title_.set_text("Delete clipboard item?");
    confirm_text_.set_text("This removes the selected item from clipboard history.");
    while (Gtk::Widget* child = confirm_buttons_.get_first_child()) {
      confirm_buttons_.remove(*child);
    }
    auto* cancel = Gtk::make_managed<Button>("Cancel");
    cancel->signal_clicked().connect([this] { disarm(); });
    auto* remove = Gtk::make_managed<Button>("Delete item", Button::Variant::Destructive, glyphs::glyph("trash"));
    remove->signal_clicked().connect([this] { delete_selected(); });
    confirm_buttons_.append(*cancel);
    confirm_buttons_.append(*remove);
    confirm_.set_visible(true);
  }

  void ClipboardPanel::delete_selected() {
    const std::string id = armed_delete_.empty() ? selected_id() : armed_delete_;
    disarm();
    if (!id.empty()) {
      deps_.clipboard.remove(id); // The list keeps its position (clamped) through rebuild_list().
    }
  }

  void ClipboardPanel::ask_clear() {
    const std::vector<clipboard::Entry>& entries = deps_.clipboard.entries();
    const bool any_pinned = std::ranges::any_of(entries, &clipboard::Entry::pinned);
    const bool any_unpinned = std::ranges::any_of(entries, [](const clipboard::Entry& entry) { return !entry.pinned; });
    const auto finish = [this](bool keep_pinned) {
      disarm();
      deps_.clipboard.clear(keep_pinned);
      // A clear that empties the history closes the panel.
      if (deps_.clipboard.entries().empty()) {
        deps_.close(false);
      }
    };
    if (!deps_.config.snapshot().get_bool("widget.clipboard.confirm_clear_history")) {
      if (any_unpinned) {
        finish(true);
      }
      return;
    }
    if (armed_clear_) {
      disarm();
      return;
    }
    disarm();
    armed_clear_ = true;
    clear_.set_glyph(glyphs::glyph("exclamation-circle"));
    confirm_title_.set_text("Clear clipboard history?");
    confirm_text_.set_text(
        !any_pinned        ? "This removes every entry from clipboard history."
            : any_unpinned ? "Choose whether pinned items should be kept."
                           : "Every entry is pinned. Use Clear everything to remove them all."
    );
    while (Gtk::Widget* child = confirm_buttons_.get_first_child()) {
      confirm_buttons_.remove(*child);
    }
    auto* cancel = Gtk::make_managed<Button>("Cancel");
    cancel->signal_clicked().connect([this] { disarm(); });
    confirm_buttons_.append(*cancel);
    if (any_pinned && any_unpinned) {
      auto* keep = Gtk::make_managed<Button>("Keep pinned");
      keep->signal_clicked().connect([finish] { finish(true); });
      confirm_buttons_.append(*keep);
    }
    auto* everything =
        Gtk::make_managed<Button>("Clear everything", Button::Variant::Destructive, glyphs::glyph("trash"));
    everything->signal_clicked().connect([finish] { finish(false); });
    confirm_buttons_.append(*everything);
    confirm_.set_visible(true);
  }

} // namespace shelly::ui
