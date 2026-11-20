#include "ui/widgets/workspaces/workspaces_widget.hpp"

#include "core/color.hpp"
#include "core/tokens.hpp"
#include "ui/components/accessible.hpp"
#include "ui/components/stylesheet.hpp"
#include "ui/components/tooltip.hpp"

#include <algorithm>
#include <cmath>
#include <format>
#include <string_view>

namespace shelly::ui::bar {

  namespace {

    using compositor::Indicator;
    using compositor::IndicatorState;

    // Proportions of the indicators (docs/parity/workspaces.md, "Geometry"). They are
    // the reference's, restated against the bar's text size because Shelly has a font
    // size setting where the reference has a scale.
    constexpr double kGlyphScale = 1.25;              // Indicator thickness: one bar glyph.
    constexpr double kFocusedPillLength = 2.2;        // Pills: the focused one, in thicknesses.
    constexpr double kFilledLabelScale = 11.0 / 14.0; // Label inside a fill, against the bar's text.
    constexpr double kLabelPadding = 0.3;             // Each side of a label, in thicknesses.
    // Pills without labels are dots (WS-13): half a glyph, the focused one three dots long.
    constexpr double kDotScale = 0.5;
    constexpr double kFocusedDotLength = 3.0;

    constexpr std::string_view kStateClasses[] = {"focused", "urgent", "occupied", "empty"};

    std::string_view state_class(IndicatorState state) {
      switch (state) {
      case IndicatorState::Focused:
        return "focused";
      case IndicatorState::Urgent:
        return "urgent";
      case IndicatorState::Occupied:
        return "occupied";
      case IndicatorState::Empty:
        return "empty";
      }
      return "empty";
    }

    // WS-13: a label sits inside its fill "in a contrasting colour". The four accents
    // have a partner made for that; any other fill gets whichever of the light and
    // dark tones reads better on it.
    Rgba label_color_on(std::string_view role, Rgba fill) {
      if (role == "primary") {
        return tokens::on_primary;
      }
      if (role == "secondary") {
        return tokens::on_secondary;
      }
      if (role == "tertiary") {
        return tokens::on_tertiary;
      }
      if (role == "error") {
        return tokens::on_error;
      }
      return readable_on(fill, tokens::on_surface, tokens::surface);
    }

  } // namespace

  WorkspacesWidget::WorkspacesWidget(const Context& context)
      : BarWidget(context, "workspaces"),
        row_(context.vertical() ? Gtk::Orientation::VERTICAL : Gtk::Orientation::HORIZONTAL, tokens::workspace_gap) {
    row_.add_css_class("shelly-workspaces");
    row_.add_css_class(context.vertical() ? "vertical" : "horizontal");
    row_.set_halign(Gtk::Align::CENTER);
    row_.set_valign(Gtk::Align::CENTER);
    append(row_);

    for (const char* key : {"widget.workspaces.type", "widget.workspaces.count"}) {
      watch(key, [this] { refresh(); });
    }
    for (const char* key : {"widget.workspaces.style", "widget.workspaces.show_labels", "bar.font_size"}) {
      watch(key, [this] {
        apply_style();
        refresh();
      });
    }
    for (const char* key :
         {"widget.workspaces.focused_color", "widget.workspaces.occupied_color", "widget.workspaces.empty_color",
          "widget.workspaces.urgent_color"}) {
      watch(key, [this] { apply_colors(); });
    }
    keep(compositor().signal_workspaces_changed().connect([this] { refresh(); }));
    keep(compositor().signal_availability_changed().connect([this] { refresh(); }));

    apply_style();
    apply_colors();
    refresh();
  }

  // WS-13: Minimal has nothing but its labels, so there they are always on.
  bool WorkspacesWidget::labels_shown() const {
    return settings().get_bool("widget.workspaces.show_labels")
        || settings().get_string("widget.workspaces.style") == "minimal";
  }

  void WorkspacesWidget::apply_style() {
    const std::string style = settings().get_string("widget.workspaces.style");
    if (!style_class_.empty()) {
      row_.remove_css_class(style_class_);
    }
    style_class_ = style;
    row_.add_css_class(style_class_);
    if (style == "minimal") {
      row_.remove_css_class("filled");
    } else {
      row_.add_css_class("filled");
    }
    // Minimal labels carry their own padding, so they sit closer together.
    row_.set_spacing(style == "minimal" ? tokens::workspace_gap_minimal : tokens::workspace_gap);
    apply_sizes();
  }

  // The indicator sizes for the current bar font, style and orientation, as custom
  // properties that bar.css reads. The same for every bar, so one fragment serves all.
  void WorkspacesWidget::apply_sizes() {
    const bool pills = settings().get_string("widget.workspaces.style") == "pills";
    const bool labels = labels_shown();
    const double font = bar_font_size();
    const double glyph = std::round(kGlyphScale * font);

    // With labels an indicator is one glyph thick and grows to fit its label. Without,
    // Pills are small dots; Circle and Rectangular stay one glyph in size.
    const bool dots = pills && !labels;
    const double thickness = dots ? std::round(kDotScale * glyph) : glyph;
    const double length = thickness;
    const double focused = !pills ? length : std::round((dots ? kFocusedDotLength : kFocusedPillLength) * thickness);
    // The label's padding belongs to the indicator's length, so it comes off the
    // minimum content size. On a vertical bar the label stays upright and needs none.
    const double padding = labels && !on_vertical_bar() ? std::round(kLabelPadding * thickness) : 0.0;
    // Minimal: a slot is max(thickness, label + 2 × space-1) long, as in the reference
    // (docs/parity/workspaces.md, "minimal"), so the padding comes off the minimum too.
    const int minimal_length = std::max(0, static_cast<int>(thickness) - 2 * tokens::space_1);

    set_runtime_css(
        "workspaces-size",
        std::format(
            ".shelly-workspaces {{ --shelly-ws-thickness: {}px; --shelly-ws-length: {}px; "
            "--shelly-ws-length-focused: {}px; --shelly-ws-label-size: {}px; --shelly-ws-label-padding: {}px; "
            "--shelly-ws-minimal-length: {}px; }}",
            static_cast<int>(thickness), static_cast<int>(std::max(0.0, length - 2 * padding)),
            static_cast<int>(std::max(0.0, focused - 2 * padding)),
            static_cast<int>(std::round(kFilledLabelScale * font)), static_cast<int>(padding), minimal_length
        )
    );
  }

