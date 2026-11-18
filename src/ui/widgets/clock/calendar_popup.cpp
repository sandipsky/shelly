// The month card follows Noctalia v5.5.0's src/shell/calendar/calendar_view.cpp and
// src/shell/control_center/tabs/calendar_tab.cpp. Copyright (c) 2026 noctalia-dev.
// MIT licence; see THIRD_PARTY_NOTICES.md.

#include "ui/widgets/clock/calendar_popup.hpp"

#include "core/glyphs.hpp"
#include "core/time_format.hpp"
#include "core/tokens.hpp"
#include "ui/components/tooltip.hpp"

#include <chrono>
#include <format>
#include <giomm/appinfo.h>
#include <glibmm/main.h>
#include <gtkmm/box.h>
#include <gtkmm/eventcontrollerkey.h>
#include <gtkmm/eventcontrollerscroll.h>
#include <gtkmm/gestureclick.h>
#include <gtkmm/grid.h>
#include <gtkmm/separator.h>

namespace shelly::ui::bar {

  namespace {

    std::int64_t monotonic_ms() {
      return std::chrono::duration_cast<std::chrono::milliseconds>(std::chrono::steady_clock::now().time_since_epoch())
          .count();
    }

    std::string format_heading(const std::string& format) {
      // The system's zone, as the reference (docs/parity/calendar.md, point 4).
      return time_format::format(format, time_format::now(""));
    }

  } // namespace

  CalendarPopup::CalendarPopup(config::Store& config, services::TimeService& time, std::function<void()> close)
      : config_(config), close_(std::move(close)), previous_(glyphs::glyph("chevron-left"), "Previous month"),
        next_(glyphs::glyph("chevron-right"), "Next month") {
    add_css_class("shelly-popup");
    add_css_class("shelly-calendar-popup");

    today_ = calendar::today();
    selected_ = today_;
    year_ = today_.year;
    month_ = today_.month;

    // The date line: back to today (the reference's heading).
    heading_.add_css_class("shelly-calendar-heading");
    heading_label_.set_xalign(0.0F);
    heading_label_.set_ellipsize(Pango::EllipsizeMode::END);
    heading_.set_child(heading_label_);
    heading_.signal_clicked().connect([this] { go_today(); });
    add(heading_);

    // Previous, the month and year, next.
    auto* header = Gtk::make_managed<Gtk::Box>(Gtk::Orientation::HORIZONTAL, tokens::space_2);
    header->add_css_class("shelly-calendar-header");
    previous_.signal_clicked().connect([this] { change_month(-1, false); });
    header->append(previous_);
    title_.add_css_class("shelly-calendar-title");
    title_.set_hexpand(true);
    title_label_.set_ellipsize(Pango::EllipsizeMode::END);
    title_.set_child(title_label_);
    title_.signal_clicked().connect([this] { go_today(); });
    header->append(title_);
    next_.signal_clicked().connect([this] { change_month(1, false); });
    header->append(next_);
    add(*header);

    pages_.add_css_class("shelly-calendar-pages");
    pages_.set_transition_duration(tokens::motion_page_ms);
    pages_.set_hhomogeneous(true);
    pages_.set_vhomogeneous(true);
    pages_.set_interpolate_size(false);
    // A page that has slid out goes.
    connections_.push_back(pages_.property_transition_running().signal_changed().connect([this] {
      if (pages_.get_transition_running()) {
        return;
      }
      std::vector<Gtk::Widget*> stale;
      for (Gtk::Widget* child = pages_.get_first_child(); child != nullptr; child = child->get_next_sibling()) {
        if (child != pages_.get_visible_child()) {
          stale.push_back(child);
        }
      }
      for (Gtk::Widget* child : stale) {
        pages_.remove(*child);
      }
    }));
    add(pages_);

    // Page Up and Page Down change the month (docs/parity/calendar.md, point 6).
    const auto keys = Gtk::EventControllerKey::create();
    keys->signal_key_pressed().connect(
        [this](guint keyval, guint, Gdk::ModifierType) {
          if (keyval == GDK_KEY_Page_Up || keyval == GDK_KEY_KP_Page_Up) {
            change_month(-1, true);
            return true;
          }
          if (keyval == GDK_KEY_Page_Down || keyval == GDK_KEY_KP_Page_Down) {
            change_month(1, true);
            return true;
          }
          return false;
        },
        false
    );
    add_controller(keys);

    // DS-43: one month per wheel notch; a touchpad swipe steps deliberately.
    const auto scroll = Gtk::EventControllerScroll::create();
    scroll->set_flags(Gtk::EventControllerScroll::Flags::VERTICAL);
    scroll->signal_scroll().connect(
        [this, scroll](double, double dy) {
          const bool touchpad = scroll->get_unit() == Gdk::ScrollUnit::SURFACE;
          const std::int64_t now = monotonic_ms();
          const int step = touchpad ? scroll_.touchpad(dy, now) : scroll_.wheel(dy, now);
          if (step != 0) {
            change_month(step, false);
          }
          return true;
        },
        false
    );
    add_controller(scroll);

    for (const char* key : {"widget.clock.date_format", "widget.clock.show_week_numbers"}) {
      connections_.push_back(config_.connect(key, [this] {
        refresh_heading();
        show_month(0);
      }));
    }

    // Midnight while open shows on the minute.
    watch_ = time.watch([this] { on_tick(); });

    refresh_heading();
    show_month(0);

    // Keyboard focus starts on the selected day: today.
    connections_.push_back(signal_map().connect([this] {
      Glib::signal_idle().connect_once([this] { focus_day(selected_.day); });
    }));
  }

