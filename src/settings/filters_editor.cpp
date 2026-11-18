#include "settings/filters_editor.hpp"

#include "core/config/snapshot.hpp"
#include "core/glyphs.hpp"
#include "core/tokens.hpp"
#include "ui/components/icon_button.hpp"
#include "ui/components/stepper.hpp"
#include "ui/components/switch.hpp"
#include "ui/components/text_field.hpp"
#include "ui/components/tooltip.hpp"

#include <algorithm>
#include <format>
#include <glibmm/main.h>
#include <gtk/gtk.h>
#include <gtkmm/gestureclick.h>
#include <gtkmm/revealer.h>
#include <gtkmm/root.h>
#include <gtkmm/togglebutton.h>
#include <iterator>
#include <regex>
#include <utility>

namespace shelly::settings {

  namespace {

    constexpr std::string_view kFamily = "notification.filter";
    constexpr std::string_view kOrderKey = "notification.filter_order";
    constexpr std::string_view kNameBase = "filter";
    constexpr std::string_view kSeparator = " \xC2\xB7 "; // " · " between what a filter matches and what it does.
    // A duration switched on starts at the reference's default timeout (docs/parity/
    // notifications.md, Daemon: "below 0 -> 6000 ms").
    constexpr int kDefaultDurationMs = 6000;
    constexpr int kDurationStepMs = 500;

    std::string member_path(const std::string& name) { return std::format("{}.{}", kFamily, name); }

    std::string field_key(const std::string& name, std::string_view field) {
      return std::format("{}.{}.{}", kFamily, name, field);
    }

    // The declaration of a filter field or of the order, for labels, descriptions and
    // ranges (CFG-02).
    const config::Setting& setting_for(const std::string& key) {
      static const config::Setting kMissing;
      const config::Setting* setting = config::Schema::instance().find(key);
      return setting != nullptr ? *setting : kMissing;
    }

    const config::Setting& field_setting(std::string_view field) {
      return setting_for(std::format("{}.{}.{}", kFamily, config::kMemberPlaceholder, field));
    }

    bool list_has(const std::vector<std::string>& list, std::string_view item) {
      return std::ranges::find(list, item) != list.end();
    }

    void set_accessible_label(Gtk::Widget& widget, const std::string& label) {
      gtk_accessible_update_property(GTK_ACCESSIBLE(widget.gobj()), GTK_ACCESSIBLE_PROPERTY_LABEL, label.c_str(), -1);
    }

    // Why a content pattern cannot be used; empty when it can. Compiled as the shell does
    // it, where an invalid pattern makes the filter never match (NOT-07).
    std::string pattern_error(const std::string& pattern) {
      if (pattern.empty()) {
        return {};
      }
      try {
        [[maybe_unused]] const std::regex compiled(pattern, std::regex::ECMAScript | std::regex::icase);
      } catch (const std::regex_error& error) {
        std::string reason = error.what();
        if (!reason.empty() && reason.back() != '.') {
          reason += '.';
        }
        return reason.empty() ? std::string{"Not a valid regular expression."}
                              : "Not a valid regular expression. " + reason;
      }
      return {};
    }

    // What the filter matches: the app, else the content pattern.
    std::string title_for(const config::Member& member) {
      const std::string& match = member.get_string("match");
      if (match.find_first_not_of(" \t") != std::string::npos) {
        return match;
      }
      const std::string& pattern = member.get_string("match_content");
      return pattern.empty() ? std::string{"Unnamed filter"} : pattern;
    }

    // What the filter does to what it matches, in the order of its fields.
    std::string effects_for(const config::Member& member) {
      if (!member.get_bool("enabled")) {
        return "disabled";
      }
      const bool toast = member.get_bool("show_toast");
      const bool history = member.get_bool("save_history");
      if (!toast && !history) {
        return "blocked";
      }
      std::vector<std::string_view> parts;
      if (toast) {
        parts.emplace_back("toast");
      }
      if (history) {
        parts.emplace_back("history");
      }
      if (member.get_bool("bypass_dnd")) {
        parts.emplace_back("DND bypass");
      }
      if (!member.get_bool("allow_permanent")) {
        parts.emplace_back("not permanent");
      }
      std::string out;
      for (const std::string_view part : parts) {
        if (!out.empty()) {
          out += ", ";
        }
        out += part;
      }
      return out;
    }

  } // namespace

