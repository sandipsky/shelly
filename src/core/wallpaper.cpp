// Ported from Noctalia (src/shell/wallpaper/wallpaper.cpp, wallpaper_geometry.cpp,
// wallpaper_shuffle_state.cpp; lib/render/core/shared_texture_cache.cpp;
// lib/util/string_utils.h). Copyright (c) 2026 noctalia-dev, MIT licence (REF-21).
#include "core/wallpaper.hpp"

#include <algorithm>
#include <cctype>
#include <cmath>
#include <cstdlib>
#include <glib.h>
#include <nlohmann/json.hpp>
#include <system_error>
#include <unordered_set>
#include <utility>

namespace shelly::wallpaper {

  namespace {

    std::string lower(std::string_view text) {
      std::string out(text);
      std::ranges::transform(out, out.begin(), [](unsigned char c) { return static_cast<char>(std::tolower(c)); });
      return out;
    }

  } // namespace

  // ---- Fill modes -------------------------------------------------------------------------------

  std::optional<FillMode> fill_mode_from(std::string_view name) {
    constexpr std::pair<std::string_view, FillMode> kModes[] = {
        {"center", FillMode::Center},   {"crop", FillMode::Crop},     {"fit", FillMode::Fit},
        {"stretch", FillMode::Stretch}, {"repeat", FillMode::Repeat}, {"span", FillMode::Span},
    };
    for (const auto& [key, mode] : kModes) {
      if (key == name) {
        return mode;
      }
    }
    return std::nullopt;
  }

  // ---- Transitions ------------------------------------------------------------------------------

  std::optional<Transition> transition_from(std::string_view name) {
    for (const TransitionInfo& info : kTransitions) {
      if (info.name == name) {
        return info.transition;
      }
    }
    return std::nullopt;
  }

  std::string_view transition_name(Transition transition) {
    for (const TransitionInfo& info : kTransitions) {
      if (info.transition == transition) {
        return info.name;
      }
    }
    return "fade";
  }

  std::vector<Transition> transitions_from(const std::vector<std::string>& names) {
    std::vector<Transition> out;
    for (const std::string& name : names) {
      if (const std::optional<Transition> transition = transition_from(name)) {
        out.push_back(*transition);
      }
    }
    return out;
  }

  TransitionParams
  randomize_params(Transition transition, float smoothness, float aspect_ratio, const Uniform& uniform) {
    TransitionParams params;
    params.smoothness = smoothness;
    params.aspect_ratio = aspect_ratio;
    const auto centre = [&] {
      params.center_x = uniform(0.2F, 0.8F);
      params.center_y = uniform(0.2F, 0.8F);
    };

    switch (transition) {
    case Transition::Wipe:
      params.direction = std::floor(uniform(0.0F, 4.0F));
      break;
    case Transition::Disc:
    case Transition::Vortex:
      centre();
      break;
    case Transition::Stripes:
      params.stripe_count = std::round(uniform(4.0F, 24.0F));
      params.angle = uniform(0.0F, 360.0F);
      break;
    case Transition::Honeycomb:
      params.cell_size = uniform(0.02F, 0.06F);
      centre();
      break;
    case Transition::Pixel:
      params.cell_size = uniform(0.02F, 0.05F);
      centre();
      break;
    case Transition::Diamond:
      params.cell_size = uniform(0.0345F, 0.069F);
      centre();
      break;
    case Transition::Golden:
      centre();
      params.angle = uniform(0.0F, 360.0F);
      break;
    case Transition::Melt:
      params.angle = uniform(0.0F, 360.0F);
      break;
    case Transition::Fade:
    case Transition::Zoom:
    case Transition::Crt:
      break;
    }
    return params;
  }

  Transition pick_transition(const std::vector<Transition>& pool, const Uniform& uniform) {
    if (pool.empty()) {
      return Transition::Fade;
    }
    const auto index = static_cast<std::size_t>(std::floor(uniform(0.0F, static_cast<float>(pool.size()))));
    return pool[std::min(index, pool.size() - 1)];
  }

