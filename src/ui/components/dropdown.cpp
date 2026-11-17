#include "ui/components/dropdown.hpp"

#include "core/tokens.hpp"

namespace shelly::ui {

  namespace {

    // Tallest the list grows before it scrolls: eight rows of control height.
    constexpr int kMaxListHeight = tokens::control_height * 8;

  } // namespace

  Dropdown::Dropdown()
      : Gtk::Box(Gtk::Orientation::HORIZONTAL, 0), chevron_(glyphs::glyph("chevron-down"), IconSize::Small) {
    add_css_class("shelly-dropdown");
    set_halign(Gtk::Align::END);
    set_valign(Gtk::Align::CENTER);

    auto* content = Gtk::make_managed<Gtk::Box>(Gtk::Orientation::HORIZONTAL, tokens::space_2);
    button_label_.set_xalign(0.0F);
    button_label_.set_hexpand(true);
    button_label_.set_ellipsize(Pango::EllipsizeMode::END);
    content->append(button_swatch_);
    content->append(button_label_);
    content->append(chevron_);
    button_.set_child(*content);
    button_.add_css_class("shelly-dropdown-button");
    append(button_);

    list_.add_css_class("shelly-dropdown-list");
    list_.set_selection_mode(Gtk::SelectionMode::NONE);
    list_.set_activate_on_single_click(true);
    list_.signal_row_activated().connect(sigc::mem_fun(*this, &Dropdown::on_row_activated));
    list_.set_header_func([this](Gtk::ListBoxRow* row, Gtk::ListBoxRow*) {
      const auto index = static_cast<std::size_t>(row->get_index());
      if (index >= items_.size()) {
        return;
      }
      const Glib::ustring& group = items_[index].group;
      const bool starts_group = !group.empty() && (index == 0 || items_[index - 1].group != group);
      if (!starts_group) {
        row->unset_header();
        return;
      }
      auto* heading = Gtk::make_managed<Gtk::Label>(group);
      heading->add_css_class("shelly-dropdown-heading");
      heading->set_xalign(0.0F);
      row->set_header(*heading);
    });

    scroll_.set_policy(Gtk::PolicyType::NEVER, Gtk::PolicyType::AUTOMATIC);
    scroll_.set_propagate_natural_height(true);
    scroll_.set_propagate_natural_width(true);
    scroll_.set_max_content_height(kMaxListHeight);
    scroll_.add_css_class("shelly-scroll");
    scroll_.set_child(list_);

    popover_.add_css_class("shelly-dropdown-popover");
    popover_.set_has_arrow(false);
    popover_.set_position(Gtk::PositionType::BOTTOM);
    popover_.set_offset(0, tokens::space_1);
    popover_.set_child(scroll_);
    popover_.set_parent(button_);
    popover_.signal_closed().connect([this] { button_.set_active(false); });

    button_.signal_toggled().connect(sigc::mem_fun(*this, &Dropdown::on_toggled));
  }

  Dropdown::~Dropdown() {
    // Members go in reverse order, so items_ is gone before the popover and its list
    // are disposed; the list must not call back into the header function then.
    list_.unset_header_func();
    popover_.unparent();
  }

  void Dropdown::set_items(std::vector<Item> items) {
    const std::string previous = selected();
    items_ = std::move(items);
    selected_.reset();
    for (std::size_t i = 0; i < items_.size(); ++i) {
      if (items_[i].id == previous) {
        selected_ = i;
      }
    }
    if (!selected_ && !items_.empty()) {
      selected_ = 0;
    }
    rebuild();
    refresh_button();
  }

  void Dropdown::set_selected(const std::string& id) {
    for (std::size_t i = 0; i < items_.size(); ++i) {
      if (items_[i].id == id) {
        selected_ = i;
        refresh_button();
        refresh_checks();
        return;
      }
    }
  }

  std::string Dropdown::selected() const { return selected_ ? items_[*selected_].id : std::string{}; }

  void Dropdown::rebuild() {
    list_.remove_all();
    checks_.clear();

    for (const Item& item : items_) {
      auto* row_content = Gtk::make_managed<Gtk::Box>(Gtk::Orientation::HORIZONTAL, tokens::space_2);
      row_content->add_css_class("shelly-dropdown-item");
      row_content->append(*Gtk::make_managed<Swatch>(item.swatch));

      auto* label = Gtk::make_managed<Gtk::Label>(item.label);
      label->set_xalign(0.0F);
      label->set_hexpand(true);
      row_content->append(*label);

      auto* check = Gtk::make_managed<Icon>(glyphs::glyph("check"), IconSize::Small);
      row_content->append(*check);
      checks_.push_back(check);

      list_.append(*row_content);
    }
    list_.invalidate_headers();
    refresh_checks();
  }

  void Dropdown::refresh_button() {
    if (!selected_) {
      button_label_.set_text("");
      button_swatch_.set_color(std::nullopt);
      return;
    }
    const Item& item = items_[*selected_];
    button_label_.set_text(item.label);
    button_swatch_.set_color(item.swatch);
  }

  void Dropdown::refresh_checks() {
    for (std::size_t i = 0; i < checks_.size(); ++i) {
      // Invisible rather than hidden: every row keeps the same width.
      checks_[i]->set_opacity(selected_ && *selected_ == i ? 1.0 : 0.0);
    }
  }

  void Dropdown::on_row_activated(Gtk::ListBoxRow* row) {
    const auto index = static_cast<std::size_t>(row->get_index());
    popover_.popdown();
    if (index >= items_.size() || (selected_ && *selected_ == index)) {
      return;
    }
    selected_ = index;
    refresh_button();
    refresh_checks();
    signal_changed_.emit(items_[index].id);
  }

  void Dropdown::on_toggled() {
    if (!button_.get_active()) {
      popover_.popdown();
      return;
    }
    // At least as wide as the button, so the list lines up with it.
    scroll_.set_min_content_width(button_.get_width());
    popover_.popup();
    if (selected_) {
      if (Gtk::ListBoxRow* row = list_.get_row_at_index(static_cast<int>(*selected_))) {
        row->grab_focus();
      }
    }
  }

} // namespace shelly::ui
