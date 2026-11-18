#include "core/time_format.hpp"

#include <algorithm>
#include <chrono>
#include <cstdint>
#include <format>
#include <glib.h>
#include <langinfo.h>
#include <locale>
#include <optional>
#include <stdexcept>
#include <vector>

namespace shelly::time_format {

  namespace {

    // strftime into a buffer that grows until the result fits.
    std::string run_strftime(const std::string& spec, const std::tm& fields) {
      if (spec.empty()) {
        return {};
      }
      std::size_t size = std::max<std::size_t>(64, spec.size() * 4 + 16);
      for (int attempt = 0; attempt < 7; ++attempt) {
        std::vector<char> buffer(size);
        const std::size_t written = std::strftime(buffer.data(), buffer.size(), spec.c_str(), &fields);
        if (written > 0) {
          return std::string(buffer.data(), written);
        }
        size *= 2;
      }
      return {}; // A spec that really formats to nothing, such as "%p" in some locales.
    }

    // The first letter in upper case, by Unicode rules.
    std::string capitalised(const std::string& text) {
      if (text.empty() || !g_utf8_validate(text.c_str(), -1, nullptr)) {
        return text;
      }
      const gunichar first = g_utf8_get_char(text.c_str());
      char encoded[8] = {};
      const int length = g_unichar_to_utf8(g_unichar_toupper(first), encoded);
      return std::string(encoded, static_cast<std::size_t>(length)) + g_utf8_next_char(text.c_str());
    }

    // Expands the tokens strftime does not know: %~A and friends. Everything else,
    // "%%" included, is passed through for strftime.
    std::string expand_own_tokens(std::string_view spec, const std::tm& fields) {
      std::string out;
      for (std::size_t i = 0; i < spec.size(); ++i) {
        if (spec[i] != '%' || i + 1 >= spec.size()) {
          out.push_back(spec[i]);
          continue;
        }
        if (spec[i + 1] == '%') {
          out += "%%";
          ++i;
          continue;
        }
        const bool name_token = spec[i + 1] == '~'
            && i + 2 < spec.size()
            && std::string_view{"aAbBh"}.find(spec[i + 2]) != std::string_view::npos;
        if (!name_token) {
          out.push_back('%');
          continue;
        }
        const std::string name = capitalised(run_strftime(std::string{'%', spec[i + 2]}, fields));
        for (const char c : name) {
          out += c == '%' ? "%%" : std::string(1, c); // The name must not start a new token.
        }
        i += 2;
      }
      return out;
    }

    std::string format_spec(std::string_view spec, const std::tm& fields) {
      return run_strftime(expand_own_tokens(spec, fields), fields);
    }

    // The strftime path for a format with chrono-style fields: text outside braces is
    // literal, "{{" and "}}" are braces, and each {...} holds a colon followed by a
    // strftime spec. Nothing when the format is not of that shape.
    std::optional<std::string> format_fields(std::string_view format, const std::tm& fields) {
      std::string out;
      for (std::size_t i = 0; i < format.size(); ++i) {
        const char c = format[i];
        if (c == '{' && i + 1 < format.size() && format[i + 1] == '{') {
          out.push_back('{');
          ++i;
        } else if (c == '}' && i + 1 < format.size() && format[i + 1] == '}') {
          out.push_back('}');
          ++i;
        } else if (c == '{') {
          const std::size_t close = format.find('}', i);
          if (close == std::string_view::npos) {
            return std::nullopt;
          }
          const std::string_view field = format.substr(i + 1, close - i - 1);
          const std::size_t colon = field.find(':');
          if (colon == std::string_view::npos) {
            return std::nullopt;
          }
          // Fill, alignment and width between the colon and the first token are dropped.
          const std::size_t token = field.find('%', colon);
          if (token == std::string_view::npos) {
            return std::nullopt;
          }
          out += format_spec(field.substr(token), fields);
          i = close;
        } else {
          out.push_back(c);
        }
      }
      return out;
    }