  // ---- One filter -----------------------------------------------------------------------------

  // The summary line, and below it, while open, the filter's fields as rows.
  class FiltersEditor::FilterRow : public Gtk::Box {
  public:
    FilterRow(FiltersEditor& editor, std::string name);

    // Shows the member's values. Text being typed into a field stays until it is committed.
    void update(const config::Member& member);
    void set_open(bool open);
    void focus_form() { match_->entry().grab_focus(); }

  private:
    void write(std::string_view field, std::optional<config::Value> value) {
      editor_.write_field(name_, field, std::move(value));
    }
    void write_urgencies();
    void add_field(Gtk::Box& form, std::string_view field, Gtk::Widget& control);

    FiltersEditor& editor_;
    std::string name_;
    // All managed, children of this box.
    Gtk::Box* summary_ = nullptr;
    Gtk::Label* title_ = nullptr;
    Gtk::Label* effects_ = nullptr;
    ui::Switch* enabled_ = nullptr;
    ui::IconButton* edit_ = nullptr;
    Gtk::Revealer* revealer_ = nullptr;
    ui::TextField* match_ = nullptr;
    ui::TextField* content_ = nullptr;
    ui::Switch* toast_ = nullptr;
    ui::Switch* history_ = nullptr;
    ui::Switch* bypass_ = nullptr;
    ui::Switch* permanent_ = nullptr;
    ui::Switch* override_ = nullptr;
    ui::Stepper* duration_ = nullptr;
    std::vector<std::pair<std::string, Gtk::ToggleButton*>> urgencies_; // By value: "low", ...
    // The stored text each field last showed, so a refresh does not overwrite typing.
    std::string shown_match_;
    std::string shown_content_;
    bool updating_ = false;
  };

