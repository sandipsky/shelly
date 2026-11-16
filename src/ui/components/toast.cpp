#include "ui/components/toast.hpp"

#include "core/tokens.hpp"
#include "ui/components/icon.hpp"

namespace shelly::ui {

  namespace {

    // The body shows this many lines before it ends in an ellipsis.
    constexpr int kBodyLines = 3;

  } // namespace

  Toast::Toast(const Glib::ustring& title, const Glib::ustring& body, std::optional<glyphs::Glyph> icon)
      : Gtk::Box(Gtk::Orientation::HORIZONTAL, tokens::space_3), text_(Gtk::Orientation::VERTICAL, tokens::space_1),
        actions_(Gtk::Orientation::HORIZONTAL, tokens::space_2),
        dismiss_(glyphs::glyph("x"), "Dismiss", IconButton::Size::Small) {
    add_css_class("shelly-toast");

    if (icon) {
      auto* glyph = Gtk::make_managed<Icon>(*icon, IconSize::Panel);
      glyph->add_css_class("shelly-toast-icon");
      glyph->set_valign(Gtk::Align::START);
      append(*glyph);
    }

    text_.set_hexpand(true);
    title_.add_css_class("shelly-toast-title");
    title_.set_xalign(0.0F);
    title_.set_ellipsize(Pango::EllipsizeMode::END);
    text_.append(title_);

    body_.add_css_class("shelly-toast-body");
    body_.set_xalign(0.0F);
    body_.set_wrap(true);
    body_.set_wrap_mode(Pango::WrapMode::WORD_CHAR);
    body_.set_lines(kBodyLines);
    body_.set_ellipsize(Pango::EllipsizeMode::END);
    text_.append(body_);

    actions_.add_css_class("shelly-toast-actions");
    actions_.set_visible(false);
    text_.append(actions_);
    append(text_);

    dismiss_.set_valign(Gtk::Align::START);
    dismiss_.signal_clicked().connect([this] { signal_dismissed_.emit(); });
    append(dismiss_);

    set_title(title);
    set_body(body);
  }

  void Toast::set_title(const Glib::ustring& title) { title_.set_text(title); }

  void Toast::set_body(const Glib::ustring& body) {
    body_.set_text(body);
    body_.set_visible(!body.empty());
  }

  void Toast::set_critical(bool critical) {
    if (critical) {
      add_css_class("critical");
    } else {
      remove_css_class("critical");
    }
  }

  Button& Toast::add_action(const Glib::ustring& label) {
    auto* button = Gtk::make_managed<Button>(label);
    actions_.append(*button);
    actions_.set_visible(true);
    return *button;
  }

} // namespace shelly::ui
