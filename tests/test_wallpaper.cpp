// WALL-01 to WALL-08, TEST-01: the wallpaper's pure logic (docs/parity/wallpaper.md).
#include "core/time_format.hpp"
#include "core/wallpaper.hpp"

#include <catch2/catch_approx.hpp>
#include <catch2/catch_test_macros.hpp>
#include <filesystem>
#include <fstream>
#include <string>
#include <unistd.h>
#include <vector>

namespace wp = shelly::wallpaper;
using Catch::Approx;

namespace {

  // A "random" source that always returns the middle of the range, and one that returns
  // its low end, so every parameter is predictable.
  float middle(float low, float high) { return (low + high) / 2.0F; }
  float lowest(float low, float /*high*/) { return low; }

  std::vector<wp::OutputGeometry> two_side_by_side() {
    return {
        {"DP-1", 0, 0, 1920, 1080, 1.0},
        {"DP-2", 1920, 0, 1280, 1024, 2.0},
    };
  }

  struct TempDir {
    std::filesystem::path path;
    TempDir() {
      path = std::filesystem::temp_directory_path() / ("shelly-wallpaper-test-" + std::to_string(::getpid()));
      std::filesystem::remove_all(path);
      std::filesystem::create_directories(path);
    }
    ~TempDir() { std::filesystem::remove_all(path); }
    void touch(const std::string& relative) const {
      std::filesystem::create_directories((path / relative).parent_path());
      std::ofstream(path / relative) << "x";
    }
  };

} // namespace

TEST_CASE("fill modes and effects are read by their config names", "[wallpaper]") {
  CHECK(wp::fill_mode_from("crop") == wp::FillMode::Crop);
  CHECK(wp::fill_mode_from("span") == wp::FillMode::Span);
  CHECK_FALSE(wp::fill_mode_from("tile").has_value());
  CHECK(wp::transition_from("honeycomb") == wp::Transition::Honeycomb);
  CHECK(wp::transition_name(wp::Transition::Crt) == "crt");
  CHECK(wp::transitions_from({"wipe", "nonsense", "melt"}) == std::vector{wp::Transition::Wipe, wp::Transition::Melt});
  CHECK(wp::kTransitions.size() == 12);
}

TEST_CASE("transition parameters follow the reference's ranges", "[wallpaper]") {
  const wp::TransitionParams wipe = wp::randomize_params(wp::Transition::Wipe, 0.3F, 1.5F, lowest);
  CHECK(wipe.direction == 0.0F);
  CHECK(wipe.smoothness == 0.3F);
  CHECK(wipe.aspect_ratio == 1.5F);
  CHECK(wp::randomize_params(wp::Transition::Wipe, 0.3F, 1.5F, [](float, float) { return 3.99F; }).direction == 3.0F);

  const wp::TransitionParams stripes = wp::randomize_params(wp::Transition::Stripes, 0.3F, 1.0F, middle);
  CHECK(stripes.stripe_count == 14.0F);
  CHECK(stripes.angle == 180.0F);

  const wp::TransitionParams diamond = wp::randomize_params(wp::Transition::Diamond, 0.3F, 1.0F, lowest);
  CHECK(diamond.cell_size == Approx(0.0345F));
  CHECK(diamond.center_x == Approx(0.2F));
  CHECK(diamond.center_y == Approx(0.2F));

  // Fade, zoom and crt take nothing random.
  const wp::TransitionParams fade = wp::randomize_params(wp::Transition::Fade, 0.7F, 2.0F, middle);
  CHECK(fade == wp::TransitionParams{.smoothness = 0.7F, .aspect_ratio = 2.0F});
}

TEST_CASE("an effect is picked from the pool", "[wallpaper]") {
  const std::vector pool{wp::Transition::Disc, wp::Transition::Melt, wp::Transition::Zoom};
  CHECK(wp::pick_transition(pool, lowest) == wp::Transition::Disc);
  CHECK(wp::pick_transition(pool, [](float, float high) { return high; }) == wp::Transition::Zoom);
}

TEST_CASE("progress eases in and out", "[wallpaper]") {
  CHECK(wp::progress_at(0.0F) == 0.0F);
  CHECK(wp::progress_at(1.0F) == 1.0F);
  CHECK(wp::progress_at(0.5F) == Approx(0.5F));
  CHECK(wp::progress_at(0.25F) < 0.25F);
  CHECK(wp::progress_at(0.75F) > 0.75F);
  CHECK(wp::progress_at(2.0F) == 1.0F);
}

TEST_CASE("span places each output in the desktop's bounding box", "[wallpaper]") {
  const auto outputs = two_side_by_side();
  const wp::Span second = wp::compute_span(outputs, "DP-2");
  CHECK(second.offset_x == 1920.0F);
  CHECK(second.offset_y == 0.0F);
  CHECK(second.monitor_width == 1280.0F);
  CHECK(second.total_width == 3200.0F);
  CHECK(second.total_height == 1080.0F);
  CHECK_FALSE(wp::compute_span(outputs, "HDMI-A-1").valid());
}