  CalendarPopup::~CalendarPopup() {
    for (sigc::connection& connection : connections_) {
      connection.disconnect();
    }
  }

  void CalendarPopup::refresh_heading() {
    const std::string text = format_heading(config_.snapshot().get_string("widget.clock.date_format"));
    heading_label_.set_text(text);
    // An emptied format shows no date line (docs/parity/calendar.md, point 2).
    heading_.set_visible(!text.empty());
    set_tooltip(heading_, "Today");
  }

  void CalendarPopup::on_tick() {
    refresh_heading();
    const calendar::Date now = calendar::today();
    if (now == today_) {
      return;
    }
    // A selection on the old today follows to the new one (point 10).
    const bool follow = selected_ == today_;
    const bool showing_today = year_ == today_.year && month_ == today_.month;
    today_ = now;
    if (follow) {
      selected_ = now;
    }
    if (showing_today) {
      year_ = now.year;
      month_ = now.month;
    }
    show_month(0);
  }

  void CalendarPopup::change_month(int delta, bool focus_grid) {
    const calendar::Date target = calendar::add_months(year_, month_, delta);
    const unsigned focused_day = [this] {
      for (Gtk::Button* day : days_) {
        if (day->has_focus()) {
          return static_cast<unsigned>(std::stoi(day->get_label().raw()));
        }
      }
      return selected_.day;
    }();
    year_ = target.year;
    month_ = target.month;
    show_month(delta > 0 ? 1 : -1);
    if (focus_grid) {
      focus_day(focused_day);
    }
  }

  void CalendarPopup::go_today() {
    today_ = calendar::today();
    if (selected_ == today_ && year_ == today_.year && month_ == today_.month) {
      return;
    }
    selected_ = today_;
    year_ = today_.year;
    month_ = today_.month;
    show_month(0);
  }

  void CalendarPopup::select(const calendar::Date& date) {
    const bool other_month = date.year != year_ || date.month != month_;
    const int direction =
        (date.year * 12 + static_cast<int>(date.month)) > (year_ * 12 + static_cast<int>(month_)) ? 1 : -1;
    selected_ = date;
    year_ = date.year;
    month_ = date.month;
    show_month(other_month ? direction : 0);
    focus_day(date.day);
  }

  // Focuses the button of `day` in the shown month, or its last day when shorter.
  void CalendarPopup::focus_day(unsigned day) {
    Gtk::Button* target = nullptr;
    for (Gtk::Button* button : days_) {
      if (button->has_css_class("outside")) {
        continue;
      }
      target = button; // The last in-month day so far.
      if (std::stoi(button->get_label().raw()) == static_cast<int>(day)) {
        break;
      }
    }
    if (target != nullptr) {
      target->grab_focus();
    }
  }

  void CalendarPopup::open_calendar_app() {
    const Glib::RefPtr<Gio::AppInfo> app = Gio::AppInfo::get_default_for_type("text/calendar", false);
    if (!app) {
      return;
    }
    try {
      if (app->launch(std::vector<Glib::RefPtr<Gio::File>>{})) {
        close_();
      }
    } catch (const Glib::Error&) {
      // Nothing visible happens, as in the reference.
    }
  }