    // The last resort: the format as a std::format string over the local time.
    std::string format_with_std(const std::string& format, const Moment& moment) {
      using namespace std::chrono;
      const local_seconds local{seconds{moment.epoch_seconds + static_cast<std::int64_t>(moment.fields.tm_gmtoff)}};
      try {
        std::locale locale;
        try {
          locale = std::locale("");
        } catch (const std::runtime_error&) {
          locale = std::locale::classic();
        }
        return std::vformat(locale, format, std::make_format_args(local));
      } catch (const std::format_error&) {
        return format; // Shown as it is, so the mistake is visible where it was made.
      }
    }

  } // namespace

  Moment::Moment(const Moment& other)
      : fields(other.fields), epoch_seconds(other.epoch_seconds), zone_abbreviation(other.zone_abbreviation) {
    fields.tm_zone = zone_abbreviation.c_str();
  }

  Moment& Moment::operator=(const Moment& other) {
    if (this != &other) {
      fields = other.fields;
      epoch_seconds = other.epoch_seconds;
      zone_abbreviation = other.zone_abbreviation;
      fields.tm_zone = zone_abbreviation.c_str();
    }
    return *this;
  }

  Moment moment_at(std::int64_t epoch_seconds, const std::string& time_zone) {
    GTimeZone* zone = time_zone.empty() ? nullptr : g_time_zone_new_identifier(time_zone.c_str());
    if (zone == nullptr) {
      zone = g_time_zone_new_local();
    }
    GDateTime* utc = g_date_time_new_from_unix_utc(epoch_seconds);
    GDateTime* local = utc != nullptr ? g_date_time_to_timezone(utc, zone) : nullptr;

    Moment moment;
    moment.epoch_seconds = epoch_seconds;
    if (local != nullptr) {
      moment.fields.tm_year = g_date_time_get_year(local) - 1900;
      moment.fields.tm_mon = g_date_time_get_month(local) - 1;
      moment.fields.tm_mday = g_date_time_get_day_of_month(local);
      moment.fields.tm_hour = g_date_time_get_hour(local);
      moment.fields.tm_min = g_date_time_get_minute(local);
      moment.fields.tm_sec = g_date_time_get_second(local);
      moment.fields.tm_wday = g_date_time_get_day_of_week(local) % 7; // GLib: 1 is Monday, 7 is Sunday.
      moment.fields.tm_yday = g_date_time_get_day_of_year(local) - 1;
      moment.fields.tm_isdst = g_date_time_is_daylight_savings(local) ? 1 : 0;
      moment.fields.tm_gmtoff = static_cast<long>(g_date_time_get_utc_offset(local) / G_USEC_PER_SEC);
      moment.zone_abbreviation = g_date_time_get_timezone_abbreviation(local);
      g_date_time_unref(local);
    }
    moment.fields.tm_zone = moment.zone_abbreviation.c_str();
    if (utc != nullptr) {
      g_date_time_unref(utc);
    }
    g_time_zone_unref(zone);
    return moment;
  }

  Moment now(const std::string& time_zone) { return moment_at(g_get_real_time() / G_USEC_PER_SEC, time_zone); }

  std::string format(std::string_view format, const Moment& moment) {
    if (format.empty()) {
      return {};
    }

    // Backslash and "n" typed into a settings field are a line break. (In a TOML basic
    // string the parser has already made it one.)
    std::string text;
    text.reserve(format.size());
    for (std::size_t i = 0; i < format.size(); ++i) {
      if (format[i] == '\\' && i + 1 < format.size() && format[i + 1] == 'n') {
        text.push_back('\n');
        ++i;
      } else {
        text.push_back(format[i]);
      }
    }

    const bool has_token = text.find('%') != std::string::npos;
    const bool has_brace = text.find('{') != std::string::npos;
    const bool strftime_path =
        text.find("%-") != std::string::npos || (has_token && (!has_brace || text.find("{:") != std::string::npos));
    if (strftime_path) {
      if (!has_brace) {
        return format_spec(text, moment.fields);
      }
      if (std::optional<std::string> formatted = format_fields(text, moment.fields)) {
        return *formatted;
      }
    }
    return format_with_std(text, moment);
  }

