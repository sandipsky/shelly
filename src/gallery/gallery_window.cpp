#include "gallery/gallery_window.hpp"

#include "core/color.hpp"
#include "core/glyphs.hpp"
#include "core/tokens.hpp"
#include "shelly_build_config.hpp"
#include "ui/components/button.hpp"
#include "ui/components/card.hpp"
#include "ui/components/chip.hpp"
#include "ui/components/chip_group.hpp"
#include "ui/components/color_button.hpp"
#include "ui/components/dropdown.hpp"
#include "ui/components/empty_state.hpp"
#include "ui/components/font_dropdown.hpp"
#include "ui/components/icon.hpp"
#include "ui/components/icon_button.hpp"
#include "ui/components/panel.hpp"
#include "ui/components/progress_bar.hpp"
#include "ui/components/reorderable_list.hpp"
#include "ui/components/rotated_bin.hpp"
#include "ui/components/row.hpp"
#include "ui/components/scroll_area.hpp"
#include "ui/components/segmented.hpp"
#include "ui/components/slider.hpp"
#include "ui/components/spinner.hpp"
#include "ui/components/stepper.hpp"
#include "ui/components/stylesheet.hpp"
#include "ui/components/swatch.hpp"
#include "ui/components/switch.hpp"
#include "ui/components/text_field.hpp"
#include "ui/components/toast.hpp"
#include "ui/components/tooltip.hpp"

#include <format>
#include <gtkmm/drawingarea.h>
#include <gtkmm/image.h>
#include <gtkmm/label.h>
#include <memory>
#include <numbers>
#include <string>
#include <vector>

namespace shelly::gallery {

  namespace {

    using namespace shelly::ui;
    using glyphs::glyph;

    enum class Forced { Rest, Hover, Pressed, Focused, Disabled };

    const char* forced_name(Forced state) {
      switch (state) {
      case Forced::Rest:
        return "Rest";
      case Forced::Hover:
        return "Hover";
      case Forced::Pressed:
        return "Pressed";
      case Forced::Focused:
        return "Focused";
      case Forced::Disabled:
        return "Disabled";
      }
      return "";
    }

    constexpr Forced kAllStates[] = {Forced::Rest, Forced::Hover, Forced::Pressed, Forced::Focused, Forced::Disabled};

    // Pins a widget in one state so a screenshot shows it. Forced samples do not react
    // to the pointer; the "Rest" samples stay live.
    void force(Gtk::Widget& widget, Forced state) {
      if (state == Forced::Rest) {
        return;
      }
      if (state == Forced::Disabled) {
        widget.set_sensitive(false);
        return;
      }
      widget.set_can_target(false);
      widget.set_focusable(false);
      switch (state) {
      case Forced::Hover:
        widget.set_state_flags(Gtk::StateFlags::PRELIGHT, false);
        break;
      case Forced::Pressed:
        widget.set_state_flags(Gtk::StateFlags::PRELIGHT | Gtk::StateFlags::ACTIVE, false);
        break;
      case Forced::Focused:
        widget.set_state_flags(Gtk::StateFlags::FOCUSED | Gtk::StateFlags::FOCUS_VISIBLE, false);
        break;
      default:
        break;
      }
    }

    Gtk::Label& text(const Glib::ustring& content, const char* style_class = nullptr) {
      auto* label = Gtk::make_managed<Gtk::Label>(content);
      label->set_xalign(0.0F);
      if (style_class != nullptr) {
        label->add_css_class(style_class);
      }
      return *label;
    }

    // A titled block of the page. Returns the box that takes the samples.
    Gtk::Box& section(Gtk::Box& column, const Glib::ustring& title, const Glib::ustring& note = {}) {
      auto* block = Gtk::make_managed<Gtk::Box>(Gtk::Orientation::VERTICAL, tokens::space_3);
      block->add_css_class("gallery-section");
      block->append(text(title, "shelly-title"));
      if (!note.empty()) {
        Gtk::Label& label = text(note, "gallery-note");
        label.set_wrap(true);
        block->append(label);
      }
      column.append(*block);
      return *block;
    }

    // A horizontal run of samples.
    Gtk::Box& strip(Gtk::Box& parent) {
      auto* box = Gtk::make_managed<Gtk::Box>(Gtk::Orientation::HORIZONTAL, tokens::space_4);
      box->set_halign(Gtk::Align::START);
      parent.append(*box);
      return *box;
    }