  float progress_at(float time) {
    const float t = std::clamp(time, 0.0F, 1.0F);
    if (t < 0.5F) {
      return 4.0F * t * t * t;
    }
    const float f = (-2.0F * t) + 2.0F;
    return 1.0F - (f * f * f / 2.0F);
  }

  // ---- Output geometry --------------------------------------------------------------------------

  Span compute_span(const std::vector<OutputGeometry>& outputs, std::string_view connector) {
    Span span;
    bool have_bounds = false;
    int min_x = 0;
    int min_y = 0;
    int max_x = 0;
    int max_y = 0;
    const OutputGeometry* self = nullptr;
    for (const OutputGeometry& output : outputs) {
      if (output.width <= 0 || output.height <= 0) {
        continue;
      }
      const int right = output.x + output.width;
      const int bottom = output.y + output.height;
      if (!have_bounds) {
        min_x = output.x;
        min_y = output.y;
        max_x = right;
        max_y = bottom;
        have_bounds = true;
      } else {
        min_x = std::min(min_x, output.x);
        min_y = std::min(min_y, output.y);
        max_x = std::max(max_x, right);
        max_y = std::max(max_y, bottom);
      }
      if (output.connector == connector) {
        self = &output;
      }
    }
    if (!have_bounds || self == nullptr) {
      return span;
    }
    span.offset_x = static_cast<float>(self->x - min_x);
    span.offset_y = static_cast<float>(self->y - min_y);
    span.monitor_width = static_cast<float>(self->width);
    span.monitor_height = static_cast<float>(self->height);
    span.total_width = static_cast<float>(max_x - min_x);
    span.total_height = static_cast<float>(max_y - min_y);
    return span;
  }

  Coverage texture_coverage(const std::vector<OutputGeometry>& outputs, std::string_view connector, FillMode mode) {
    const auto output = std::ranges::find(outputs, connector, &OutputGeometry::connector);
    if (output == outputs.end() || output->width <= 0 || output->height <= 0) {
      return {};
    }
    auto width = static_cast<double>(output->width);
    auto height = static_cast<double>(output->height);
    switch (mode) {
    case FillMode::Center:
    case FillMode::Repeat:
      return {};
    case FillMode::Span: {
      // Without span geometry the shader falls back to crop on this output.
      const Span span = compute_span(outputs, connector);
      if (span.valid()) {
        width = span.total_width;
        height = span.total_height;
      }
      break;
    }
    case FillMode::Crop:
    case FillMode::Fit:
    case FillMode::Stretch:
      break;
    }
    const double scale = output->scale > 0.0 ? output->scale : 1.0;
    return {static_cast<int>(std::ceil(width * scale)), static_cast<int>(std::ceil(height * scale))};
  }

  int reduction_level(int width, int height, Coverage coverage) {
    if (coverage.empty()) {
      return 0;
    }
    int level = 0;
    while ((width >> (level + 1)) >= coverage.width && (height >> (level + 1)) >= coverage.height) {
      ++level;
    }
    return level;
  }

  // Each output pixel averages a 2 × 2 block, the box filter glGenerateMipmap uses. Runs in
  // place: every write lands at or before the block being read, and only on bytes no later
  // block reads. The result is packed tightly (stride = width × 4).
  void halve_in_place(std::vector<std::uint8_t>& pixels, int& width, int& height, int& stride) {
    constexpr std::size_t kChannels = 4;
    const int half_width = width / 2;
    const int half_height = height / 2;
    const auto source_stride = static_cast<std::size_t>(stride);
    std::uint8_t* data = pixels.data();
    for (int y = 0; y < half_height; ++y) {
      const std::uint8_t* top = data + (static_cast<std::size_t>(y) * 2U * source_stride);
      const std::uint8_t* bottom = top + source_stride;
      std::uint8_t* out = data + (static_cast<std::size_t>(y) * static_cast<std::size_t>(half_width) * kChannels);
      for (int x = 0; x < half_width; ++x) {
        const std::size_t left = static_cast<std::size_t>(x) * 2U * kChannels;
        for (std::size_t c = 0; c < kChannels; ++c) {
          const std::size_t s = left + c;
          const unsigned sum = top[s] + top[s + kChannels] + bottom[s] + bottom[s + kChannels] + 2U;
          out[(static_cast<std::size_t>(x) * kChannels) + c] = static_cast<std::uint8_t>(sum >> 2U);
        }
      }
    }
    width = half_width;
    height = half_height;
    stride = half_width * static_cast<int>(kChannels);
    pixels.resize(static_cast<std::size_t>(width) * static_cast<std::size_t>(height) * kChannels);
  }

