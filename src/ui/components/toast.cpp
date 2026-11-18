#include "ui/components/toast.hpp"

#include "core/tokens.hpp"
#include "ui/components/icon.hpp"
#include "ui/components/thumbnail.hpp"

#include <algorithm>
#include <gdkmm/display.h>
#include <gtkmm/icontheme.h>
#include <gtkmm/image.h>
#include <gtkmm/picture.h>
#include <gtkmm/snapshot.h>

namespace shelly::ui {

  namespace {

    // The body shows this many lines before it ends in an ellipsis, the title two
    // (docs/parity/notifications.md, "Card").
    constexpr int kBodyLines = 3;
    constexpr int kTitleLines = 2;
    // Action buttons per row.
    constexpr int kActionsPerRow = 3;

  } // namespace

  // ---- ProgressStrip ----------------------------------------------------------------------------

  ProgressStrip::ProgressStrip() { add_css_class("shelly-toast-progress"); }

  void ProgressStrip::set_fraction(double fraction) {
    fraction = std::clamp(fraction, 0.0, 1.0);
    if (fraction == fraction_) {
      return;
    }
    fraction_ = fraction;
    queue_draw();
  }

  void ProgressStrip::measure_vfunc(
      Gtk::Orientation, int, int& minimum, int& natural, int& minimum_baseline, int& natural_baseline
  ) const {
    // The height comes from the stylesheet's min-height.
    minimum = 0;
    natural = 0;
    minimum_baseline = -1;
    natural_baseline = -1;
  }

  void ProgressStrip::snapshot_vfunc(const Glib::RefPtr<Gtk::Snapshot>& snapshot) {
    const float width = static_cast<float>(get_width());
    const float height = static_cast<float>(get_height());
    const float filled = width * static_cast<float>(fraction_);
    if (filled <= 0.0F || height <= 0.0F) {
      return;
    }
    // Shrinks toward the centre from both ends.
    graphene_rect_t rect = GRAPHENE_RECT_INIT((width - filled) / 2.0F, 0.0F, filled, height);
    GskRoundedRect rounded;
    gsk_rounded_rect_init_from_rect(&rounded, &rect, height / 2.0F);
    const Gdk::RGBA color = get_color();
    GtkSnapshot* raw = snapshot->gobj();
    gtk_snapshot_push_rounded_clip(raw, &rounded);
    gtk_snapshot_append_color(raw, color.gobj(), &rect);
    gtk_snapshot_pop(raw);
  }

  // ---- Toast -------------------------------------------------------------------------------------

  Toast::Toast(const Glib::ustring& title, const Glib::ustring& body, std::optional<glyphs::Glyph> icon)
      : Gtk::Box(Gtk::Orientation::VERTICAL, 0), content_(Gtk::Orientation::HORIZONTAL, tokens::space_3),
        text_(Gtk::Orientation::VERTICAL, tokens::space_1), actions_(Gtk::Orientation::VERTICAL, tokens::space_1),
        reply_(Gtk::Orientation::HORIZONTAL, tokens::space_2),
        send_(glyphs::glyph("send"), "Send reply", IconButton::Size::Small),
        dismiss_(glyphs::glyph("x"), "Dismiss", IconButton::Size::Small) {
    add_css_class("shelly-toast");
    set_overflow(Gtk::Overflow::HIDDEN);
    slot_size_ = tokens::icon_size_hero;

    progress_.set_visible(false);
    append(progress_);

    content_.add_css_class("shelly-toast-content");
    append(content_);

    slot_.add_css_class("shelly-toast-slot");
    slot_.set_valign(Gtk::Align::START);
    slot_.set_halign(Gtk::Align::START);
    slot_.set_overflow(Gtk::Overflow::HIDDEN);
    slot_.set_size_request(tokens::icon_size_hero, tokens::icon_size_hero);
    slot_.set_visible(false);
    content_.append(slot_);
    if (icon) {
      set_glyph(*icon);
    }

    text_.set_hexpand(true);
    title_.add_css_class("shelly-toast-title");
    title_.set_xalign(0.0F);
    title_.set_wrap(true);
    title_.set_wrap_mode(Pango::WrapMode::WORD_CHAR);
    title_.set_lines(kTitleLines);
    title_.set_ellipsize(Pango::EllipsizeMode::END);
    title_.set_max_width_chars(1); // Wrap at the toast's width, not the text's.
    text_.append(title_);

    body_.add_css_class("shelly-toast-body");
    body_.set_xalign(0.0F);
    body_.set_wrap(true);
    body_.set_wrap_mode(Pango::WrapMode::WORD_CHAR);
    body_.set_lines(kBodyLines);
    body_.set_ellipsize(Pango::EllipsizeMode::END);
    body_.set_max_width_chars(1);
    text_.append(body_);

    actions_.add_css_class("shelly-toast-actions");
    actions_.set_visible(false);
    text_.append(actions_);

    reply_.add_css_class("shelly-toast-reply");
    reply_field_.set_hexpand(true);
    reply_field_.entry().signal_activate().connect([this] { send_reply(); });
    send_.signal_clicked().connect([this] { send_reply(); });
    reply_.append(reply_field_);
    reply_.append(send_);
    reply_.set_visible(false);
    text_.append(reply_);

    app_.add_css_class("shelly-toast-app");
    app_.set_xalign(1.0F);
    app_.set_ellipsize(Pango::EllipsizeMode::END);
    app_.set_max_width_chars(1);
    app_.set_hexpand(true);
    app_.set_visible(false);
    text_.append(app_);
    content_.append(text_);

    dismiss_.set_valign(Gtk::Align::START);
    dismiss_.signal_clicked().connect([this] { signal_dismissed_.emit(); });
    content_.append(dismiss_);

    set_title(title);
    set_body(body);
  }