    // One sample with the name of what it shows underneath.
    void sample(Gtk::Box& parent, Gtk::Widget& widget, const Glib::ustring& caption) {
      auto* box = Gtk::make_managed<Gtk::Box>(Gtk::Orientation::VERTICAL, tokens::space_2);
      widget.set_halign(Gtk::Align::CENTER);
      widget.set_valign(Gtk::Align::CENTER);
      widget.set_vexpand(true);
      box->append(widget);
      Gtk::Label& label = text(caption, "gallery-sample-label");
      label.set_xalign(0.5F);
      box->append(label);
      parent.append(*box);
    }

    // A colour token as a filled tile. Gallery-only: components take colours from CSS.
    class ColorTile : public Gtk::DrawingArea {
    public:
      explicit ColorTile(Rgba color) : color_(color) {
        set_content_width(tokens::space_8 * 2);
        set_content_height(tokens::space_8);
        set_draw_func([this](const Cairo::RefPtr<Cairo::Context>& context, int width, int height) {
          const double radius = tokens::radius_md;
          const double inset = tokens::border_width / 2.0;
          const double right = width - inset;
          const double bottom = height - inset;
          const double quarter = std::numbers::pi / 2.0;
          context->begin_new_sub_path();
          context->arc(right - radius, inset + radius, radius, -quarter, 0.0);
          context->arc(right - radius, bottom - radius, radius, 0.0, quarter);
          context->arc(inset + radius, bottom - radius, radius, quarter, 2.0 * quarter);
          context->arc(inset + radius, inset + radius, radius, 2.0 * quarter, 3.0 * quarter);
          context->close_path();
          context->set_source_rgba(color_.r / 255.0, color_.g / 255.0, color_.b / 255.0, color_.a / 255.0);
          context->fill_preserve();
          const Rgba edge = tokens::outline_variant;
          context->set_source_rgba(edge.r / 255.0, edge.g / 255.0, edge.b / 255.0, 1.0);
          context->set_line_width(tokens::border_width);
          context->stroke();
        });
      }

    private:
      Rgba color_;
    };

    Dropdown& workspace_color_dropdown() {
      auto* dropdown = Gtk::make_managed<Dropdown>();
      std::vector<Dropdown::Item> items;
      const auto add = [&items](const char* id, const char* label, const char* group) {
        items.push_back({id, label, tokens::color_for_role(id), group});
      };
      add("primary", "Primary", "Palette");
      add("secondary", "Secondary", "Palette");
      add("tertiary", "Tertiary", "Palette");
      add("error", "Error", "Palette");
      add("gnome:blue", "Blue", "GNOME");
      add("gnome:green", "Green", "GNOME");
      add("gnome:purple", "Purple", "GNOME");
      dropdown->set_items(std::move(items));
      return *dropdown;
    }

    Segmented& position_segmented() {
      auto* segmented = Gtk::make_managed<Segmented>();
      segmented->add_option("top", "Top");
      segmented->add_option("bottom", "Bottom");
      segmented->add_option("left", "Left");
      segmented->add_option("right", "Right");
      return *segmented;
    }

  } // namespace

  GalleryWindow::GalleryWindow() {
    add_css_class(kRootClass);
    set_title("Shelly component gallery");
    set_icon_name(SHELLY_APP_ID_SETTINGS);
    set_default_size(1800, 1000);

    auto* page = Gtk::make_managed<Gtk::Box>(Gtk::Orientation::VERTICAL, tokens::space_4);
    page->add_css_class("gallery-page");
    page->append(text("Shelly component gallery", "shelly-heading"));
    Gtk::Label& intro = text(
        "Every shared component in every state (DS-52). Samples labelled Hover, Pressed and Focused are pinned in "
        "that state; the others are live.",
        "gallery-note"
    );
    page->append(intro);

    auto* columns = Gtk::make_managed<Gtk::Box>(Gtk::Orientation::HORIZONTAL, tokens::space_8);
    auto* left = Gtk::make_managed<Gtk::Box>(Gtk::Orientation::VERTICAL, 0);
    auto* middle = Gtk::make_managed<Gtk::Box>(Gtk::Orientation::VERTICAL, 0);
    auto* right = Gtk::make_managed<Gtk::Box>(Gtk::Orientation::VERTICAL, 0);
    for (Gtk::Box* column : {left, middle, right}) {
      column->set_hexpand(true);
      columns->append(*column);
    }
    page->append(*columns);

    add_assets(*left);
    add_colors(*left);
    add_type_and_icons(*left);
    add_buttons(*left);
    add_toggles(*middle);
    add_inputs(*middle);
    add_feedback(*middle);
    add_containers(*right);
    add_reorderable(*right);
    add_floating(*right);

    auto* scroll = Gtk::make_managed<ScrollArea>();
    // Unlike a real surface, the gallery may be wider than the window: scroll both ways
    // rather than clip the samples.
    scroll->set_policy(Gtk::PolicyType::AUTOMATIC, Gtk::PolicyType::AUTOMATIC);
    scroll->set_child(*page);
    set_child(*scroll);
  }