  Placement placement(
      FillMode mode, double output_width, double output_height, double image_width, double image_height,
      const Span& span
  ) {
    if (output_width <= 0.0 || output_height <= 0.0 || image_width <= 0.0 || image_height <= 0.0) {
      return {};
    }
    const auto centred = [&](double scale) {
      const double width = image_width * scale;
      const double height = image_height * scale;
      return Placement{(output_width - width) / 2.0, (output_height - height) / 2.0, width, height};
    };
    switch (mode) {
    case FillMode::Center:
      return centred(1.0);
    case FillMode::Crop:
      return centred(std::max(output_width / image_width, output_height / image_height));
    case FillMode::Fit:
      return centred(std::min(output_width / image_width, output_height / image_height));
    case FillMode::Stretch:
      return {0.0, 0.0, output_width, output_height};
    case FillMode::Repeat:
      return {0.0, 0.0, image_width, image_height};
    case FillMode::Span: {
      if (!span.valid() || span.monitor_width <= 0.0F || span.monitor_height <= 0.0F) {
        return centred(std::max(output_width / image_width, output_height / image_height));
      }
      // The image covers the whole desktop, centred on it; this output shows its own slice.
      const double scale = std::max(span.total_width / image_width, span.total_height / image_height);
      const double width = image_width * scale;
      const double height = image_height * scale;
      const double desktop_x = (span.total_width - width) / 2.0;
      const double desktop_y = (span.total_height - height) / 2.0;
      const double to_output_x = output_width / span.monitor_width;
      const double to_output_y = output_height / span.monitor_height;
      return {
          (desktop_x - span.offset_x) * to_output_x, (desktop_y - span.offset_y) * to_output_y, width * to_output_x,
          height * to_output_y
      };
    }
    }
    return {};
  }

  // ---- Switching ----------------------------------------------------------------------------------

  std::optional<std::string> Changer::want(const std::string& path) {
    if (path.empty()) {
      current_.clear();
      incoming_.clear();
      loading_.clear();
      queued_.clear();
      transitioning_ = false;
      fading_in_ = false;
      direction_ = Direction::Forward;
      time_ = 0.0F;
      return std::nullopt;
    }
    // Already there, or heading there: a decode under way is no longer needed.
    if (!transitioning_ && path == current_) {
      loading_.clear();
      return std::nullopt;
    }
    if (transitioning_) {
      // Back to the wallpaper being left: the transition runs back from where it is. To the
      // one coming in: forward again. Anything else waits for the transition to end.
      if (path == current_) {
        queued_.clear();
        direction_ = Direction::Reverse;
        return std::nullopt;
      }
      if (path == incoming_) {
        queued_.clear();
        direction_ = Direction::Forward;
        return std::nullopt;
      }
      queued_ = path;
      return std::nullopt;
    }
    if (path == loading_) {
      return std::nullopt;
    }
    loading_ = path;
    return path;
  }

