#include "ui/components/font_dropdown.hpp"

#include "core/glyphs.hpp"
#include "core/tokens.hpp"

#include <algorithm>
#include <gtkmm/eventcontrollerkey.h>
#include <gtkmm/noselection.h>
#include <gtkmm/signallistitemfactory.h>
#include <gtkmm/stringobject.h>
#include <pangomm/attributes.h>
#include <pangomm/attrlist.h>
#include <pangomm/context.h>
#include <pangomm/fontfamily.h>

namespace shelly::ui {

  namespace {

    // Tallest the list grows before it scrolls: eight rows, as in the Dropdown.
    constexpr int kListHeight = tokens::control_height * 8;
    // Wide enough for long family names; they end in an ellipsis beyond that.
    constexpr int kListWidth = tokens::space_8 * 9;

    // Renders `label` in `family` (APP-01: each family is shown in its own face).
    void show_in_face(Gtk::Label& label, const Glib::ustring& family) {
      Pango::AttrList attributes;
      if (!family.empty()) {
        auto attribute = Pango::Attribute::create_attr_family(family);
        attributes.insert(attribute);
      }
      label.set_attributes(attributes);
    }

  } // namespace

  FontDropdown::FontDropdown()
      : Gtk::Box(Gtk::Orientation::HORIZONTAL, 0), chevron_(glyphs::glyph("chevron-down"), IconSize::Small),
        popover_content_(Gtk::Orientation::VERTICAL, tokens::space_1), search_(glyphs::glyph("search")) {
    add_css_class("shelly-dropdown");
    set_halign(Gtk::Align::END);
    set_valign(Gtk::Align::CENTER);

    auto* content = Gtk::make_managed<Gtk::Box>(Gtk::Orientation::HORIZONTAL, tokens::space_2);
    button_label_.set_xalign(0.0F);
    button_label_.set_hexpand(true);
    button_label_.set_ellipsize(Pango::EllipsizeMode::END);
    button_label_.set_max_width_chars(24);
    content->append(button_label_);
    content->append(chevron_);
    button_.set_child(*content);
    button_.add_css_class("shelly-dropdown-button");
    append(button_);

    search_.set_placeholder("Search fonts");
    search_.add_css_class("shelly-dropdown-search");
    search_.signal_changed().connect([this](const Glib::ustring& text) { filter(text); });
    // Enter picks the first match; Down moves into the list.
    search_.entry().signal_activate().connect([this] {
      if (shown_ && shown_->get_n_items() > 0) {
        choose(shown_->get_string(0).raw());
      }
    });
    const auto keys = Gtk::EventControllerKey::create();
    keys->signal_key_pressed().connect(
        [this](guint keyval, guint, Gdk::ModifierType) {
          if ((keyval == GDK_KEY_Down || keyval == GDK_KEY_KP_Down) && shown_ && shown_->get_n_items() > 0) {
            list_->scroll_to(0, Gtk::ListScrollFlags::FOCUS);
            return true;
          }
          return false;
        },
        false
    );
    search_.entry().add_controller(keys);
    popover_content_.append(search_);

    shown_ = Gtk::StringList::create();
    const auto factory = Gtk::SignalListItemFactory::create();
    factory->signal_setup().connect([](const Glib::RefPtr<Gtk::ListItem>& item) {
      auto* row = Gtk::make_managed<Gtk::Box>(Gtk::Orientation::HORIZONTAL, tokens::space_2);
      row->add_css_class("shelly-dropdown-item");
      auto* label = Gtk::make_managed<Gtk::Label>();
      label->set_xalign(0.0F);
      label->set_hexpand(true);
      label->set_ellipsize(Pango::EllipsizeMode::END);
      row->append(*label);
      row->append(*Gtk::make_managed<Icon>(glyphs::glyph("check"), IconSize::Small));
      item->set_child(*row);
    });
    factory->signal_bind().connect([this](const Glib::RefPtr<Gtk::ListItem>& item) {
      const auto object = std::dynamic_pointer_cast<Gtk::StringObject>(item->get_item());
      Gtk::Widget* row = item->get_child();
      if (!object || row == nullptr) {
        return;
      }
      const Glib::ustring name = object->get_string();
      if (auto* label = dynamic_cast<Gtk::Label*>(row->get_first_child())) {
        label->set_text(name);
        show_in_face(*label, name);
      }
      // Invisible rather than hidden: every row keeps the same width.
      if (Gtk::Widget* check = row->get_last_child()) {
        check->set_opacity(name.raw() == family_ ? 1.0 : 0.0);
      }
    });

    list_ = Gtk::make_managed<Gtk::ListView>(Gtk::NoSelection::create(shown_), factory);
    list_->add_css_class("shelly-dropdown-list");
    list_->set_single_click_activate(true);
    list_->signal_activate().connect([this](guint position) {
      if (position < shown_->get_n_items()) {
        choose(shown_->get_string(position).raw());
      }
    });

    scroll_.set_policy(Gtk::PolicyType::NEVER, Gtk::PolicyType::AUTOMATIC);
    // As tall as the matches, up to eight rows; a fixed width so typing does not resize it.
    scroll_.set_size_request(kListWidth, -1);
    scroll_.set_propagate_natural_height(true);
    scroll_.set_max_content_height(kListHeight);
    scroll_.add_css_class("shelly-scroll");
    scroll_.set_child(*list_);
    popover_content_.append(scroll_);

    empty_.set_text("No matching fonts");
    empty_.add_css_class("shelly-dropdown-empty");
    empty_.set_visible(false);
    popover_content_.append(empty_);

    popover_.add_css_class("shelly-dropdown-popover");
    popover_.set_has_arrow(false);
    popover_.set_position(Gtk::PositionType::BOTTOM);
    popover_.set_offset(0, tokens::space_1);
    popover_.set_child(popover_content_);
    popover_.set_parent(button_);
    popover_.signal_closed().connect([this] { button_.set_active(false); });

    button_.signal_toggled().connect(sigc::mem_fun(*this, &FontDropdown::on_toggled));
    set_family({});
  }