  // The two owner-supplied assets, loaded the way the shell loads them.
  void GalleryWindow::add_assets(Gtk::Box& column) {
    Gtk::Box& block = section(
        column, "Assets",
        std::format(
            "assets/tabler.ttf: family \"{}\", {} outline glyphs, registered privately (DS-30). "
            "assets/settings.svg: the Settings application icon.",
            glyphs::kFontFamily, glyphs::kCount
        )
    );
    Gtk::Box& samples = strip(block);

    auto* app_icon = Gtk::make_managed<Gtk::Image>();
    app_icon->set_from_icon_name(SHELLY_APP_ID_SETTINGS);
    app_icon->set_pixel_size(tokens::space_8 * 2);
    sample(samples, *app_icon, "settings.svg");

    for (const glyphs::Glyph g :
         {glyph("settings"), glyph("apps"), glyph("photo"), glyph("bell"), glyph("clipboard"), glyph("bluetooth"),
          glyph("wifi"), glyph("volume"), glyph("battery"), glyph("power"), glyph("lock"), glyph("moon")}) {
      sample(samples, *Gtk::make_managed<Icon>(g, IconSize::Large), "");
    }
  }

  void GalleryWindow::add_colors(Gtk::Box& column) {
    Gtk::Box& block = section(column, "Colour roles", "From tokens.css, through the generated C++ mirror (DS-10).");
    Gtk::Box* row = nullptr;
    int in_row = 0;
    for (const tokens::NamedColor& color : tokens::kColors) {
      if (row == nullptr || in_row == 6) {
        row = &strip(block);
        in_row = 0;
      }
      sample(*row, *Gtk::make_managed<ColorTile>(color.value), std::string{color.name});
      ++in_row;
    }
  }

  void GalleryWindow::add_type_and_icons(Gtk::Box& column) {
    Gtk::Box& type = section(column, "Type", "Caption 11, body 13, title 15, heading 20. Tabular figures for values.");
    type.append(text("Heading 20 semibold", "shelly-heading"));
    type.append(text("Title 15 semibold", "shelly-title"));
    type.append(text("Body 13 regular: the quick brown fox jumps over the lazy dog"));
    type.append(text("Caption 11: secondary text and descriptions", "shelly-caption"));
    Gtk::Label& numbers = text("12:34   100 %   0123456789   21.5 °C");
    numbers.add_css_class("shelly-numeric");
    type.append(numbers);

    Gtk::Box& icons = section(column, "Icon", "Small 14, panel 18, large 24, hero 40. Outline glyphs only (DS-32).");
    Gtk::Box& sizes = strip(icons);
    sample(sizes, *Gtk::make_managed<Icon>(glyph("settings"), IconSize::Small), "Small");
    sample(sizes, *Gtk::make_managed<Icon>(glyph("settings"), IconSize::Panel), "Panel");
    sample(sizes, *Gtk::make_managed<Icon>(glyph("settings"), IconSize::Large), "Large");
    sample(sizes, *Gtk::make_managed<Icon>(glyph("settings"), IconSize::Hero), "Hero");

    // DS-53: icons and text optically centred on the same line.
    auto* line = Gtk::make_managed<Gtk::Box>(Gtk::Orientation::HORIZONTAL, tokens::space_2);
    line->append(*Gtk::make_managed<Icon>(glyph("wifi"), IconSize::Panel));
    line->append(text("Icon and text on one line"));
    line->append(*Gtk::make_managed<Icon>(glyph("battery"), IconSize::Panel));
    Gtk::Label& value = text("87 %");
    value.add_css_class("shelly-numeric");
    line->append(value);
    icons.append(*line);

    // ARCH-22: text turned sideways, as the active-window title on a vertical bar.
    Gtk::Box& rotated = section(
        column, "Rotated text", "RotatedBin: bottom to top for a left bar, top to bottom for a right bar (AW-05)."
    );
    Gtk::Box& rotated_samples = strip(rotated);
    for (const auto& [rotation, caption] :
         {std::pair{RotatedBin::Rotation::CounterClockwise, "Left bar"},
          std::pair{RotatedBin::Rotation::Clockwise, "Right bar"}, std::pair{RotatedBin::Rotation::None, "None"}}) {
      auto* bin = Gtk::make_managed<RotatedBin>();
      bin->set_rotation(rotation);
      bin->set_child(text("Mozilla Firefox"));
      sample(rotated_samples, *bin, caption);
    }
  }