  Changer::Arrival Changer::loaded(const std::string& path, bool animate, bool on_startup) {
    if (loading_.empty() || path != loading_) {
      return Arrival::Ignored;
    }
    loading_.clear();
    if (current_.empty()) {
      if (animate && on_startup) {
        incoming_ = path;
        fading_in_ = true;
        start(Direction::Forward);
        return Arrival::FadeIn;
      }
      current_ = path;
      return Arrival::Shown;
    }
    if (!animate) {
      current_ = path;
      return Arrival::Shown;
    }
    incoming_ = path;
    start(Direction::Forward);
    return Arrival::Transition;
  }

  void Changer::failed(const std::string& path) {
    if (path == loading_) {
      loading_.clear();
    }
  }

  void Changer::start(Direction direction) {
    transitioning_ = true;
    direction_ = direction;
    time_ = direction == Direction::Forward ? 0.0F : 1.0F;
  }

  Changer::Step Changer::advance(double elapsed_ms, double duration_ms) {
    if (!transitioning_) {
      return {};
    }
    const double delta = duration_ms <= 0.0 ? 1.0 : std::max(0.0, elapsed_ms) / duration_ms;
    time_ += static_cast<float>(direction_ == Direction::Forward ? delta : -delta);
    if ((direction_ == Direction::Forward && time_ >= 1.0F) || (direction_ == Direction::Reverse && time_ <= 0.0F)) {
      return finish();
    }
    return {};
  }

  Changer::Step Changer::finish() {
    if (!transitioning_) {
      return {};
    }
    Step step;
    step.finished = true;
    if (direction_ == Direction::Forward) {
      current_ = incoming_;
      step.promoted = true;
    }
    incoming_.clear();
    transitioning_ = false;
    fading_in_ = false;
    direction_ = Direction::Forward;
    time_ = 0.0F;
    std::string queued = std::exchange(queued_, std::string{});
    if (!queued.empty() && queued != current_) {
      step.load = want(queued);
    }
    return step;
  }

  bool selects(std::string_view selector, std::string_view connector, std::string_view description) {
    if (selector.empty()) {
      return false;
    }
    if (selector == connector) {
      return true;
    }
    std::string word;
    const auto matches = [&] { return !word.empty() && word == selector; };
    for (const char c : description) {
      if (std::isalnum(static_cast<unsigned char>(c)) != 0 || c == '-' || c == '_') {
        word.push_back(c);
        continue;
      }
      if (matches()) {
        return true;
      }
      word.clear();
    }
    return matches();
  }

  // ---- Folders and picks ------------------------------------------------------------------------

  bool is_image_path(const std::filesystem::path& path) {
    const std::string extension = lower(path.extension().string());
    return std::ranges::find(kImageExtensions, extension) != kImageExtensions.end();
  }

  int natural_compare(std::string_view a, std::string_view b) {
    std::size_t i = 0;
    std::size_t j = 0;
    while (i < a.size() && j < b.size()) {
      const auto ac = static_cast<unsigned char>(a[i]);
      const auto bc = static_cast<unsigned char>(b[j]);
      if (std::isdigit(ac) != 0 && std::isdigit(bc) != 0) {
        std::size_t a_zero = i;
        while (a_zero < a.size() && a[a_zero] == '0') {
          ++a_zero;
        }
        std::size_t b_zero = j;
        while (b_zero < b.size() && b[b_zero] == '0') {
          ++b_zero;
        }
        std::size_t a_end = a_zero;
        while (a_end < a.size() && std::isdigit(static_cast<unsigned char>(a[a_end])) != 0) {
          ++a_end;
        }
        std::size_t b_end = b_zero;
        while (b_end < b.size() && std::isdigit(static_cast<unsigned char>(b[b_end])) != 0) {
          ++b_end;
        }
        const std::size_t a_length = a_end - a_zero;
        const std::size_t b_length = b_end - b_zero;
        if (a_length != b_length) {
          return a_length < b_length ? -1 : 1;
        }
        for (std::size_t k = 0; k < a_length; ++k) {
          if (a[a_zero + k] != b[b_zero + k]) {
            return static_cast<unsigned char>(a[a_zero + k]) < static_cast<unsigned char>(b[b_zero + k]) ? -1 : 1;
          }
        }
        // Equal values: fewer leading zeros first.
        const std::size_t a_digits = a_end - i;
        const std::size_t b_digits = b_end - j;
        if (a_digits != b_digits) {
          return a_digits < b_digits ? -1 : 1;
        }
        i = a_end;
        j = b_end;
        continue;
      }
      const auto al = static_cast<unsigned char>(std::tolower(ac));
      const auto bl = static_cast<unsigned char>(std::tolower(bc));
      if (al != bl) {
        return al < bl ? -1 : 1;
      }
      ++i;
      ++j;
    }
    if (i == a.size() && j == b.size()) {
      return 0;
    }
    return i == a.size() ? -1 : 1;
  }