  Toast::~Toast() {
    // A typed reply never outlives its toast.
    reply_field_.set_text("");
  }

  void Toast::set_title(const Glib::ustring& title) { title_.set_text(title); }

  void Toast::set_body(const Glib::ustring& body) {
    body_.set_text(body);
    body_.set_visible(!body.empty());
  }

  void Toast::set_app_name(const Glib::ustring& name) {
    app_.set_text(name);
    app_.set_visible(!name.empty());
  }

  void Toast::set_slot(Gtk::Widget* child) {
    while (Gtk::Widget* old = slot_.get_first_child()) {
      slot_.remove(*old);
    }
    if (child != nullptr) {
      // Centred in the square slot; the slot itself never takes the text's width.
      child->set_halign(Gtk::Align::CENTER);
      child->set_valign(Gtk::Align::CENTER);
      slot_.append(*child);
    }
    slot_.set_visible(child != nullptr);
  }

  void Toast::set_glyph(glyphs::Glyph glyph) {
    auto* icon = Gtk::make_managed<Icon>(glyph, IconSize::Large);
    icon->add_css_class("shelly-toast-glyph");
    slot_.remove_css_class("picture");
    set_slot(icon);
  }

  void Toast::set_picture(const Glib::RefPtr<Gdk::Texture>& texture) {
    auto* picture = Gtk::make_managed<Thumbnail>(texture, slot_size_);
    slot_.add_css_class("picture");
    set_slot(picture);
  }

  bool Toast::set_icon_name(const std::string& name) {
    const Glib::RefPtr<Gtk::IconTheme> theme = Gtk::IconTheme::get_for_display(Gdk::Display::get_default());
    if (name.empty() || !theme || !theme->has_icon(name)) {
      return false;
    }
    auto* image = Gtk::make_managed<Gtk::Image>();
    image->set_from_icon_name(name);
    image->set_pixel_size(slot_size_);
    image->add_css_class("shelly-toast-app-icon");
    slot_.add_css_class("picture");
    set_slot(image);
    return true;
  }

  void Toast::set_slot_size(int pixels) {
    slot_size_ = pixels;
    slot_.set_size_request(pixels, pixels);
    if (Gtk::Widget* child = slot_.get_first_child()) {
      if (auto* image = dynamic_cast<Gtk::Image*>(child)) {
        image->set_pixel_size(pixels);
      } else if (auto* picture = dynamic_cast<Thumbnail*>(child)) {
        picture->set_size(pixels);
      }
    }
  }

  void Toast::set_critical(bool critical) { set_urgency(critical ? Urgency::Critical : Urgency::Normal); }

  void Toast::set_urgency(Urgency urgency) {
    remove_css_class("critical");
    remove_css_class("low");
    if (urgency == Urgency::Critical) {
      add_css_class("critical");
    } else if (urgency == Urgency::Low) {
      add_css_class("low");
    }
  }

  void Toast::set_progress(std::optional<double> fraction) {
    progress_.set_visible(fraction.has_value());
    if (fraction) {
      progress_.set_fraction(*fraction);
    }
  }

  Button& Toast::add_action(const Glib::ustring& label) {
    if (action_count_ % kActionsPerRow == 0) {
      auto* row = Gtk::make_managed<Gtk::Box>(Gtk::Orientation::HORIZONTAL, tokens::space_1);
      row->set_homogeneous(true);
      actions_.append(*row);
      action_rows_.push_back(row);
    }
    auto* button = Gtk::make_managed<Button>(label);
    button->set_hexpand(true);
    action_rows_.back()->append(*button);
    ++action_count_;
    actions_.set_visible(!replying_);
    return *button;
  }

  void Toast::clear_actions() {
    for (Gtk::Box* row : action_rows_) {
      actions_.remove(*row);
    }
    action_rows_.clear();
    action_count_ = 0;
    actions_.set_visible(false);
  }

  void Toast::show_reply(const Glib::ustring& placeholder) {
    replying_ = true;
    reply_field_.set_placeholder(placeholder);
    actions_.set_visible(false);
    reply_.set_visible(true);
    reply_field_.entry().grab_focus();
  }

  void Toast::send_reply() {
    const Glib::ustring text = reply_field_.entry().get_text();
    if (text.raw().find_first_not_of(" \t\n") == std::string::npos) {
      return; // A blank reply is not sent (docs/parity/notifications.md, "Actions and reply").
    }
    signal_reply_.emit(text);
  }

} // namespace shelly::ui