  void GalleryWindow::add_buttons(Gtk::Box& column) {
    Gtk::Box& buttons = section(column, "Button", "Default, primary, destructive.");
    struct Variant {
      Button::Variant variant;
      const char* label;
    };
    for (const Variant& entry :
         {Variant{Button::Variant::Default, "Default"}, Variant{Button::Variant::Primary, "Primary"},
          Variant{Button::Variant::Destructive, "Delete"}}) {
      Gtk::Box& states = strip(buttons);
      for (const Forced state : kAllStates) {
        auto* button = Gtk::make_managed<Button>(entry.label, entry.variant);
        force(*button, state);
        sample(states, *button, forced_name(state));
      }
    }
    Gtk::Box& with_icon = strip(buttons);
    sample(
        with_icon, *Gtk::make_managed<Button>("Choose file", Button::Variant::Default, glyph("photo")), "With glyph"
    );
    sample(
        with_icon, *Gtk::make_managed<Button>("Apply wallpaper", Button::Variant::Primary, glyph("check")),
        "Primary with glyph"
    );

    Gtk::Box& icon_buttons = section(column, "Icon button", "Always carries a tooltip and an accessible name.");
    Gtk::Box& states = strip(icon_buttons);
    for (const Forced state : kAllStates) {
      auto* button = Gtk::make_managed<IconButton>(glyph("settings"), "Configure");
      force(*button, state);
      sample(states, *button, forced_name(state));
    }
    Gtk::Box& sizes = strip(icon_buttons);
    sample(sizes, *Gtk::make_managed<IconButton>(glyph("x"), "Close", IconButton::Size::Small), "Small");
    sample(sizes, *Gtk::make_managed<IconButton>(glyph("eye"), "Hide from bar"), "Normal");
    sample(sizes, *Gtk::make_managed<IconButton>(glyph("power"), "Shut down", IconButton::Size::Large), "Large");
  }

