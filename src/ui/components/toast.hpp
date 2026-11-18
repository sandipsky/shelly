#pragma once

#include "core/glyphs.hpp"
#include "ui/components/button.hpp"
#include "ui/components/icon_button.hpp"
#include "ui/components/text_field.hpp"

#include <gdkmm/texture.h>
#include <gtkmm/box.h>
#include <gtkmm/label.h>
#include <optional>
#include <sigc++/signal.h>
#include <string>
#include <vector>

namespace shelly::ui {

  // The thin bar at the top of a toast that shows the time it has left (NOT-02,
  // show_progress_bar): it shrinks from both ends toward the centre, as the reference's.
  // Its colour is the CSS colour of `.shelly-toast-progress`.
  class ProgressStrip : public Gtk::Widget {
  public:
    ProgressStrip();
    void set_fraction(double fraction);
    [[nodiscard]] double fraction() const { return fraction_; }

  protected:
    void measure_vfunc(
        Gtk::Orientation orientation, int for_size, int& minimum, int& natural, int& minimum_baseline,
        int& natural_baseline
    ) const override;
    void snapshot_vfunc(const Glib::RefPtr<Gtk::Snapshot>& snapshot) override;

  private:
    double fraction_ = 1.0;
  };

  // The body of a notification toast (DS-20, NOT-04): a picture, an icon or a glyph; a
  // title of up to two lines; an optional body of up to three; action buttons; an
  // optional reply field; the application's name; a dismiss button; and a progress strip
  // along the top.
  //
  // Only the look. Where toasts stack, how long they stay and what they contain belong
  // to the notification feature. Sizes follow --shelly-toast-scale (NOT-02, scale), which
  // the notification feature sets at run time; it is 1 elsewhere, as in the gallery.
  class Toast : public Gtk::Box {
  public:
    enum class Urgency { Low, Normal, Critical };

    explicit Toast(
        const Glib::ustring& title, const Glib::ustring& body = {}, std::optional<glyphs::Glyph> icon = std::nullopt
    );
    ~Toast() override;
    Toast(const Toast&) = delete;
    Toast& operator=(const Toast&) = delete;

    void set_title(const Glib::ustring& title);
    void set_body(const Glib::ustring& body);
    // The application's name, small, at the end; empty hides it.
    void set_app_name(const Glib::ustring& name);

    // What fills the slot at the start: one of a glyph, a picture or an icon-theme name.
    void set_glyph(glyphs::Glyph glyph);
    void set_picture(const Glib::RefPtr<Gdk::Texture>& texture);
    // False when the icon theme has no such icon; the slot is then left as it was.
    bool set_icon_name(const std::string& name);
    // How large the slot is, in pixels, before the toast's scale.
    void set_slot_size(int pixels);

    // Critical notifications keep a distinct treatment (NOT-04); low ones a quieter strip.
    void set_critical(bool critical);
    void set_urgency(Urgency urgency);

    // Nothing hides the strip.
    void set_progress(std::optional<double> fraction);

    // Adds a button under the body and returns it, so the caller can connect to it.
    // Buttons fill rows of up to three.
    Button& add_action(const Glib::ustring& label);
    void clear_actions();

    // Swaps the action buttons for a text field and a send button (an inline reply).
    void show_reply(const Glib::ustring& placeholder);
    [[nodiscard]] bool replying() const { return replying_; }
    [[nodiscard]] TextField& reply_field() { return reply_field_; }

    // Emitted when the user presses the dismiss button.
    [[nodiscard]] sigc::signal<void()>& signal_dismissed() { return signal_dismissed_; }
    // Emitted with the reply text when the user sends it (Enter or the send button).
    [[nodiscard]] sigc::signal<void(const Glib::ustring&)>& signal_reply() { return signal_reply_; }

  private:
    void set_slot(Gtk::Widget* child);
    void send_reply();

    ProgressStrip progress_;
    Gtk::Box content_;
    Gtk::Box slot_;
    Gtk::Box text_;
    Gtk::Label title_;
    Gtk::Label body_;
    Gtk::Box actions_;
    std::vector<Gtk::Box*> action_rows_;
    int action_count_ = 0;
    Gtk::Box reply_;
    TextField reply_field_;
    IconButton send_;
    Gtk::Label app_;
    IconButton dismiss_;
    bool replying_ = false;
    int slot_size_ = 0; // Pixels; set from the tokens.
    sigc::signal<void()> signal_dismissed_;
    sigc::signal<void(const Glib::ustring&)> signal_reply_;
  };

} // namespace shelly::ui