  std::filesystem::path expand_home(std::string_view path, const std::filesystem::path& home) {
    if (path == "~") {
      return home;
    }
    if (path.starts_with("~/")) {
      return home / std::filesystem::path(std::string(path.substr(2)));
    }
    return std::filesystem::path(std::string(path));
  }

  std::filesystem::path pictures_folder() {
    if (const char* variable = std::getenv("XDG_PICTURES_DIR"); variable != nullptr && variable[0] != '\0') {
      const std::filesystem::path path = expand_home(variable, g_get_home_dir());
      if (path.is_absolute()) {
        return path;
      }
    }
    if (const char* special = g_get_user_special_dir(G_USER_DIRECTORY_PICTURES); special != nullptr) {
      return special;
    }
    return std::filesystem::path(g_get_home_dir()) / "Pictures";
  }

  std::vector<std::string> list_images(const std::filesystem::path& folder, bool recursive) {
    std::vector<std::string> out;
    std::error_code error;
    if (!std::filesystem::is_directory(folder, error)) {
      return out;
    }
    // Each real folder once, so a symlink back up the tree cannot loop.
    std::unordered_set<std::string> visited;
    std::vector<std::filesystem::path> pending{folder};
    while (!pending.empty()) {
      const std::filesystem::path directory = std::move(pending.back());
      pending.pop_back();
      const std::filesystem::path real = std::filesystem::canonical(directory, error);
      if (error || !visited.insert(real.string()).second) {
        error.clear();
        continue;
      }
      std::filesystem::directory_iterator it(
          directory, std::filesystem::directory_options::skip_permission_denied, error
      );
      if (error) {
        error.clear();
        continue;
      }
      for (; it != std::filesystem::directory_iterator(); it.increment(error)) {
        if (error) {
          break;
        }
        const std::filesystem::directory_entry& entry = *it;
        std::error_code type_error;
        if (entry.is_regular_file(type_error) && !type_error) {
          if (is_image_path(entry.path())) {
            out.push_back(entry.path().string());
          }
        } else if (recursive && entry.is_directory(type_error) && !type_error) {
          pending.push_back(entry.path());
        }
      }
      error.clear();
    }
    std::ranges::sort(out, [](const std::string& a, const std::string& b) { return natural_less(a, b); });
    return out;
  }

  std::string pick_alphabetical(std::vector<std::string> candidates, const std::string& current, int direction) {
    if (candidates.empty()) {
      return {};
    }
    std::ranges::sort(candidates, [](const std::string& a, const std::string& b) { return natural_less(a, b); });
    if (candidates.size() == 1) {
      return candidates.front();
    }
    const auto it = std::ranges::find(candidates, current);
    if (it == candidates.end()) {
      return candidates.front();
    }
    const std::size_t count = candidates.size();
    const auto index = static_cast<std::size_t>(std::distance(candidates.begin(), it));
    const std::size_t step = direction < 0 ? count - 1 : 1;
    return candidates[(index + step) % count];
  }

