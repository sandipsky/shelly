// CLW-01, CLW-04: clipboard history without I/O (docs/parity/clipboard.md).

#include "core/clipboard.hpp"
#include "services/session_service.hpp"

#include <catch2/catch_test_macros.hpp>
#include <string>
#include <vector>

namespace clipboard = shelly::clipboard;
using clipboard::Entry;
using clipboard::History;

namespace {

  Entry text(std::string id, std::string sha, std::uint64_t size = 10) {
    Entry entry;
    entry.id = std::move(id);
    entry.data_mime = "text/plain;charset=utf-8";
    entry.mime_types = {entry.data_mime};
    entry.size = size;
    entry.sha256 = std::move(sha);
    return entry;
  }

  Entry image(std::string id, std::string sha, std::uint64_t size) {
    Entry entry = text(std::move(id), std::move(sha), size);
    entry.data_mime = "image/png";
    entry.mime_types = {entry.data_mime};
    return entry;
  }

  std::vector<std::string> ids(const History& history) {
    std::vector<std::string> out;
    for (const Entry& entry : history.entries()) {
      out.push_back(entry.id);
    }
    return out;
  }

} // namespace

TEST_CASE("The type read follows the reference's order", "[clipboard]") {
  using Types = std::vector<std::string>;
  CHECK(clipboard::choose_mime(Types{"image/png", "UTF8_STRING", "text/plain"}) == "text/plain");
  CHECK(clipboard::choose_mime(Types{"text/html", "image/jpeg", "image/png"}) == "image/png");
  CHECK_FALSE(clipboard::choose_mime(Types{"text/html", "image/webp"}).has_value());
  CHECK(clipboard::is_sensitive(Types{"text/plain", "x-kde-passwordManagerHint"}));
  CHECK_FALSE(clipboard::is_sensitive(Types{"text/plain"}));
  CHECK(clipboard::offer_types("UTF8_STRING") == Types{"UTF8_STRING", "text/plain;charset=utf-8", "text/plain"});
  CHECK(clipboard::offer_types("text/plain") == Types{"text/plain", "text/plain;charset=utf-8"});
  CHECK(clipboard::offer_types("image/png") == Types{"image/png"});
}

TEST_CASE("Text checks and previews", "[clipboard]") {
  CHECK(clipboard::is_blank_text(" \t\n\r\f\v"));
  CHECK(clipboard::is_blank_text(std::string("\0\0", 2)));
  CHECK_FALSE(clipboard::is_blank_text("  a "));
  CHECK(clipboard::text_preview("a\tb\nc") == "a b c");
  // A cut inside a UTF-8 sequence goes back to its start: 199 'a' then a 2-byte "é".
  const std::string long_text = std::string(199, 'a') + "\xC3\xA9" + "tail";
  CHECK(clipboard::text_preview(long_text) == std::string(199, 'a'));
  CHECK(clipboard::text_preview(std::string(300, 'x')).size() == 200);
}

TEST_CASE("Cut-off images are not offered again", "[clipboard]") {
  const std::string png_end = std::string("\0\0\0\0IEND\xAE\x42\x60\x82", 12);
  CHECK(clipboard::payload_looks_complete("image/png", "header" + png_end));
  CHECK_FALSE(clipboard::payload_looks_complete("image/png", "header and half a chunk"));
  CHECK(clipboard::payload_looks_complete("image/jpeg", "\xFF\xD8...\xFF\xD9"));
  CHECK_FALSE(clipboard::payload_looks_complete("image/jpeg", "\xFF\xD8..."));
  CHECK(clipboard::payload_looks_complete("text/plain", "cut sho")); // Text is offered even when cut.
}

TEST_CASE("Duplicates: pins and the newest unpinned entry only", "[clipboard]") {
  History history;
  CHECK(history.add(text("1", "A")) == History::Added::Added);
  CHECK(history.add(text("2", "A")) == History::Added::Duplicate); // Same as the newest.
  CHECK(history.add(text("3", "B")) == History::Added::Added);
  CHECK(history.add(text("4", "A")) == History::Added::Added); // A, B, A: three entries.
  CHECK(ids(history) == std::vector<std::string>{"4", "3", "1"});

  history.set_pinned("3", true);
  CHECK(ids(history) == std::vector<std::string>{"3", "4", "1"});
  CHECK(history.add(text("5", "B")) == History::Added::Duplicate); // Equal to a pin.
  // Text types count as one; an image with the same bytes does not.
  Entry other_text = text("6", "A");
  other_text.data_mime = "UTF8_STRING";
  CHECK(history.add(other_text) == History::Added::Duplicate);
  CHECK(history.add(image("7", "A", 10)) == History::Added::Added);
}