  bool shows_seconds(std::string_view format) {
    constexpr std::string_view kFlags = "-_0^#~";
    constexpr std::string_view kSecondTokens = "STXrcs";
    for (std::size_t i = 0; i + 1 < format.size(); ++i) {
      if (format[i] != '%') {
        continue;
      }
      std::size_t j = i + 1;
      if (format[j] == '%') {
        i = j; // "%%" is a literal percent sign.
        continue;
      }
      while (j < format.size() && kFlags.find(format[j]) != std::string_view::npos) {
        ++j;
      }
      while (j < format.size() && format[j] >= '0' && format[j] <= '9') {
        ++j;
      }
      if (j < format.size() && (format[j] == 'E' || format[j] == 'O')) {
        ++j;
      }
      if (j < format.size() && kSecondTokens.find(format[j]) != std::string_view::npos) {
        return true;
      }
      i = j;
    }
    return false;
  }

  std::string split_for_vertical(std::string_view text) {
    const auto is_separator = [](char c) { return c == ' ' || c == '\t' || c == ':'; };
    std::string out;
    bool pending_break = false;
    for (const char c : text) {
      if (is_separator(c)) {
        pending_break = true;
        continue;
      }
      // A break at the very start is dropped, and one at the end is never written.
      if (pending_break && !out.empty() && out.back() != '\n') {
        out.push_back('\n');
      }
      pending_break = false;
      out.push_back(c);
    }
    return out;
  }

  int locale_first_weekday() {
    // The reference's localeFirstDayOfWeek(). The _NL_TIME_* week items are glibc's
    // own; elsewhere the week starts on Monday.
#ifdef __GLIBC__
    // WEEK_1STDAY is a YYYYMMDD date packed into the low 32 bits of the returned
    // pointer; FIRST_WEEKDAY is a 1-based offset from that date's weekday, in its first byte.
    const char* first_weekday_info = nl_langinfo(_NL_TIME_FIRST_WEEKDAY);
    const auto week_1stday =
        static_cast<std::uint32_t>(reinterpret_cast<std::uintptr_t>(nl_langinfo(_NL_TIME_WEEK_1STDAY)));
    if (first_weekday_info != nullptr && week_1stday > 0) {
      const int first_weekday = static_cast<unsigned char>(*first_weekday_info);
      const std::chrono::year_month_day anchor{
          std::chrono::year{static_cast<int>(week_1stday / 10000)}
          / std::chrono::month{static_cast<unsigned>((week_1stday / 100) % 100)}
          / std::chrono::day{static_cast<unsigned>(week_1stday % 100)}
      };
      if (first_weekday >= 1 && anchor.ok()) {
        const auto anchor_weekday = static_cast<int>(std::chrono::weekday{std::chrono::sys_days{anchor}}.c_encoding());
        return (anchor_weekday + first_weekday - 1) % 7;
      }
    }
#endif
    return 1;
  }

  std::string duration(std::int64_t seconds) {
    if (seconds <= 0) {
      return "0 s";
    }
    const std::int64_t hours = seconds / 3600;
    const std::int64_t minutes = (seconds % 3600) / 60;
    const std::int64_t rest = seconds % 60;
    std::string out;
    const auto part = [&out](std::int64_t value, std::string_view unit) {
      if (!out.empty()) {
        out += ' ';
      }
      out += std::to_string(value);
      out += ' ';
      out += unit;
    };
    if (hours > 0) {
      part(hours, "h");
    }
    if (minutes > 0 || (hours > 0 && rest > 0)) {
      part(minutes, "min");
    }
    if (rest > 0) {
      part(rest, "s");
    }
    return out;
  }

} // namespace shelly::time_format