  void GalleryWindow::add_toggles(Gtk::Box& column) {
    Gtk::Box& switches = section(column, "Switch");
    for (const bool active : {false, true}) {
      Gtk::Box& states = strip(switches);
      for (const Forced state : {Forced::Rest, Forced::Hover, Forced::Focused, Forced::Disabled}) {
        auto* toggle = Gtk::make_managed<Switch>(active);
        force(*toggle, state);
        sample(states, *toggle, std::format("{} {}", active ? "On" : "Off", forced_name(state)));
      }
    }

    Gtk::Box& segmented = section(column, "Segmented control", "For short lists of options.");
    Gtk::Box& segmented_live = strip(segmented);
    sample(segmented_live, position_segmented(), "Live");
    Segmented& disabled = position_segmented();
    disabled.set_selected("left");
    disabled.set_sensitive(false);
    sample(segmented_live, disabled, "Disabled");

    Gtk::Box& sliders = section(column, "Slider", "The value keeps a fixed width while dragging (DS-04).");
    for (const Forced state : {Forced::Rest, Forced::Hover, Forced::Focused, Forced::Disabled}) {
      auto* slider = Gtk::make_managed<Slider>(0.0, 1.0, 0.01);
      slider->set_unit(" %", 100.0);
      slider->set_value(state == Forced::Rest ? 1.0 : 0.6);
      if (state == Forced::Disabled) {
        slider->set_sensitive(false);
      } else {
        force(slider->scale(), state);
      }
      auto* line = Gtk::make_managed<Gtk::Box>(Gtk::Orientation::HORIZONTAL, tokens::space_4);
      Gtk::Label& caption = text(forced_name(state), "gallery-sample-label");
      caption.set_width_chars(8);
      line->append(caption);
      line->append(*slider);
      sliders.append(*line);
    }

    Gtk::Box& steppers = section(column, "Stepper", "Buttons disable at the ends of the range.");
    Gtk::Box& stepper_samples = strip(steppers);
    auto* height = Gtk::make_managed<Stepper>(24, 64);
    height->set_unit(" px");
    height->set_value(34);
    sample(stepper_samples, *height, "Live");
    auto* at_minimum = Gtk::make_managed<Stepper>(1, 20);
    at_minimum->set_value(1);
    sample(stepper_samples, *at_minimum, "At minimum");
    auto* at_maximum = Gtk::make_managed<Stepper>(8, 20);
    at_maximum->set_unit(" pt");
    at_maximum->set_value(20);
    sample(stepper_samples, *at_maximum, "At maximum");
    auto* stepper_disabled = Gtk::make_managed<Stepper>(9, 20);
    stepper_disabled->set_value(13);
    stepper_disabled->set_sensitive(false);
    sample(stepper_samples, *stepper_disabled, "Disabled");
  }

  void GalleryWindow::add_inputs(Gtk::Box& column) {
    Gtk::Box& dropdowns = section(column, "Dropdown", "Optional colour swatches and group headings (WS-15).");
    Gtk::Box& dropdown_samples = strip(dropdowns);

    auto* weight = Gtk::make_managed<Dropdown>();
    weight->set_items({{"400", "Regular"}, {"500", "Medium"}, {"600", "Semibold"}, {"700", "Bold"}});
    weight->set_selected("500");
    sample(dropdown_samples, *weight, "Live");
    sample(dropdown_samples, workspace_color_dropdown(), "With swatches");
    Dropdown& dropdown_disabled = workspace_color_dropdown();
    dropdown_disabled.set_selected("gnome:blue");
    dropdown_disabled.set_sensitive(false);
    sample(dropdown_samples, dropdown_disabled, "Disabled");

    Gtk::Box& fields = section(column, "Text field", "Commits on Enter or when focus leaves (SET-10).");
    Gtk::Box& field_samples = strip(fields);
    auto* empty = Gtk::make_managed<TextField>();
    empty->set_placeholder("Placeholder");
    sample(field_samples, *empty, "Empty");
    auto* filled = Gtk::make_managed<TextField>();
    filled->set_text("Apps");
    sample(field_samples, *filled, "With text");
    auto* search = Gtk::make_managed<TextField>(glyph("search"));
    search->set_placeholder("Search settings");
    sample(field_samples, *search, "Leading glyph");

    Gtk::Box& more_fields = strip(fields);
    auto* field_disabled = Gtk::make_managed<TextField>();
    field_disabled->set_text("Disabled");
    field_disabled->set_sensitive(false);
    sample(more_fields, *field_disabled, "Disabled");
    auto* field_error = Gtk::make_managed<TextField>();
    field_error->set_text("Mars/Base");
    field_error->set_error("\"Mars/Base\" is not a time zone this system knows.");
    sample(more_fields, *field_error, "Error");
    more_fields.append(text("Click a field to see its focus ring.", "gallery-note"));

    Gtk::Box& fonts = section(column, "Font dropdown", "Type to search; each family in its own face (APP-01).");
    Gtk::Box& font_samples = strip(fonts);
    auto* font = Gtk::make_managed<FontDropdown>();
    font->set_family("DejaVu Serif");
    sample(font_samples, *font, "Live");
    auto* font_unknown = Gtk::make_managed<FontDropdown>();
    sample(font_samples, *font_unknown, "No family");
    auto* font_disabled = Gtk::make_managed<FontDropdown>();
    font_disabled->set_family("DejaVu Sans");
    font_disabled->set_sensitive(false);
    sample(font_samples, *font_disabled, "Disabled");

    Gtk::Box& colors = section(column, "Colour button", "A hex field; the swatch opens the palette (BAR-04).");
    Gtk::Box& color_samples = strip(colors);
    auto* color = Gtk::make_managed<ColorButton>();
    color->set_color(tokens::surface);
    sample(color_samples, *color, "Live");
    auto* color_accent = Gtk::make_managed<ColorButton>();
    color_accent->set_color(tokens::gnome_blue);
    sample(color_samples, *color_accent, "Accent");
    auto* color_disabled = Gtk::make_managed<ColorButton>();
    color_disabled->set_color(tokens::surface_container);
    color_disabled->set_sensitive(false);
    sample(color_samples, *color_disabled, "Disabled");
  }