TEST_CASE("Pins, promotion and clearing", "[clipboard]") {
  History history;
  for (const char* id : {"a", "b", "c", "d"}) {
    history.add(text(id, id));
  }
  CHECK(ids(history) == std::vector<std::string>{"d", "c", "b", "a"});
  history.set_pinned("b", true);
  history.set_pinned("a", true); // The most recently pinned on top.
  CHECK(ids(history) == std::vector<std::string>{"a", "b", "d", "c"});
  history.promote("c", 99);
  CHECK(ids(history) == std::vector<std::string>{"a", "b", "c", "d"});
  CHECK(history.find("c")->captured_ms == 99);
  history.promote("b", 100); // A pin stays where it is.
  CHECK(ids(history) == std::vector<std::string>{"a", "b", "c", "d"});
  history.set_pinned("a", false); // To the top of the unpinned ones.
  CHECK(ids(history) == std::vector<std::string>{"b", "a", "c", "d"});
  static_cast<void>(history.take_removed());
  history.clear(true);
  CHECK(ids(history) == std::vector<std::string>{"b"});
  CHECK(history.take_removed().size() == 3);
  history.clear(false);
  CHECK(history.entries().empty());
}

TEST_CASE("Trimming by count, then by bytes with images first", "[clipboard]") {
  History history;
  history.set_max_entries(3);
  history.add(text("pin", "P"));
  history.set_pinned("pin", true);
  for (const char* id : {"1", "2", "3", "4"}) {
    history.add(text(id, id));
  }
  // Pins are extra; the oldest unpinned went.
  CHECK(ids(history) == std::vector<std::string>{"pin", "4", "3", "2"});
  CHECK(history.take_removed() == std::vector<std::string>{"1"});

  History bytes;
  bytes.add(text("t1", "t1", 100 * clipboard::kMiB / 100));
  bytes.add(image("i1", "i1", 30 * clipboard::kMiB));
  bytes.add(text("t2", "t2", 10));
  for (int i = 0; i < 8; ++i) {
    bytes.add(image("big" + std::to_string(i), "big" + std::to_string(i), 30 * clipboard::kMiB));
  }
  // Over 256 MiB: the oldest image goes before the older text.
  const std::vector<std::string> left = ids(bytes);
  CHECK(std::ranges::find(left, "i1") == left.end());
  CHECK(std::ranges::find(left, "t1") != left.end());
}

TEST_CASE("The manifest round-trips and refuses bad entries", "[clipboard]") {
  std::vector<Entry> entries = {text("1-1", "a"), image("1-2", "b", 2048)};
  entries[0].pinned = false;
  entries[1].pinned = true;
  entries[0].preview = "hello";
  const std::optional<std::vector<Entry>> parsed = clipboard::parse_manifest(clipboard::to_manifest(entries));
  REQUIRE(parsed);
  REQUIRE(parsed->size() == 2);
  CHECK((*parsed)[0].id == "1-2"); // Pins first.
  CHECK((*parsed)[0].pinned);
  CHECK((*parsed)[1] == entries[0]);

  CHECK_FALSE(clipboard::parse_manifest("not json"));
  CHECK_FALSE(clipboard::parse_manifest(R"({"entries":[{"id":"../x","data_mime_type":"text/plain","byte_size":1}]})"));
  CHECK_FALSE(
      clipboard::parse_manifest(
          R"({"entries":[{"id":"a","data_mime_type":"text/plain","byte_size":1},{"id":"a","data_mime_type":"text/plain","byte_size":1}]})"
      )
  );
  CHECK_FALSE(clipboard::parse_manifest(R"({"entries":[{"id":"a","data_mime_type":"text/plain","byte_size":0}]})"));
  CHECK(clipboard::parse_manifest(R"({"entries":[]})")->empty());
  CHECK(clipboard::valid_id("1731850000000-3"));
  CHECK_FALSE(clipboard::valid_id(""));
  CHECK_FALSE(clipboard::valid_id("a/b"));
}

TEST_CASE("Loaded history joins behind this session's captures", "[clipboard]") {
  History history;
  history.add(text("new", "N"));
  std::vector<Entry> loaded = {text("old-pin", "P"), text("old", "O"), text("new", "N")};
  loaded[0].pinned = true;
  history.merge_loaded(loaded);
  CHECK(ids(history) == std::vector<std::string>{"old-pin", "new", "old"});
}

TEST_CASE("Relative times and sizes", "[clipboard]") {
  constexpr std::int64_t kMinute = 60'000;
  CHECK(clipboard::relative_time(0, 30'000) == "just now");
  CHECK(clipboard::relative_time(0, 5 * kMinute) == "5 min ago");
  CHECK(clipboard::relative_time(0, 120 * kMinute) == "2 hr ago");
  CHECK(clipboard::relative_time(0, 24 * 60 * kMinute) == "1 day ago");
  CHECK(clipboard::relative_time(0, 3 * 24 * 60 * kMinute) == "3 days ago");
  CHECK(clipboard::format_size(512) == "512 B");
  CHECK(clipboard::format_size(1229) == "1.2 KB");
  CHECK(clipboard::format_size(3 * clipboard::kMiB) == "3.0 MB");
}

TEST_CASE("Session action ids are SES-01's", "[session]") {
  using shelly::services::SessionAction;
  CHECK(shelly::services::session_action_from_id("shutdown") == SessionAction::Shutdown);
  CHECK_FALSE(shelly::services::session_action_from_id("hibernate"));
  for (const SessionAction action : shelly::services::kSessionActions) {
    CHECK(shelly::services::session_action_from_id(shelly::services::session_action_id(action)) == action);
  }
  CHECK(shelly::services::session_action_label(SessionAction::Logout) == "Log out");
}
