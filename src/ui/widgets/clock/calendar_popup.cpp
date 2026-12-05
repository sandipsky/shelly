// The month card follows Noctalia v5.5.0's src/shell/calendar/calendar_view.cpp and
// src/shell/control_center/tabs/calendar_tab.cpp. Copyright (c) 2026 noctalia-dev.
// MIT licence; see THIRD_PARTY_NOTICES.md.

#include "ui/widgets/clock/calendar_popup.hpp"

#include "core/bikram_sambat.hpp"
#include "core/glyphs.hpp"
#include "core/time_format.hpp"
#include "core/tokens.hpp"
#include "ui/components/accessible.hpp"
#include "ui/components/tooltip.hpp"

#include <array>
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

    // "Kartik – Mangsir 2083", "December 2026 – January 2027".
    std::string span(std::string_view first, int first_year, std::string_view last, int last_year) {
      if (first == last && first_year == last_year) {
        return std::format("{} {}", first, first_year);
      }
      if (first_year == last_year) {
        return std::format("{} – {} {}", first, last, last_year);
      }
      return std::format("{} {} – {} {}", first, first_year, last, last_year);
    }

    // A cell of the grid on show, whichever the calendar.
    struct ShownCell {
      calendar::Date gregorian;
      unsigned day = 1;       // In the calendar on show.
      unsigned secondary = 0; // The AD day under a BS day (CLK-07); 0 for none.
      std::string name;       // For screen readers, where the number alone is not enough.
      bool in_month = false;
    };

  } // namespace

  CalendarPopup::CalendarPopup(config::Store& config, services::TimeService& time, std::function<void()> close)
      : config_(config), close_(std::move(close)), title_box_(Gtk::Orientation::VERTICAL, 0),
        previous_(glyphs::glyph("chevron-left"), "Previous month"),
        next_(glyphs::glyph("chevron-right"), "Next month") {
    add_css_class("shelly-popup");
    add_css_class("shelly-calendar-popup");

    today_ = calendar::today();
    selected_ = today_;
    // CLK-05: the calendar it opens in; AD where today's BS month cannot be drawn.
    const bool bs_today = month_of(System::Bs, today_).has_value();
    system_ = bs_today && config_.snapshot().get_string("widget.clock.calendar") == "bs" ? System::Bs : System::Ad;
    const Month shown = *month_of(system_, today_);
    year_ = shown.year;
    month_ = shown.month;

    // The month and year over the other calendar's months, then previous and next.
    auto* header = Gtk::make_managed<Gtk::Box>(Gtk::Orientation::HORIZONTAL, tokens::space_1);
    header->add_css_class("shelly-calendar-header");
    title_label_.add_css_class("shelly-calendar-month-title");
    title_label_.set_xalign(0.0F);
    title_label_.set_ellipsize(Pango::EllipsizeMode::END);
    span_label_.add_css_class("shelly-calendar-span");
    span_label_.set_xalign(0.0F);
    span_label_.set_ellipsize(Pango::EllipsizeMode::END);
    title_box_.append(title_label_);
    title_box_.append(span_label_);
    title_.add_css_class("shelly-calendar-title");
    title_.set_hexpand(true);
    title_.set_child(title_box_);
    title_.signal_clicked().connect([this] { go_today(); });
    header->append(title_);
    previous_.set_valign(Gtk::Align::CENTER);
    previous_.signal_clicked().connect([this] { change_month(-1, false); });
    header->append(previous_);
    next_.set_valign(Gtk::Align::CENTER);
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
    card_.add_css_class("shelly-calendar-card");
    card_.add(pages_);
    add(card_);

    // CLK-06: AD or BS, until the popup closes. Not offered where today has no BS date.
    system_switch_.add_option("ad", "AD");
    system_switch_.add_option("bs", "BS");
    system_switch_.set_hexpand(true);
    system_switch_.set_halign(Gtk::Align::FILL);
    set_accessible_label(system_switch_, "Calendar"); // NFR-06
    system_switch_.set_selected(system_ == System::Bs ? "bs" : "ad");
    system_switch_.signal_changed().connect([this](const std::string& id) {
      set_system(id == "bs" ? System::Bs : System::Ad);
    });
    system_switch_.set_visible(bs_today);
    add(system_switch_);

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

    connections_.push_back(config_.connect("widget.clock.show_week_numbers", [this] { show_month(0); }));
    // CFG-06: a new default applies to the open popup too.
    connections_.push_back(config_.connect("widget.clock.calendar", [this] {
      set_system(config_.snapshot().get_string("widget.clock.calendar") == "bs" ? System::Bs : System::Ad);
    }));

    // Midnight while open shows on the minute.
    watch_ = time.watch([this] { on_tick(); });

    show_month(0);

    // Keyboard focus starts on the selected day: today.
    connections_.push_back(signal_map().connect([this] {
      Glib::signal_idle().connect_once([this] {
        const std::optional<bikram_sambat::Date> date = bikram_sambat::from_gregorian(selected_);
        focus_day(system_ == System::Bs && date ? date->day : selected_.day);
      });
    }));
  }

  CalendarPopup::~CalendarPopup() {
    for (sigc::connection& connection : connections_) {
      connection.disconnect();
    }
  }

  std::optional<CalendarPopup::Month> CalendarPopup::month_of(System system, const calendar::Date& date) {
    if (system == System::Ad) {
      return Month{date.year, date.month};
    }
    const std::optional<bikram_sambat::Date> converted = bikram_sambat::from_gregorian(date);
    if (!converted || !bikram_sambat::can_show(converted->year, converted->month)) {
      return std::nullopt;
    }
    return Month{converted->year, converted->month};
  }

  bool CalendarPopup::can_step(int delta) const {
    if (system_ == System::Ad) {
      return true;
    }
    const calendar::Date target = calendar::add_months(year_, month_, delta);
    return bikram_sambat::can_show(target.year, target.month);
  }

  bool CalendarPopup::showing(const calendar::Date& date) const {
    const std::optional<Month> month = month_of(system_, date);
    return month && month->year == year_ && month->month == month_;
  }

  std::string CalendarPopup::span_text() const {
    if (system_ == System::Ad) {
      const calendar::Date first{year_, month_, 1};
      const calendar::Date last = calendar::add_days(calendar::add_months(year_, month_, 1), -1);
      const std::optional<bikram_sambat::Date> from = bikram_sambat::from_gregorian(first);
      const std::optional<bikram_sambat::Date> to = bikram_sambat::from_gregorian(last);
      if (!from || !to) {
        return {};
      }
      return span(bikram_sambat::month_name(from->month), from->year, bikram_sambat::month_name(to->month), to->year);
    }
    const std::optional<calendar::Date> first = bikram_sambat::to_gregorian({year_, month_, 1});
    const std::optional<unsigned> days = bikram_sambat::days_in_month(year_, month_);
    if (!first || !days) {
      return {};
    }
    const calendar::Date last = calendar::add_days(*first, static_cast<int>(*days) - 1);
    return span(calendar::month_name(first->month), first->year, calendar::month_name(last.month), last.year);
  }

  void CalendarPopup::set_system(System system) {
    if (!month_of(system, today_)) {
      return;
    }
    system_switch_.set_selected(system == System::Bs ? "bs" : "ad");
    if (system == system_) {
      return;
    }
    // The selected day stays in view when it is on show; otherwise the month on show's 1st.
    const calendar::Date anchor = [this] {
      if (showing(selected_)) {
        return selected_;
      }
      if (system_ == System::Ad) {
        return calendar::Date{year_, month_, 1};
      }
      return bikram_sambat::to_gregorian({year_, month_, 1}).value_or(today_);
    }();
    std::optional<Month> target = month_of(system, anchor);
    if (!target) {
      target = month_of(system, today_);
    }
    if (!target) {
      return;
    }
    system_ = system;
    year_ = target->year;
    month_ = target->month;
    show_month(0);
  }

  void CalendarPopup::on_tick() {
    const calendar::Date now = calendar::today();
    if (now == today_) {
      return;
    }
    // A selection on the old today follows to the new one (point 10).
    const bool follow = selected_ == today_;
    const bool showing_today = showing(today_);
    today_ = now;
    if (follow) {
      selected_ = now;
    }
    if (showing_today) {
      if (const std::optional<Month> month = month_of(system_, now)) {
        year_ = month->year;
        month_ = month->month;
      }
    }
    show_month(0);
  }

  void CalendarPopup::change_month(int delta, bool focus_grid) {
    if (!can_step(delta)) {
      return;
    }
    const calendar::Date target = calendar::add_months(year_, month_, delta);
    const unsigned focused_day = [this] {
      for (const DayButton& day : days_) {
        if (day.button->has_focus()) {
          return day.day;
        }
      }
      const std::optional<bikram_sambat::Date> date = bikram_sambat::from_gregorian(selected_);
      return system_ == System::Bs && date ? date->day : selected_.day;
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
    const std::optional<Month> month = month_of(system_, today_);
    if (!month || (selected_ == today_ && showing(today_))) {
      return;
    }
    selected_ = today_;
    year_ = month->year;
    month_ = month->month;
    show_month(0);
  }

  void CalendarPopup::select(const calendar::Date& date) {
    const std::optional<Month> target = month_of(system_, date);
    if (!target) {
      return;
    }
    const bool other_month = !showing(date);
    const int direction =
        (target->year * 12 + static_cast<int>(target->month)) > (year_ * 12 + static_cast<int>(month_)) ? 1 : -1;
    selected_ = date;
    year_ = target->year;
    month_ = target->month;
    show_month(other_month ? direction : 0);
    const std::optional<bikram_sambat::Date> converted = bikram_sambat::from_gregorian(date);
    focus_day(system_ == System::Bs && converted ? converted->day : date.day);
  }

  // Focuses the button of `day` in the shown month, or its last day when shorter.
  void CalendarPopup::focus_day(unsigned day) {
    Gtk::Button* target = nullptr;
    for (const DayButton& button : days_) {
      if (!button.in_month) {
        continue;
      }
      target = button.button; // The last in-month day so far.
      if (button.day == day) {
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
    title_label_.set_text(
        system_ == System::Bs ? bikram_sambat::month_title(year_, month_) : calendar::month_title(year_, month_)
    );
    const std::string other = span_text();
    span_label_.set_text(other);
    span_label_.set_visible(!other.empty());
    const bool on_today = selected_ == today_ && showing(today_);
    if (on_today) {
      clear_tooltip(title_);
    } else {
      set_tooltip(title_, "Today");
    }
    previous_.set_sensitive(can_step(-1));
    next_.set_sensitive(can_step(1));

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
        const std::optional<bikram_sambat::Date> date = bikram_sambat::from_gregorian(selected_);
        const unsigned day = system_ == System::Bs && date ? date->day : selected_.day;
        focus_day(showing(selected_) ? day : 1);
      }
    }
  }

  Gtk::Widget* CalendarPopup::build_month() {
    const config::Snapshot& settings = config_.snapshot();
    const bool week_numbers = settings.get_bool("widget.clock.show_week_numbers");
    const int first_weekday = time_format::locale_first_weekday();

    // The grid on show, in one shape for both calendars.
    std::array<ShownCell, 42> cells{};
    std::array<int, 6> weeks{};
    int grid_first_weekday = 0;
    if (system_ == System::Bs) {
      // can_step() keeps the month inside the table.
      const bikram_sambat::MonthGrid grid = *bikram_sambat::month_grid(year_, month_, first_weekday);
      grid_first_weekday = grid.first_weekday;
      weeks = grid.week_numbers;
      for (std::size_t index = 0; index < cells.size(); ++index) {
        const bikram_sambat::Cell& cell = grid.cells[index];
        cells[index] = ShownCell{
            cell.gregorian, cell.date.day, cell.gregorian.day,
            std::format(
                "{} {} {}, {} {}", cell.date.day, bikram_sambat::month_name(cell.date.month), cell.date.year,
                cell.gregorian.day, calendar::month_name(cell.gregorian.month)
            ),
            cell.in_month
        };
      }
    } else {
      const calendar::MonthGrid grid = calendar::month_grid(year_, month_, first_weekday);
      grid_first_weekday = grid.first_weekday;
      weeks = grid.week_numbers;
      for (std::size_t index = 0; index < cells.size(); ++index) {
        const calendar::Cell& cell = grid.cells[index];
        cells[index] = ShownCell{cell.date, cell.date.day, 0, {}, cell.in_month};
      }
    }

    auto* page = Gtk::make_managed<Gtk::Box>(Gtk::Orientation::HORIZONTAL, tokens::space_1);
    page->add_css_class("shelly-calendar-month");

    if (week_numbers) {
      // The ISO week of each row's Thursday, beside the grid with a divider.
      auto* weeks_column = Gtk::make_managed<Gtk::Grid>();
      weeks_column->add_css_class("shelly-calendar-weeks");
      weeks_column->set_row_spacing(tokens::space_1);
      weeks_column->attach(*Gtk::make_managed<Gtk::Label>(""), 0, 0); // Beside the weekday names.
      weeks_column->get_child_at(0, 0)->add_css_class("shelly-calendar-weekday");
      for (int row = 0; row < 6; ++row) {
        auto* label = Gtk::make_managed<Gtk::Label>(std::format("{:02}", weeks[static_cast<std::size_t>(row)]));
        label->add_css_class("shelly-calendar-week");
        label->set_valign(Gtk::Align::FILL);
        weeks_column->attach(*label, 0, row + 1);
      }
      page->append(*weeks_column);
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
      const int weekday = (grid_first_weekday + column) % 7;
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
    for (std::size_t index = 0; index < cells.size(); ++index) {
      const ShownCell& cell = cells[index];
      auto* button = Gtk::make_managed<Gtk::Button>();
      button->add_css_class("shelly-calendar-day");
      auto* number = Gtk::make_managed<Gtk::Label>(std::to_string(cell.day));
      if (cell.secondary != 0) {
        // CLK-07: the AD day, small, under the BS day.
        auto* stack = Gtk::make_managed<Gtk::Box>(Gtk::Orientation::VERTICAL, 0);
        stack->set_valign(Gtk::Align::CENTER);
        stack->append(*number);
        auto* gregorian = Gtk::make_managed<Gtk::Label>(std::to_string(cell.secondary));
        gregorian->add_css_class("shelly-calendar-day-secondary");
        stack->append(*gregorian);
        button->set_child(*stack);
        set_accessible_label(*button, cell.name); // NFR-06: both dates, not two bare numbers.
      } else {
        button->set_child(*number);
      }
      if (!cell.in_month) {
        // Never drawn as today or selected (as the reference).
        button->add_css_class("outside");
      } else if (cell.gregorian == selected_) {
        button->add_css_class("selected");
      } else if (cell.gregorian == today_) {
        button->add_css_class("today");
      }
      const calendar::Date date = cell.gregorian;
      button->signal_clicked().connect([this, date] { select(date); });
      const auto secondary = Gtk::GestureClick::create();
      secondary->set_button(GDK_BUTTON_SECONDARY);
      secondary->signal_pressed().connect([this](int, double, double) { open_calendar_app(); });
      button->add_controller(secondary);
      days->attach(*button, static_cast<int>(index % 7), static_cast<int>(index / 7) + 1);
      days_.push_back(DayButton{button, cell.day, cell.in_month});
    }
    page->append(*days);
    return page;
  }

} // namespace shelly::ui::bar