  FiltersEditor::FilterRow::FilterRow(FiltersEditor& editor, std::string name)
      : Gtk::Box(Gtk::Orientation::VERTICAL, 0), editor_(editor), name_(std::move(name)) {
    add_css_class("shelly-settings-filter");

    // "Slack · toast, history", the switch, edit and delete.
    auto* header = Gtk::make_managed<Gtk::Box>(Gtk::Orientation::HORIZONTAL, tokens::space_2);
    header->add_css_class("shelly-settings-filter-header");
    summary_ = Gtk::make_managed<Gtk::Box>(Gtk::Orientation::HORIZONTAL, 0);
    summary_->set_hexpand(true);
    summary_->set_valign(Gtk::Align::CENTER);
    title_ = Gtk::make_managed<Gtk::Label>();
    title_->set_xalign(0.0F);
    title_->set_ellipsize(Pango::EllipsizeMode::END);
    summary_->append(*title_);
    effects_ = Gtk::make_managed<Gtk::Label>();
    effects_->add_css_class("shelly-dim");
    effects_->set_xalign(0.0F);
    effects_->set_ellipsize(Pango::EllipsizeMode::END);
    summary_->append(*effects_);
    // A click on the summary opens the fields too: a larger target than the button.
    const auto click = Gtk::GestureClick::create();
    click->signal_released().connect([this](int, double, double) { editor_.toggle_form(name_); });
    summary_->add_controller(click);
    header->append(*summary_);

    const config::Setting& enabled = field_setting("enabled");
    enabled_ = Gtk::make_managed<ui::Switch>();
    set_accessible_label(*enabled_, enabled.label);
    ui::set_tooltip(*enabled_, enabled.label);
    enabled_->property_active().signal_changed().connect([this] {
      if (!updating_) {
        write("enabled", config::Value{enabled_->get_active()});
      }
    });
    header->append(*enabled_);

    edit_ = Gtk::make_managed<ui::IconButton>(glyphs::glyph("pencil"), "Edit filter", ui::IconButton::Size::Small);
    edit_->signal_clicked().connect([this] { editor_.toggle_form(name_); });
    header->append(*edit_);

    auto* delete_button =
        Gtk::make_managed<ui::IconButton>(glyphs::glyph("trash"), "Delete filter", ui::IconButton::Size::Small);
    delete_button->signal_clicked().connect([this] { editor_.remove_filter(name_); });
    header->append(*delete_button);
    append(*header);

    // The fields, in the schema's order (NOT-07).
    auto* form = Gtk::make_managed<Gtk::Box>(Gtk::Orientation::VERTICAL, 0);
    form->add_css_class("shelly-settings-filter-form");

    match_ = Gtk::make_managed<ui::TextField>();
    match_->set_size_request(tokens::field_width, -1);
    match_->set_placeholder("Application name");
    set_accessible_label(match_->entry(), field_setting("match").label);
    match_->signal_committed().connect([this](const Glib::ustring& text) {
      write("match", config::Value{text.raw()});
    });
    add_field(*form, "match", *match_);

    content_ = Gtk::make_managed<ui::TextField>();
    content_->set_size_request(tokens::field_width, -1);
    content_->set_placeholder("Regular expression");
    set_accessible_label(content_->entry(), field_setting("match_content").label);
    content_->signal_committed().connect([this](const Glib::ustring& text) {
      // Not written: the field keeps the text, marked, until it is fixed (as SettingRow).
      if (const std::string error = pattern_error(text.raw()); !error.empty()) {
        content_->set_error(error);
        return;
      }
      write("match_content", config::Value{text.raw()});
    });
    add_field(*form, "match_content", *content_);

    const auto add_switch = [this, form](std::string_view field) {
      auto* toggle = Gtk::make_managed<ui::Switch>();
      set_accessible_label(*toggle, field_setting(field).label);
      toggle->property_active().signal_changed().connect([this, toggle, field] {
        if (!updating_) {
          write(field, config::Value{toggle->get_active()});
        }
      });
      add_field(*form, field, *toggle);
      return toggle;
    };
    toast_ = add_switch("show_toast");
    history_ = add_switch("save_history");
    bypass_ = add_switch("bypass_dnd");
    permanent_ = add_switch("allow_permanent");

    // The duration is optional: the switch says whether it is set, the stepper what to.
    const config::Setting& duration = field_setting("override_duration");
    duration_ = Gtk::make_managed<ui::Stepper>(
        static_cast<int>(duration.minimum.value_or(0.0)), static_cast<int>(duration.maximum.value_or(0.0)),
        kDurationStepMs
    );
    duration_->set_unit(duration.unit.empty() ? std::string{} : " " + duration.unit);
    duration_->set_value(kDefaultDurationMs);
    duration_->signal_value_changed().connect([this](int value) {
      if (override_->get_active()) {
        write("override_duration", config::Value{static_cast<std::int64_t>(value)});
      }
    });
    override_ = Gtk::make_managed<ui::Switch>();
    set_accessible_label(*override_, duration.label);
    override_->property_active().signal_changed().connect([this] {
      if (updating_) {
        return;
      }
      const bool on = override_->get_active();
      duration_->set_sensitive(on);
      if (on) {
        write("override_duration", config::Value{static_cast<std::int64_t>(duration_->value())});
      } else {
        write("override_duration", std::nullopt); // Unset: the notification's own timeout.
      }
    });
    auto* duration_controls = Gtk::make_managed<Gtk::Box>(Gtk::Orientation::HORIZONTAL, tokens::space_2);
    duration_controls->append(*duration_);
    duration_controls->append(*override_);
    add_field(*form, "override_duration", *duration_controls);

    // Not a Segmented: any number of urgencies can be chosen. Same look.
    auto* urgencies = Gtk::make_managed<Gtk::Box>(Gtk::Orientation::HORIZONTAL, 0);
    urgencies->add_css_class("shelly-segmented");
    urgencies->set_homogeneous(true);
    for (const config::Choice& choice : field_setting("allowed_urgencies").choices) {
      auto* button = Gtk::make_managed<Gtk::ToggleButton>(choice.label);
      button->add_css_class("shelly-segment");
      button->signal_toggled().connect([this] {
        if (!updating_) {
          write_urgencies();
        }
      });
      urgencies->append(*button);
      urgencies_.emplace_back(choice.value, button);
    }
    add_field(*form, "allowed_urgencies", *urgencies);

    revealer_ = Gtk::make_managed<Gtk::Revealer>();
    revealer_->set_transition_type(Gtk::RevealerTransitionType::SLIDE_DOWN);
    revealer_->set_transition_duration(tokens::motion_popup_ms);
    revealer_->set_child(*form);
    append(*revealer_);
    set_open(false);
  }