TEST_CASE("texture coverage is the physical size the image must cover", "[wallpaper]") {
  const auto outputs = two_side_by_side();
  CHECK(wp::texture_coverage(outputs, "DP-1", wp::FillMode::Crop) == wp::Coverage{1920, 1080});
  CHECK(wp::texture_coverage(outputs, "DP-2", wp::FillMode::Fit) == wp::Coverage{2560, 2048});
  // Span covers the whole desktop at this output's scale.
  CHECK(wp::texture_coverage(outputs, "DP-2", wp::FillMode::Span) == wp::Coverage{6400, 2160});
  // Center and repeat show source pixels 1:1.
  CHECK(wp::texture_coverage(outputs, "DP-1", wp::FillMode::Center).empty());
  CHECK(wp::texture_coverage(outputs, "DP-1", wp::FillMode::Repeat).empty());
}

TEST_CASE("oversized images are halved while they still cover the output", "[wallpaper]") {
  // The reference's example: 16384 x 9216 on 1080p is kept at 2048 x 1152.
  CHECK(wp::reduction_level(16384, 9216, {1920, 1080}) == 3);
  CHECK(wp::reduction_level(1920, 1080, {1920, 1080}) == 0);
  CHECK(wp::reduction_level(4000, 1000, {1920, 1080}) == 0); // Too short to halve.
  CHECK(wp::reduction_level(8000, 8000, {}) == 0);

  // 3 x 2 pixels with a stride of 16 bytes: one output pixel from the top-left block.
  std::vector<std::uint8_t> pixels(32, 0);
  const auto put = [&](int x, int y, std::uint8_t value) {
    for (int c = 0; c < 4; ++c) {
      pixels[static_cast<std::size_t>((y * 16) + (x * 4) + c)] = value;
    }
  };
  put(0, 0, 10);
  put(1, 0, 20);
  put(0, 1, 30);
  put(1, 1, 41);
  put(2, 0, 255); // The odd column is dropped.
  int width = 3;
  int height = 2;
  int stride = 16;
  wp::halve_in_place(pixels, width, height, stride);
  CHECK(width == 1);
  CHECK(height == 1);
  CHECK(stride == 4);
  REQUIRE(pixels.size() == 4);
  CHECK(pixels[0] == 25); // (10 + 20 + 30 + 41 + 2) / 4
}

TEST_CASE("placement matches the sampling shader", "[wallpaper]") {
  const wp::Span none;
  CHECK(wp::placement(wp::FillMode::Center, 100, 100, 40, 20, none) == wp::Placement{30, 40, 40, 20});
  CHECK(wp::placement(wp::FillMode::Crop, 100, 50, 100, 100, none) == wp::Placement{0, -25, 100, 100});
  CHECK(wp::placement(wp::FillMode::Fit, 100, 50, 100, 100, none) == wp::Placement{25, 0, 50, 50});
  CHECK(wp::placement(wp::FillMode::Stretch, 100, 50, 7, 9, none) == wp::Placement{0, 0, 100, 50});
  CHECK(wp::placement(wp::FillMode::Repeat, 100, 50, 7, 9, none) == wp::Placement{0, 0, 7, 9});
  // Span without geometry crops.
  CHECK(wp::placement(wp::FillMode::Span, 100, 50, 100, 100, none) == wp::Placement{0, -25, 100, 100});

  // Two 100 x 50 outputs side by side and a 200 x 50 image: each shows its own half.
  const wp::Span right{100, 0, 100, 50, 200, 50};
  CHECK(wp::placement(wp::FillMode::Span, 100, 50, 200, 50, right) == wp::Placement{-100, 0, 200, 50});
}

TEST_CASE("switching shows the first wallpaper at once and transitions to the next", "[wallpaper]") {
  wp::Changer changer;
  CHECK(changer.want("/a.png") == "/a.png");
  CHECK(changer.want("/a.png") == std::nullopt); // Already loading.
  CHECK(changer.loaded("/a.png", true, false) == wp::Changer::Arrival::Shown);
  CHECK(changer.current() == "/a.png");

  CHECK(changer.want("/a.png") == std::nullopt); // Shown already.
  CHECK(changer.want("/b.png") == "/b.png");
  CHECK(changer.current() == "/a.png"); // Stays until the next is ready (WALL-05).
  CHECK(changer.loaded("/b.png", true, false) == wp::Changer::Arrival::Transition);
  CHECK(changer.transitioning());
  CHECK(changer.incoming() == "/b.png");

  CHECK_FALSE(changer.advance(750, 1500).finished);
  CHECK(changer.time() == Approx(0.5F));
  const wp::Changer::Step done = changer.advance(750, 1500);
  CHECK(done.finished);
  CHECK(done.promoted);
  CHECK(changer.current() == "/b.png");
  CHECK_FALSE(changer.transitioning());
}