  std::string ShuffleState::pick(
      const std::string& scope, const std::string& source, const std::vector<std::string>& candidates,
      const std::string& current, float unit
  ) {
    if (candidates.empty()) {
      return {};
    }
    std::set<std::string>& seen = seen_[scope][source];
    const std::set<std::string> candidate_set(candidates.begin(), candidates.end());
    std::erase_if(seen, [&](const std::string& path) { return !candidate_set.contains(path); });
    if (candidate_set.contains(current)) {
      seen.insert(current);
    }

    std::vector<const std::string*> available;
    const auto collect = [&] {
      available.clear();
      for (const std::string& candidate : candidates) {
        if (candidate != current && !seen.contains(candidate)) {
          available.push_back(&candidate);
        }
      }
    };
    collect();
    if (available.empty()) {
      // Everything has been shown: start over, still not repeating the current one.
      seen.clear();
      if (candidate_set.contains(current)) {
        seen.insert(current);
      }
      collect();
    }
    if (available.empty()) {
      return candidates.front();
    }
    if (!std::isfinite(unit)) {
      unit = 0.0F;
    }
    unit = std::clamp(unit, 0.0F, 1.0F);
    const std::size_t index =
        std::min(static_cast<std::size_t>(unit * static_cast<float>(available.size())), available.size() - 1);
    std::string picked = *available[index];
    seen.insert(picked);
    return picked;
  }

  std::string ShuffleState::to_json() const {
    nlohmann::json scopes = nlohmann::json::object();
    for (const auto& [scope, sources] : seen_) {
      nlohmann::json by_source = nlohmann::json::object();
      for (const auto& [source, paths] : sources) {
        by_source[source] = paths;
      }
      scopes[scope] = std::move(by_source);
    }
    const nlohmann::json root{{"version", 2}, {"scopes", std::move(scopes)}};
    // A path that is not UTF-8 cannot go into JSON; it is replaced rather than thrown on.
    return root.dump(2, ' ', false, nlohmann::json::error_handler_t::replace) + '\n';
  }

  bool ShuffleState::from_json(std::string_view text) {
    seen_.clear();
    const nlohmann::json root = nlohmann::json::parse(text, nullptr, false);
    if (root.is_discarded() || !root.is_object() || root.value("version", 0) != 2) {
      return false;
    }
    const auto scopes = root.find("scopes");
    if (scopes == root.end() || !scopes->is_object()) {
      return false;
    }
    for (const auto& [scope, sources] : scopes->items()) {
      if (!sources.is_object()) {
        continue;
      }
      for (const auto& [source, paths] : sources.items()) {
        if (!paths.is_array()) {
          continue;
        }
        std::set<std::string>& seen = seen_[scope][source];
        for (const nlohmann::json& path : paths) {
          if (path.is_string()) {
            seen.insert(path.get<std::string>());
          }
        }
      }
    }
    return true;
  }

  // ---- The chosen wallpapers ---------------------------------------------------------------------

  const std::string& Selection::path_for(const std::string& connector) const {
    if (const auto found = outputs.find(connector); found != outputs.end() && !found->second.empty()) {
      return found->second;
    }
    return fallback;
  }

  std::string Selection::to_json() const {
    nlohmann::json root = nlohmann::json::object();
    root["default"] = fallback;
    root["outputs"] = outputs;
    return root.dump(2, ' ', false, nlohmann::json::error_handler_t::replace) + '\n';
  }

  std::optional<Selection> Selection::from_json(std::string_view text) {
    const nlohmann::json root = nlohmann::json::parse(text, nullptr, false);
    if (root.is_discarded() || !root.is_object()) {
      return std::nullopt;
    }
    Selection selection;
    if (const auto fallback = root.find("default"); fallback != root.end() && fallback->is_string()) {
      selection.fallback = fallback->get<std::string>();
    }
    if (const auto outputs = root.find("outputs"); outputs != root.end() && outputs->is_object()) {
      for (const auto& [connector, path] : outputs->items()) {
        if (path.is_string() && !path.get<std::string>().empty()) {
          selection.outputs.emplace(connector, path.get<std::string>());
        }
      }
    }
    return selection;
  }

} // namespace shelly::wallpaper