  void FiltersEditor::FilterRow::add_field(Gtk::Box& form, std::string_view field, Gtk::Widget& control) {
    const config::Setting& setting = field_setting(field);
    auto* row = Gtk::make_managed<ui::Row>(setting.label, setting.description);
    row->set_control(control);
    form.append(*row);
  }

  void FiltersEditor::FilterRow::update(const config::Member& member) {
    updating_ = true;
    const bool enabled = member.get_bool("enabled");
    title_->set_text(title_for(member));
    effects_->set_text(std::string{kSeparator} + effects_for(member));
    if (enabled) {
      summary_->remove_css_class("shelly-settings-dimmed");
    } else {
      summary_->add_css_class("shelly-settings-dimmed");
    }
    enabled_->set_active(enabled);

    // Only a new stored value replaces what a field shows.
    if (const std::string& match = member.get_string("match"); match != shown_match_) {
      match_->set_text(match);
      shown_match_ = match;
    }
    if (const std::string& pattern = member.get_string("match_content"); pattern != shown_content_) {
      content_->set_text(pattern);
      content_->set_error(pattern_error(pattern)); // Written by hand: say why it never matches.
      shown_content_ = pattern;
    }

    toast_->set_active(member.get_bool("show_toast"));
    history_->set_active(member.get_bool("save_history"));
    bypass_->set_active(member.get_bool("bypass_dnd"));
    permanent_->set_active(member.get_bool("allow_permanent"));

    const bool overridden = member.is_set("override_duration");
    override_->set_active(overridden);
    if (overridden) {
      duration_->set_value(static_cast<int>(member.get_int("override_duration")));
    }
    duration_->set_sensitive(overridden);

    // None listed lets every urgency through, so all of them show as chosen.
    const config::StringList& allowed = member.get_list("allowed_urgencies");
    for (const auto& [value, button] : urgencies_) {
      button->set_active(allowed.empty() || list_has(allowed, value));
    }
    updating_ = false;
  }

  void FiltersEditor::FilterRow::set_open(bool open) {
    // Closing with the keyboard inside the fields leaves it on the button that reopens them.
    if (!open && revealer_->get_reveal_child()) {
      Gtk::Root* root = get_root();
      Gtk::Widget* focus = root != nullptr ? root->get_focus() : nullptr;
      if (focus != nullptr && focus->is_ancestor(*revealer_)) {
        edit_->grab_focus();
      }
    }
    revealer_->set_reveal_child(open);
    edit_->set_name_text(open ? "Close filter" : "Edit filter");
    gtk_accessible_update_state(GTK_ACCESSIBLE(edit_->gobj()), GTK_ACCESSIBLE_STATE_EXPANDED, open ? TRUE : FALSE, -1);
  }

  void FiltersEditor::FilterRow::write_urgencies() {
    config::StringList chosen;
    for (const auto& [value, button] : urgencies_) {
      if (button->get_active()) {
        chosen.push_back(value);
      }
    }
    // All of them, or none, lets every urgency through: both are written as [].
    if (chosen.size() == urgencies_.size()) {
      chosen.clear();
    }
    write("allowed_urgencies", config::Value{std::move(chosen)});
  }

  // ---- The editor -----------------------------------------------------------------------------

  FiltersEditor::FiltersEditor(Context& context)
      : Gtk::Box(Gtk::Orientation::VERTICAL, 0), context_(context),
        header_(setting_for(std::string{kOrderKey}).label, setting_for(std::string{kOrderKey}).description),
        body_(Gtk::Orientation::VERTICAL, tokens::space_2),
        add_("Add filter", ui::Button::Variant::Default, glyphs::glyph("plus")) {
    add_css_class("shelly-settings-filters");
    append(header_);

    body_.add_css_class("shelly-settings-filters-body");
    // A move is written once the list has settled.
    list_.signal_changed().connect([this] {
      if (!updating_ && !commit_idle_.connected()) {
        commit_idle_ = Glib::signal_idle().connect([this] {
          commit_order();
          return false;
        });
      }
    });
    body_.append(list_);

    empty_.set_text("No filters. Every notification shows a toast and is kept.");
    empty_.add_css_class("shelly-caption");
    empty_.add_css_class("shelly-dim");
    empty_.add_css_class("shelly-settings-filters-empty");
    empty_.set_xalign(0.0F);
    empty_.set_wrap(true);
    body_.append(empty_);

    add_.set_halign(Gtk::Align::START);
    add_.signal_clicked().connect([this] { add_filter(); });
    body_.append(add_);
    append(body_);

    connections_.push_back(context_.store.connect(kFamily, [this] { schedule_refresh(); }));
    connections_.push_back(context_.store.connect(kOrderKey, [this] { schedule_refresh(); }));
    refresh();
  }