  void CalendarPopup::show_month(int direction) {
    title_label_.set_text(calendar::month_title(year_, month_));
    const bool on_today = selected_ == today_ && year_ == today_.year && month_ == today_.month;
    if (on_today) {
      clear_tooltip(title_);
    } else {
      set_tooltip(title_, "Today");
    }

    Gtk::Widget* page = build_month();
    pages_.add(*page);
    pages_.set_transition_type(
        direction > 0       ? Gtk::StackTransitionType::SLIDE_LEFT
            : direction < 0 ? Gtk::StackTransitionType::SLIDE_RIGHT
                            : Gtk::StackTransitionType::NONE
    );
    const bool focus_inside = gtk_widget_get_focus_child(GTK_WIDGET(pages_.gobj())) != nullptr;
    pages_.set_visible_child(*page);
    if (direction == 0 || !pages_.get_transition_running()) {
      // No transition to wait for: the old pages go now.
      std::vector<Gtk::Widget*> stale;
      for (Gtk::Widget* child = pages_.get_first_child(); child != nullptr; child = child->get_next_sibling()) {
        if (child != page) {
          stale.push_back(child);
        }
      }
      for (Gtk::Widget* child : stale) {
        pages_.remove(*child);
      }
      if (focus_inside) {
        focus_day(selected_.year == year_ && selected_.month == month_ ? selected_.day : 1);
      }
    }
  }

  Gtk::Widget* CalendarPopup::build_month() {
    const config::Snapshot& settings = config_.snapshot();
    const bool week_numbers = settings.get_bool("widget.clock.show_week_numbers");
    const calendar::MonthGrid grid = calendar::month_grid(year_, month_, time_format::locale_first_weekday());

    auto* page = Gtk::make_managed<Gtk::Box>(Gtk::Orientation::HORIZONTAL, tokens::space_1);
    page->add_css_class("shelly-calendar-month");

    if (week_numbers) {
      // The ISO week of each row's Thursday, beside the grid with a divider.
      auto* weeks = Gtk::make_managed<Gtk::Grid>();
      weeks->add_css_class("shelly-calendar-weeks");
      weeks->set_row_spacing(tokens::space_1);
      weeks->attach(*Gtk::make_managed<Gtk::Label>(""), 0, 0); // Beside the weekday names.
      weeks->get_child_at(0, 0)->add_css_class("shelly-calendar-weekday");
      for (int row = 0; row < 6; ++row) {
        auto* label =
            Gtk::make_managed<Gtk::Label>(std::format("{:02}", grid.week_numbers[static_cast<std::size_t>(row)]));
        label->add_css_class("shelly-calendar-week");
        label->set_valign(Gtk::Align::FILL);
        weeks->attach(*label, 0, row + 1);
      }
      page->append(*weeks);
      auto* divider = Gtk::make_managed<Gtk::Separator>(Gtk::Orientation::VERTICAL);
      divider->add_css_class("shelly-calendar-divider");
      page->append(*divider);
    }

    auto* days = Gtk::make_managed<Gtk::Grid>();
    days->add_css_class("shelly-calendar-grid");
    days->set_hexpand(true);
    days->set_column_homogeneous(true);
    days->set_row_spacing(tokens::space_1);
    days->set_column_spacing(tokens::space_1);

    for (int column = 0; column < 7; ++column) {
      const int weekday = grid.weekday_of_column(column);
      auto* name = Gtk::make_managed<Gtk::Label>(calendar::weekday_abbreviation(weekday));
      name->add_css_class("shelly-calendar-weekday");
      // Saturday and Sunday in the secondary colour, whatever the locale (as the reference).
      if (weekday == 0 || weekday == 6) {
        name->add_css_class("weekend");
      }
      name->set_ellipsize(Pango::EllipsizeMode::END);
      days->attach(*name, column, 0);
    }

    days_.clear();
    const bool on_shown_month = today_.year == year_ && today_.month == month_;
    for (std::size_t index = 0; index < grid.cells.size(); ++index) {
      const calendar::Cell& cell = grid.cells[index];
      auto* button = Gtk::make_managed<Gtk::Button>(std::to_string(cell.date.day));
      button->add_css_class("shelly-calendar-day");
      if (!cell.in_month) {
        // Never drawn as today or selected (as the reference).
        button->add_css_class("outside");
      } else if (cell.date == selected_) {
        button->add_css_class("selected");
      } else if (on_shown_month && cell.date == today_) {
        button->add_css_class("today");
      }
      const calendar::Date date = cell.date;
      button->signal_clicked().connect([this, date] { select(date); });
      const auto secondary = Gtk::GestureClick::create();
      secondary->set_button(GDK_BUTTON_SECONDARY);
      secondary->signal_pressed().connect([this](int, double, double) { open_calendar_app(); });
      button->add_controller(secondary);
      days->attach(*button, static_cast<int>(index % 7), static_cast<int>(index / 7) + 1);
      days_.push_back(button);
    }
    page->append(*days);
    return page;
  }

} // namespace shelly::ui::bar