  FontDropdown::~FontDropdown() { popover_.unparent(); }

  void FontDropdown::set_family(const std::string& family) {
    family_ = family;
    // No family at all: the system's font is in use and could not be named.
    button_label_.set_text(family.empty() ? Glib::ustring{"System font"} : Glib::ustring{family});
    show_in_face(button_label_, family);
  }

  void FontDropdown::load_families() {
    if (!families_.empty()) {
      return;
    }
    for (const Glib::RefPtr<Pango::FontFamily>& family : get_pango_context()->list_families()) {
      const Glib::ustring name = family->get_name();
      // The icon font is registered for this process only (DS-30); it is not a text face.
      if (name.raw() != glyphs::kFontFamily) {
        families_.push_back(name);
      }
    }
    std::ranges::sort(families_, [](const Glib::ustring& a, const Glib::ustring& b) {
      return a.casefold() < b.casefold();
    });
    const auto duplicates = std::ranges::unique(families_);
    families_.erase(duplicates.begin(), duplicates.end());
  }

  void FontDropdown::filter(const Glib::ustring& query) {
    const Glib::ustring folded = query.casefold();
    std::vector<Glib::ustring> matches;
    for (const Glib::ustring& family : families_) {
      if (folded.empty() || family.casefold().find(folded) != Glib::ustring::npos) {
        matches.push_back(family);
      }
    }
    shown_->splice(0, shown_->get_n_items(), matches);
    scroll_.set_visible(!matches.empty());
    empty_.set_visible(matches.empty());
  }

  void FontDropdown::choose(const std::string& family) {
    popover_.popdown();
    if (family == family_) {
      return;
    }
    set_family(family);
    signal_changed_.emit(family);
  }

  void FontDropdown::on_toggled() {
    if (!button_.get_active()) {
      popover_.popdown();
      return;
    }
    load_families();
    search_.set_text("");
    filter("");
    popover_.popup();
    search_.entry().grab_focus();
    // Start the list at the current family.
    for (guint index = 0; index < shown_->get_n_items(); ++index) {
      if (shown_->get_string(index).raw() == family_) {
        list_->scroll_to(index);
        break;
      }
    }
  }

} // namespace shelly::ui