  FiltersEditor::~FiltersEditor() {
    for (sigc::connection& connection : connections_) {
      connection.disconnect();
    }
    if (commit_idle_.connected()) {
      commit_order(); // A move made just before the window closed is still written.
    }
    refresh_idle_.disconnect(); // Last: a refused write above asks for one.
  }

  // A change arrives while the button that made it is still emitting; rebuilding the list
  // then would destroy that button under its own handler. One refresh once the main loop
  // is idle covers every key a change touched.
  void FiltersEditor::schedule_refresh() {
    if (!refresh_idle_.connected()) {
      refresh_idle_ = Glib::signal_idle().connect([this] {
        refresh();
        return false;
      });
    }
  }

  void FiltersEditor::refresh() {
    if (commit_idle_.connected()) {
      commit_order(); // A move not written yet would be undone below.
    }
    refresh_idle_.disconnect();

    const std::vector<std::string> order = effective_order();
    if (!list_has(order, open_)) {
      open_.clear();
    }

    // Moves keep the rows, and with them what is being typed; new or removed filters
    // rebuild the list.
    const std::vector<std::string> shown = list_.ids();
    std::vector<std::string> shown_sorted = shown;
    std::vector<std::string> order_sorted = order;
    std::ranges::sort(shown_sorted);
    std::ranges::sort(order_sorted);
    if (shown_sorted != order_sorted) {
      rebuild(order);
    } else if (shown != order) {
      updating_ = true;
      for (std::size_t i = 0; i < order.size(); ++i) {
        list_.move_row(order[i], static_cast<int>(i));
      }
      updating_ = false;
    }

    for (const config::Member& member : context_.store.snapshot().members(kFamily)) {
      if (const auto found = rows_.find(member.name); found != rows_.end()) {
        found->second->update(member);
      }
    }
    list_.set_visible(!order.empty());
    empty_.set_visible(order.empty());

    if (pending_focus_) {
      const PendingFocus focus = std::move(*pending_focus_);
      pending_focus_.reset();
      const auto row = rows_.find(focus.name);
      if (focus.target == PendingFocus::Target::Form && row != rows_.end()) {
        row->second->focus_form();
      } else if (focus.target == PendingFocus::Target::Row && row != rows_.end()) {
        list_.focus_row(focus.name);
      } else {
        add_.grab_focus();
      }
    }
  }

  void FiltersEditor::rebuild(const std::vector<std::string>& order) {
    list_.remove_all_rows();
    rows_.clear();
    for (const std::string& name : order) {
      auto* row = Gtk::make_managed<FilterRow>(*this, name);
      row->set_open(name == open_); // Before it is shown, so it opens without a slide.
      list_.append_row(name, *row);
      // The list centres its drag handle on the row; with the fields open that is the
      // middle of the form. Keep it beside the summary line: the handle is the first
      // child of the line that holds the row (settings.css gives it the line's height).
      if (Gtk::Widget* line = row->get_parent(); line != nullptr) {
        if (Gtk::Widget* handle = line->get_first_child(); handle != nullptr && handle != row) {
          handle->set_valign(Gtk::Align::START);
        }
      }
      rows_.emplace(name, row);
    }
  }

  void FiltersEditor::commit_order() {
    commit_idle_.disconnect();
    std::vector<std::string> ids = list_.ids();
    std::erase_if(ids, [this](const std::string& name) { return !has_member(name); });
    if (ids != context_.store.snapshot().get_list(kOrderKey) && !context_.store.set(kOrderKey, config::Value{ids})) {
      schedule_refresh(); // Refused: show what is really in effect.
    }
  }