TEST_CASE("a newer request replaces the decode under way", "[wallpaper]") {
  wp::Changer changer;
  REQUIRE(changer.want("/a.png"));
  changer.loaded("/a.png", true, false);
  REQUIRE(changer.want("/b.png"));
  CHECK(changer.want("/c.png") == "/c.png");
  CHECK(changer.loaded("/b.png", true, false) == wp::Changer::Arrival::Ignored);
  CHECK(changer.loaded("/c.png", true, false) == wp::Changer::Arrival::Transition);

  // Asking for the shown wallpaper while another loads cancels the load.
  wp::Changer second;
  REQUIRE(second.want("/a.png"));
  second.loaded("/a.png", true, false);
  REQUIRE(second.want("/b.png"));
  CHECK(second.want("/a.png") == std::nullopt);
  CHECK(second.loading().empty());
  CHECK(second.loaded("/b.png", true, false) == wp::Changer::Arrival::Ignored);
}

TEST_CASE("a transition reverses, resumes and queues as the reference's", "[wallpaper]") {
  wp::Changer changer;
  REQUIRE(changer.want("/a.png"));
  changer.loaded("/a.png", true, false);
  REQUIRE(changer.want("/b.png"));
  changer.loaded("/b.png", true, false);
  changer.advance(600, 1000);

  // Back to /a: runs back from 0.6.
  CHECK(changer.want("/a.png") == std::nullopt);
  CHECK(changer.direction() == wp::Changer::Direction::Reverse);
  changer.advance(500, 1000);
  CHECK(changer.time() == Approx(0.1F));
  // And forward again.
  CHECK(changer.want("/b.png") == std::nullopt);
  CHECK(changer.direction() == wp::Changer::Direction::Forward);
  changer.advance(500, 1000);
  CHECK(changer.time() == Approx(0.6F));

  // Something else waits; only the last one counts.
  CHECK(changer.want("/c.png") == std::nullopt);
  CHECK(changer.want("/d.png") == std::nullopt);
  CHECK(changer.queued() == "/d.png");
  const wp::Changer::Step done = changer.advance(1000, 1000);
  CHECK(done.promoted);
  CHECK(changer.current() == "/b.png");
  CHECK(done.load == "/d.png");
  CHECK(changer.loading() == "/d.png");

  // A reversed transition drops the incoming wallpaper.
  wp::Changer back;
  REQUIRE(back.want("/a.png"));
  back.loaded("/a.png", true, false);
  REQUIRE(back.want("/b.png"));
  back.loaded("/b.png", true, false);
  back.advance(300, 1000);
  CHECK(back.want("/a.png") == std::nullopt);
  const wp::Changer::Step reversed = back.advance(400, 1000);
  CHECK(reversed.finished);
  CHECK_FALSE(reversed.promoted);
  CHECK(back.current() == "/a.png");
  CHECK(back.incoming().empty());
}

TEST_CASE("without motion or effects a change is instant; startup can fade in", "[wallpaper]") {
  wp::Changer changer;
  REQUIRE(changer.want("/a.png"));
  CHECK(changer.loaded("/a.png", true, true) == wp::Changer::Arrival::FadeIn);
  CHECK(changer.fading_in());
  CHECK(changer.current().empty());
  CHECK(changer.finish().promoted);
  CHECK(changer.current() == "/a.png");
  CHECK_FALSE(changer.fading_in());

  REQUIRE(changer.want("/b.png"));
  CHECK(changer.loaded("/b.png", false, true) == wp::Changer::Arrival::Shown);
  CHECK(changer.current() == "/b.png");
  CHECK_FALSE(changer.transitioning());

  // A failed decode leaves the shown wallpaper.
  REQUIRE(changer.want("/broken.png"));
  changer.failed("/broken.png");
  CHECK(changer.loading().empty());
  CHECK(changer.current() == "/b.png");

  // No wallpaper: everything goes.
  CHECK(changer.want("") == std::nullopt);
  CHECK(changer.current().empty());
}

TEST_CASE("natural order ignores case and reads numbers as numbers", "[wallpaper]") {
  CHECK(wp::natural_less("image(2).png", "image(10).png"));
  CHECK(wp::natural_less("Alpha.png", "beta.png"));
  CHECK(wp::natural_less("a1.png", "a01.png")); // Equal values: fewer zeros first.
  CHECK(wp::natural_compare("Same.png", "same.png") == 0);
  CHECK(wp::natural_less("abc", "abcd"));
}