  void GalleryWindow::add_feedback(Gtk::Box& column) {
    Gtk::Box& progress = section(column, "Progress bar");
    for (const double fraction : {0.25, 0.6, 1.0}) {
      auto* line = Gtk::make_managed<Gtk::Box>(Gtk::Orientation::HORIZONTAL, tokens::space_4);
      Gtk::Label& caption = text(std::format("{} %", static_cast<int>(fraction * 100.0)), "gallery-sample-label");
      caption.add_css_class("shelly-numeric");
      caption.set_width_chars(8);
      line->append(caption);
      line->append(*Gtk::make_managed<ProgressBar>(fraction));
      progress.append(*line);
    }

    Gtk::Box& spinners =
        section(column, "Spinner", "Something under way: a scan, a connection. Still without animations.");
    Gtk::Box& spinner_samples = strip(spinners);
    for (const auto& [size, name] : {std::pair{IconSize::Small, "Small"}, std::pair{IconSize::Panel, "Panel"}}) {
      auto* spinner = Gtk::make_managed<Spinner>(size);
      spinner->set_spinning(true);
      sample(spinner_samples, *spinner, name);
    }

    Gtk::Box& chips = section(column, "Chip", "Labels a state. Colour only where it signals state (DS-02).");
    Gtk::Box& chip_samples = strip(chips);
    sample(chip_samples, *Gtk::make_managed<Chip>("Not available"), "Neutral");
    sample(chip_samples, *Gtk::make_managed<Chip>("Connected", Chip::Tone::Accent, glyph("check")), "Accent");
    sample(chip_samples, *Gtk::make_managed<Chip>("Critical", Chip::Tone::Error, glyph("alert-triangle")), "Error");

    Gtk::Box& chip_groups =
        section(column, "Chip group", "Toggle chips, any number on: the wallpaper's effects (WALL-02).");
    Gtk::Box& chip_group_samples = strip(chip_groups);
    const std::vector<ChipGroup::Option> effects = {
        {"fade", "Fade"}, {"wipe", "Wipe"}, {"disc", "Disc"}, {"zoom", "Zoom"}, {"melt", "Melt"}, {"crt", "CRT"},
    };
    auto* group = Gtk::make_managed<ChipGroup>();
    group->set_options(effects);
    group->set_selected({"fade", "disc", "melt"});
    group->set_size_request(320, -1);
    sample(chip_group_samples, *group, "Some on");
    auto* disabled_group = Gtk::make_managed<ChipGroup>();
    disabled_group->set_options(effects);
    disabled_group->set_selected({"wipe"});
    disabled_group->set_sensitive(false);
    disabled_group->set_size_request(320, -1);
    sample(chip_group_samples, *disabled_group, "Disabled");

    Gtk::Box& tooltips =
        section(column, "Tooltip", "Hover the buttons. The label on the right shows the tooltip look.");
    Gtk::Box& tooltip_samples = strip(tooltips);
    sample(tooltip_samples, *Gtk::make_managed<IconButton>(glyph("eye"), "Hide from bar"), "Hover me");
    auto* described = Gtk::make_managed<Button>("Button with tooltip");
    set_tooltip(*described, "Tooltips are plain text and never contain controls");
    sample(tooltip_samples, *described, "Hover me");
    Gtk::Label& look = text("Hide from bar", "shelly-tooltip");
    sample(tooltip_samples, look, "Appearance");

    Gtk::Box& empty = section(column, "Empty state");
    auto* backdrop = Gtk::make_managed<Gtk::Box>(Gtk::Orientation::VERTICAL, 0);
    backdrop->add_css_class("gallery-on-card");
    backdrop->append(*Gtk::make_managed<EmptyState>(
        glyph("inbox"), "No notifications", "New notifications appear here until you dismiss them."
    ));
    empty.append(*backdrop);
  }