  void FiltersEditor::add_filter() {
    if (commit_idle_.connected()) {
      commit_order();
    }
    // "filter", then "filter-2", ...: not a filter yet, nor a stale name in the order.
    const config::StringList& stored = context_.store.snapshot().get_list(kOrderKey);
    std::string name{kNameBase};
    for (int n = 2; has_member(name) || list_has(stored, name); ++n) {
      name = std::format("{}-{}", kNameBase, n);
    }
    if (!config::is_member_name(name)) {
      return; // Cannot happen: the base is a bare key.
    }

    // At the end of the order, as one change with the table itself.
    std::vector<std::string> order = effective_order();
    order.push_back(name);
    std::vector<config::Change> changes;
    changes.push_back(config::Change{field_key(name, "enabled"), config::Value{true}});
    changes.push_back(config::Change{std::string{kOrderKey}, config::Value{std::move(order)}});
    if (context_.store.set_all(std::move(changes))) {
      open_ = name;
      pending_focus_ = PendingFocus{PendingFocus::Target::Form, name};
    }
  }

  void FiltersEditor::remove_filter(const std::string& row_name) {
    const std::string name = row_name; // The row's own string goes with the row.
    if (commit_idle_.connected()) {
      commit_order();
    }
    // The keyboard moves on to the next filter, else the previous, else Add filter.
    const std::vector<std::string> order = effective_order();
    std::string neighbour;
    if (const auto at = std::ranges::find(order, name); at != order.end()) {
      if (std::next(at) != order.end()) {
        neighbour = *std::next(at);
      } else if (at != order.begin()) {
        neighbour = *std::prev(at);
      }
    }

    // The table and its place in the order go together.
    config::StringList stored = context_.store.snapshot().get_list(kOrderKey);
    std::vector<config::Change> changes;
    changes.push_back(config::Change{member_path(name), std::nullopt});
    if (std::erase(stored, name) > 0) {
      changes.push_back(config::Change{std::string{kOrderKey}, config::Value{std::move(stored)}});
    }
    if (!context_.store.set_all(std::move(changes))) {
      schedule_refresh();
      return;
    }
    if (open_ == name) {
      open_.clear();
    }
    pending_focus_ = neighbour.empty() ? PendingFocus{PendingFocus::Target::Add, {}}
                                       : PendingFocus{PendingFocus::Target::Row, neighbour};
  }

  void FiltersEditor::toggle_form(const std::string& name) {
    const std::string next = open_ == name ? std::string{} : name;
    if (const auto open = rows_.find(open_); open != rows_.end()) {
      open->second->set_open(false);
    }
    open_ = next;
    if (const auto row = rows_.find(open_); row != rows_.end()) {
      row->second->set_open(true);
    }
  }

  bool FiltersEditor::write_field(const std::string& name, std::string_view field, std::optional<config::Value> value) {
    const std::vector<config::Member>& members = context_.store.snapshot().members(kFamily);
    const auto member = std::ranges::find(members, name, &config::Member::name);
    if (member == members.end()) {
      schedule_refresh();
      return false;
    }
    // Unchanged: the store emits nothing, so put the controls back to what is stored.
    const config::Value& wanted = value ? *value : field_setting(field).fallback;
    if (member->get(field) == wanted) {
      schedule_refresh();
      return true;
    }
    const std::string key = field_key(name, field);
    const bool written = value ? context_.store.set(key, std::move(*value)) : context_.store.reset(key);
    if (!written) {
      schedule_refresh(); // Refused: show what is really in effect.
    }
    return written;
  }

  bool FiltersEditor::has_member(const std::string& name) const {
    const std::vector<config::Member>& members = context_.store.snapshot().members(kFamily);
    return std::ranges::find(members, name, &config::Member::name) != members.end();
  }

  std::vector<std::string> FiltersEditor::effective_order() const {
    const config::Snapshot& snapshot = context_.store.snapshot();
    const std::vector<config::Member>& members = snapshot.members(kFamily);
    std::vector<std::string> order;
    for (const std::string& name : snapshot.get_list(kOrderKey)) {
      if (has_member(name) && !list_has(order, name)) {
        order.push_back(name);
      }
    }
    for (const config::Member& member : members) {
      if (!list_has(order, member.name)) {
        order.push_back(member.name);
      }
    }
    return order;
  }

} // namespace shelly::settings
