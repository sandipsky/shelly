#pragma once

#include <cstdint>
#include <optional>
#include <string>
#include <string_view>

// Auto-hide of one bar (BAR-07, BAR-13 to BAR-15, DS-42; docs/parity/bar.md, "Auto-hide
// and smart auto-hide"): pure logic with the time passed in, so it is tested with a fake
// clock. The bar window feeds it the pointer, the panels opened from the bar, the
// compositor's workspaces and overview, and shows what shown() says.
//
// The reference drives the bar with events (reveal on enter, hide on leave, and so on).
// Every one of those events reduces to the same rule, so here the bar is shown exactly
// while one of these holds:
//
//   - auto-hide is Off (BAR-13);
//   - the pointer is on the bar;
//   - a panel opened from the bar is open (DS-42);
//   - Smart, and the bar is pinned: the overview is open, or the active workspace of the
//     bar's output has no windows (BAR-15);
//   - the brief reveal after a workspace switch (the reference's show_on_workspace_switch,
//     fixed on by BAR-14): 80 ms after the switch, for 450 ms. A bar that was on screen
//     at the switch stays through those 80 ms too.
namespace shelly::autohide {

  // Monotonic milliseconds.
  using Ms = std::int64_t;

  // BAR-07.
  enum class Mode { Off, On, Smart };

  // "off", "on" or "smart", as config.toml spells it; anything else is Off.
  [[nodiscard]] Mode mode_from_config(std::string_view value);

  // The reference's constants, fixed behaviour rather than settings (BAR-14).
  inline constexpr int kTriggerPx = 3;        // A hidden bar keeps this strip along its edge for the pointer.
  inline constexpr int kSlideExtraPx = 4;     // It slides this much further than its own thickness.
  inline constexpr Ms kRevealDebounceMs = 80; // After a workspace switch, before the bar shows...
  inline constexpr Ms kPeekHoldMs = 450;      // ...and how long it then stays.

  // The screen edge a bar sits on.
  enum class Side { Top, Bottom, Left, Right };

  struct Rect {
    int x = 0;
    int y = 0;
    int width = 0;
    int height = 0;

    bool operator==(const Rect&) const = default;
  };

  // The part of a hidden bar's surface that still takes the pointer: a strip along the
  // screen edge, kTriggerPx deep (no deeper than the surface).
  [[nodiscard]] Rect trigger_strip(Side side, int width, int height);

  // How far a hidden bar's content is moved towards its edge: its whole thickness and a
  // little more, so nothing of it, antialiasing included, is left on screen.
  [[nodiscard]] constexpr int slide_distance(int thickness) { return thickness + kSlideExtraPx; }

  class Machine {
  public:
    // A new mode applies at once. A workspace-switch reveal in progress is dropped.
    void set_mode(Mode mode);
    [[nodiscard]] Mode mode() const { return mode_; }

    // The pointer entered or left the bar's surface (while hidden, only its strip takes
    // the pointer, so entering it is reaching the screen edge).
    void set_pointer_inside(bool inside) { pointer_inside_ = inside; }
    [[nodiscard]] bool pointer_inside() const { return pointer_inside_; }

    // DS-42: a panel opened from one of this bar's widgets is open.
    void set_panel_open(bool open) { panel_open_ = open; }

    // BAR-15: the compositor's overview is open, or the active workspace of the bar's
    // output has no windows. Only Smart reads it.
    void set_pinned(bool pinned) { pinned_ = pinned; }

    // The id of the active workspace on the bar's output, whenever the compositor reports
    // its workspaces. A change from one known workspace to another starts the brief
    // reveal; the first one seen, and an empty id, do not (the reference's
    // Bar::onWorkspaceChanged).
    void set_active_workspace(const std::string& id, Ms now);

    // A deadline() came due.
    void tick(Ms now);
    // When tick() must run next; nothing while no timer runs.
    [[nodiscard]] std::optional<Ms> deadline() const;

    // Whether the bar is to be on screen (or sliding there).
    [[nodiscard]] bool shown() const;
    // BAR-13, BAR-14: whether the bar reserves its thickness. Only with auto-hide Off: in
    // On and Smart the bar never reserves space, shown or hidden (D234).
    [[nodiscard]] bool reserves() const { return mode_ == Mode::Off; }

  private:
    Mode mode_ = Mode::Off;
    bool pointer_inside_ = false;
    bool panel_open_ = false;
    bool pinned_ = false;
    std::string last_workspace_;
    std::optional<Ms> reveal_at_;  // The workspace-switch debounce runs until then...
    bool debounce_holds_ = false;  // ...and keeps a bar that was shown at the switch.
    std::optional<Ms> peek_until_; // The bar shows for the workspace switch until then.
  };

} // namespace shelly::autohide