  void GalleryWindow::add_containers(Gtk::Box& column) {
    Gtk::Box& cards = section(column, "Card and row", "A page is a title and titled groups of rows (SET-04).");

    auto* layout = Gtk::make_managed<Card>("Layout");
    auto* position = Gtk::make_managed<Row>("Position", "Screen edge the bar sits on.");
    position->set_control(position_segmented());
    layout->add(*position);
    auto* height = Gtk::make_managed<Row>(
        "Height", "Thickness of the bar: its height at the top or bottom, its width at the left or right."
    );
    auto* height_stepper = Gtk::make_managed<Stepper>(24, 64);
    height_stepper->set_unit(" px");
    height_stepper->set_value(34);
    height->set_control(*height_stepper);
    layout->add(*height);
    cards.append(*layout);

    auto* style = Gtk::make_managed<Card>("Style");
    auto* opacity = Gtk::make_managed<Row>("Opacity", "Opacity of the bar background.");
    auto* opacity_slider = Gtk::make_managed<Slider>(0.0, 1.0, 0.01);
    opacity_slider->set_unit(" %", 100.0);
    opacity_slider->set_value(1.0);
    opacity->set_control(*opacity_slider);
    style->add(*opacity);
    auto* focused = Gtk::make_managed<Row>("Focused colour", "Colour of the focused workspace.");
    focused->set_control(workspace_color_dropdown());
    style->add(*focused);
    auto* labels = Gtk::make_managed<Row>("Show labels", "Show the workspace number on each indicator.");
    labels->set_control(*Gtk::make_managed<Switch>(true));
    style->add(*labels);
    auto* text_row = Gtk::make_managed<Row>("Text", "Label shown on the launcher button.");
    auto* text_field = Gtk::make_managed<TextField>();
    text_field->set_text("Apps");
    text_row->set_control(*text_field);
    style->add(*text_row);
    auto* disabled = Gtk::make_managed<Row>("Show label", "The label is not shown on a vertical bar.");
    disabled->set_control(*Gtk::make_managed<Switch>(false));
    disabled->set_sensitive(false);
    style->add(*disabled);
    cards.append(*style);

    Gtk::Box& scrolling = section(column, "Scroll area", "A thin scrollbar that floats over the content.");
    auto* scroll = Gtk::make_managed<ScrollArea>();
    scroll->set_min_content_height(tokens::row_min_height * 3);
    scroll->set_max_content_height(tokens::row_min_height * 3);
    auto* long_card = Gtk::make_managed<Card>();
    for (int i = 1; i <= 8; ++i) {
      long_card->add(*Gtk::make_managed<Row>(std::format("Row {}", i), "Scroll to see the rest."));
    }
    scroll->set_child(*long_card);
    scrolling.append(*scroll);
  }

  void GalleryWindow::add_reorderable(Gtk::Box& column) {
    Gtk::Box& block = section(
        column, "Reorderable list",
        "Drag a row by its handle, within a list or to another. Alt+Up and Alt+Down move the focused row; "
        "Alt+Left and Alt+Right move it to the neighbouring list."
    );

    struct Lane {
      const char* title;
      std::vector<const char*> rows;
    };
    const std::vector<Lane> lanes = {
        {"Start", {"Launcher", "Workspaces", "Active window"}},
        {"Center", {"Clock"}},
        {"End", {}},
    };

    auto* lists = Gtk::make_managed<Gtk::Box>(Gtk::Orientation::HORIZONTAL, tokens::space_4);
    lists->set_homogeneous(true);
    auto all = std::make_shared<std::vector<ReorderableList*>>();
    for (const Lane& lane : lanes) {
      auto* card = Gtk::make_managed<Card>(lane.title);
      auto* list = Gtk::make_managed<ReorderableList>();
      list->set_group("gallery-lanes");
      list->set_placeholder("Drop a widget here");
      for (const char* name : lane.rows) {
        auto* content = Gtk::make_managed<Gtk::Box>(Gtk::Orientation::HORIZONTAL, tokens::space_2);
        Gtk::Label& label = text(name);
        label.set_hexpand(true);
        content->append(label);
        content->append(*Gtk::make_managed<IconButton>(glyph("eye"), "Hide from bar", IconButton::Size::Small));
        list->append_row(name, *content);
      }
      card->add(*list);
      lists->append(*card);
      all->push_back(list);
    }
    // Alt+Left / Alt+Right: the owner of the lists knows which one is next.
    for (std::size_t i = 0; i < all->size(); ++i) {
      (*all)[i]->signal_move_to_neighbor().connect([all, i](const std::string& id, int direction) {
        const std::size_t count = all->size();
        if ((direction < 0 && i == 0) || (direction > 0 && i + 1 == count)) {
          return;
        }
        ReorderableList& target = *(*all)[direction < 0 ? i - 1 : i + 1];
        (*all)[i]->transfer_row(id, target, target.row_count());
        target.focus_row(id);
      });
    }
    block.append(*lists);
  }