  // WS-06 to WS-09, WS-15: a fill and a label colour for each state.
  void WorkspacesWidget::apply_colors() {
    std::string css = ".shelly-workspaces {";
    for (const std::string_view state : {"focused", "occupied", "empty", "urgent"}) {
      const std::string role = settings().get_string(std::format("widget.workspaces.{}_color", state));
      const Rgba fill = tokens::color_for_role(role).value_or(tokens::primary);
      css += std::format(
          " --shelly-ws-{0}: {1}; --shelly-ws-on-{0}: {2};", state, to_hex(fill), to_hex(label_color_on(role, fill))
      );
    }
    css += " }";
    set_runtime_css("workspaces-colors", css);
  }

  void WorkspacesWidget::refresh() {
    const compositor::Capabilities capabilities = compositor().capabilities();
    if (!capabilities.workspaces) {
      // WGT-03: this compositor does not report workspaces; the widget takes no space.
      set_available(false);
      return;
    }

    compositor::ModelOptions options;
    options.fixed = settings().get_string("widget.workspaces.type") == "fixed";
    options.count = static_cast<int>(settings().get_int("widget.workspaces.count"));
    options.global_numbers = capabilities.global_workspace_numbers;

    const std::vector<compositor::Workspace>& workspaces = compositor().workspaces();
    // Some compositors report "left workspace 2" and "entered workspace 3" as two
    // events. The list in between has no active workspace; drawing it would make the
    // focused indicator collapse and grow again on every switch.
    if (!options.fixed
        && !indicators_.empty()
        && !workspaces.empty()
        && !compositor::has_active_workspace(workspaces, context().output)) {
      return;
    }

    show(compositor::build_indicators(workspaces, context().output, options));
  }

  void WorkspacesWidget::show(const std::vector<Indicator>& indicators) {
    indicators_ = indicators;
    set_available(!indicators_.empty());

    // The same buttons are kept while the count stays, so a change of state is a change
    // of class and the length of the focused pill animates (WS-13).
    if (slots_.size() != indicators_.size()) {
      while (Gtk::Widget* child = row_.get_first_child()) {
        row_.remove(*child);
      }
      slots_.clear();
      for (std::size_t i = 0; i < indicators_.size(); ++i) {
        auto* label = Gtk::make_managed<Gtk::Label>();
        auto* button = Gtk::make_managed<Gtk::Button>();
        button->add_css_class("shelly-workspace");
        button->set_child(*label);
        button->set_focusable(false);
        button->set_halign(Gtk::Align::CENTER);
        button->set_valign(Gtk::Align::CENTER);
        // WS-11: a click switches to that workspace, an empty one included.
        button->signal_clicked().connect([this, i] {
          if (i < indicators_.size()) {
            activate(indicators_[i]);
          }
        });
        row_.append(*button);
        slots_.push_back(Slot{button, label});
      }
    }

    const bool labels = labels_shown();
    for (std::size_t i = 0; i < indicators_.size(); ++i) {
      const Indicator& indicator = indicators_[i];
      const Slot& slot = slots_[i];

      slot.label->set_text(indicator.label);
      slot.label->set_visible(labels);
      if (labels) {
        slot.button->add_css_class("labelled");
      } else {
        slot.button->remove_css_class("labelled");
      }

      // WS-14: one state at a time, resolved by the model.
      const std::string_view wanted = state_class(indicator.state);
      for (const std::string_view name : kStateClasses) {
        if (name == wanted) {
          slot.button->add_css_class(Glib::ustring{std::string{name}});
        } else {
          slot.button->remove_css_class(Glib::ustring{std::string{name}});
        }
      }
      set_side_tooltip(*slot.button, indicator.tooltip, inward()); // DS-41
      set_accessible_label(*slot.button, indicator.tooltip);       // NFR-06: also when no label shows
    }
  }

  void WorkspacesWidget::activate(const Indicator& indicator) {
    if (indicator.workspace) {
      compositor().switch_to(*indicator.workspace);
    } else {
      // A Fixed slot whose workspace does not exist yet (WS-10, WS-11).
      compositor().switch_to_number(indicator.number, context().output);
    }
  }

  // WS-12: up is the previous workspace, down the next.
  void WorkspacesWidget::scroll(int steps) {
    const bool wrap = settings().get_bool("widget.workspaces.scroll_wrap");
    const std::optional<std::size_t> target = compositor::scroll_target(indicators_, steps, wrap);
    if (target) {
      activate(indicators_[*target]);
    }
  }

} // namespace shelly::ui::bar