TEST_CASE("the alphabetical slideshow moves to the next and wraps", "[wallpaper]") {
  const std::vector<std::string> candidates{"/w/img10.png", "/w/img2.png", "/w/img1.png"};
  CHECK(wp::pick_alphabetical(candidates, "/w/img1.png") == "/w/img2.png");
  CHECK(wp::pick_alphabetical(candidates, "/w/img2.png") == "/w/img10.png");
  CHECK(wp::pick_alphabetical(candidates, "/w/img10.png") == "/w/img1.png");
  CHECK(wp::pick_alphabetical(candidates, "/elsewhere.png") == "/w/img1.png");
  CHECK(wp::pick_alphabetical(candidates, "/w/img1.png", -1) == "/w/img10.png");
  CHECK(wp::pick_alphabetical({}, "/w/a.png").empty());
}

TEST_CASE("the random slideshow shows every image before repeating one", "[wallpaper]") {
  const std::vector<std::string> candidates{"/a", "/b", "/c"};
  wp::ShuffleState state;
  std::string current = "/a";
  std::vector<std::string> picked;
  for (int i = 0; i < 2; ++i) {
    current = state.pick("global", "/w", candidates, current, 0.0F);
    picked.push_back(current);
  }
  CHECK(picked == std::vector<std::string>{"/b", "/c"});
  // Everything seen: it starts over, never repeating the current one.
  const std::string next = state.pick("global", "/w", candidates, current, 0.0F);
  CHECK(next == "/a");

  // Round trip through the reference's file layout.
  wp::ShuffleState copy;
  REQUIRE(copy.from_json(state.to_json()));
  CHECK(copy == state);
  CHECK_FALSE(copy.from_json("{\"version\": 1}"));
  CHECK_FALSE(copy.from_json("not json"));
  CHECK(state.pick("global", "/w", {}, "/a", 0.5F).empty());
}

TEST_CASE("image files are found by extension, with sub-folders on request", "[wallpaper]") {
  CHECK(wp::is_image_path("/x/Photo.JPG"));
  CHECK(wp::is_image_path("/x/a.webp"));
  CHECK_FALSE(wp::is_image_path("/x/notes.txt"));
  CHECK_FALSE(wp::is_image_path("/x/png"));

  const TempDir dir;
  dir.touch("b10.png");
  dir.touch("b2.jpg");
  dir.touch("readme.md");
  dir.touch("nested/c.webp");
  std::filesystem::create_directory_symlink(dir.path, dir.path / "nested" / "loop");

  const std::vector<std::string> flat = wp::list_images(dir.path, false);
  CHECK(flat == std::vector<std::string>{(dir.path / "b2.jpg").string(), (dir.path / "b10.png").string()});
  const std::vector<std::string> deep = wp::list_images(dir.path, true);
  CHECK(deep.size() == 3); // The loop back to the top is not followed twice.
  CHECK(wp::list_images(dir.path / "missing", true).empty());
}

TEST_CASE("~ is expanded against the home folder", "[wallpaper]") {
  CHECK(wp::expand_home("~", "/home/u") == "/home/u");
  CHECK(wp::expand_home("~/Pictures/Walls", "/home/u") == "/home/u/Pictures/Walls");
  CHECK(wp::expand_home("/srv/walls", "/home/u") == "/srv/walls");
}

TEST_CASE("the chosen wallpapers round-trip and an output's own path wins", "[wallpaper]") {
  wp::Selection selection;
  selection.fallback = "/w/all.png";
  selection.outputs["DP-2"] = "/w/side.png";
  CHECK(selection.path_for("DP-1") == "/w/all.png");
  CHECK(selection.path_for("DP-2") == "/w/side.png");

  const std::optional<wp::Selection> back = wp::Selection::from_json(selection.to_json());
  REQUIRE(back.has_value());
  CHECK(*back == selection);
  CHECK_FALSE(wp::Selection::from_json("[1, 2]").has_value());
  CHECK(wp::Selection::from_json("{}")->fallback.empty());
}

TEST_CASE("a monitor selector names a connector or a word of the description", "[wallpaper]") {
  CHECK(wp::selects("DP-1", "DP-1", "Dell Inc. U2720Q"));
  CHECK(wp::selects("U2720Q", "DP-2", "Dell Inc. U2720Q"));
  CHECK_FALSE(wp::selects("U27", "DP-2", "Dell Inc. U2720Q"));
  CHECK_FALSE(wp::selects("", "DP-2", ""));
}

TEST_CASE("the slideshow interval reads as a duration", "[wallpaper]") {
  using shelly::time_format::duration;
  CHECK(duration(45) == "45 s");
  CHECK(duration(1800) == "30 min");
  CHECK(duration(3600) == "1 h");
  CHECK(duration(5400) == "1 h 30 min");
  CHECK(duration(3605) == "1 h 0 min 5 s");
  CHECK(duration(86400) == "24 h");
  CHECK(duration(0) == "0 s");
}