  void GalleryWindow::add_floating(Gtk::Box& column) {
    Gtk::Box& panels = section(column, "Panel", "The body of popups and panels: one border, one shadow.");
    auto* panel = Gtk::make_managed<Panel>("Battery");
    panel->add_header_control(*Gtk::make_managed<IconButton>(glyph("x"), "Close", IconButton::Size::Small));
    auto* level = Gtk::make_managed<Gtk::Box>(Gtk::Orientation::HORIZONTAL, tokens::space_3);
    Gtk::Label& percent = text("87 %");
    percent.add_css_class("shelly-numeric");
    level->append(percent);
    level->append(*Gtk::make_managed<ProgressBar>(0.87));
    panel->add(*level);
    panel->add(text("3 h 10 min remaining", "shelly-dim"));
    auto* brightness = Gtk::make_managed<Slider>(0.0, 1.0, 0.01);
    brightness->set_unit(" %", 100.0);
    brightness->set_value(0.7);
    panel->add(*brightness);
    panel->set_margin(tokens::space_4);
    panels.append(*panel);

    Gtk::Box& toasts = section(column, "Toast");
    auto* plain = Gtk::make_managed<Toast>(
        "Download complete", "ubuntu-26.04-desktop-amd64.iso was saved to Downloads.", glyph("bell")
    );
    plain->set_margin(tokens::space_4);
    toasts.append(*plain);
    auto* with_actions = Gtk::make_managed<Toast>("Maya", "Are we still on for lunch tomorrow?", glyph("message"));
    with_actions->add_action("Reply");
    with_actions->add_action("Mark as read");
    with_actions->set_margin(tokens::space_4);
    toasts.append(*with_actions);
    auto* critical = Gtk::make_managed<Toast>(
        "Battery critically low", "5 % remaining. Plug in now to avoid losing work.", glyph("alert-triangle")
    );
    critical->set_critical(true);
    critical->set_progress(1.0); // A critical toast that stays: a still, full strip.
    critical->set_margin(tokens::space_4);
    toasts.append(*critical);

    // M5: the states the notification feature uses (NOT-02, NOT-04).
    Gtk::Box& more_toasts = section(column, "Toast: time left, low urgency, reply, application name");
    auto* timed = Gtk::make_managed<Toast>("Build finished", "All 226 test cases passed.", glyph("bell"));
    timed->set_app_name("Terminal");
    timed->set_progress(0.6);
    timed->set_margin(tokens::space_4);
    more_toasts.append(*timed);
    auto* low = Gtk::make_managed<Toast>("Updates available", "3 packages can be upgraded.", glyph("bell"));
    low->set_urgency(Toast::Urgency::Low);
    low->set_progress(0.3);
    low->set_app_name("Software");
    low->set_margin(tokens::space_4);
    more_toasts.append(*low);
    auto* reply = Gtk::make_managed<Toast>("Maya", "Are we still on for lunch tomorrow?", glyph("message"));
    reply->add_action("Reply");
    reply->show_reply("Reply to Maya");
    reply->set_app_name("Chat");
    reply->set_margin(tokens::space_4);
    more_toasts.append(*reply);
  }

} // namespace shelly::gallery
