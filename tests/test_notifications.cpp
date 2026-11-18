// NOT-01 to NOT-07, TEST-01: notification filter rules, ingest cleaning, the manager and
// the history file (docs/parity/notifications.md).
#include "core/config/snapshot.hpp"
#include "core/config/writer.hpp"
#include "core/notifications.hpp"
#include "support.hpp"

#include <catch2/catch_test_macros.hpp>
#include <string>
#include <vector>

using namespace shelly::notifications;
using shelly::test::read_file;
using shelly::test::TempDir;
using shelly::test::write_file;

namespace {

  struct FakeClock {
    std::int64_t steady = 1'000'000;
    std::int64_t wall = 1'700'000'000'000;

    Manager::Clocks clocks() {
      return Manager::Clocks{[this] { return steady; }, [this] { return wall; }};
    }
  };

  Request request(std::string app, std::string summary, std::string body = {}) {
    Request r;
    r.app_name = std::move(app);
    r.summary = std::move(summary);
    r.body = std::move(body);
    r.sender = ":1.42";
    return r;
  }

  Filter filter(std::string match, std::string content = {}) {
    Filter f;
    f.name = match.empty() ? "content" : match;
    f.match = std::move(match);
    f.match_content = std::move(content);
    if (!f.match_content.empty()) {
      try {
        f.pattern = std::make_shared<const std::regex>(
            f.match_content, std::regex_constants::ECMAScript | std::regex_constants::icase
        );
      } catch (const std::regex_error&) {
        f.pattern_invalid = true;
      }
    }
    return f;
  }

  struct Recorder {
    std::vector<std::pair<std::uint32_t, Event>> events;
    std::vector<std::pair<std::uint32_t, CloseReason>> closed;
    std::vector<std::pair<std::uint32_t, std::string>> actions;

    explicit Recorder(Manager& manager) {
      manager.signal_event().connect([this](const Notification& n, Event e) { events.emplace_back(n.id, e); });
      manager.signal_closed().connect([this](std::uint32_t id, CloseReason reason, const std::string&) {
        closed.emplace_back(id, reason);
      });
      manager.signal_action().connect([this](std::uint32_t id, const std::string& key, const std::string&, Origin) {
        actions.emplace_back(id, key);
      });
    }
  };

} // namespace

TEST_CASE("markup is stripped the way the reference strips it", "[notifications]") {
  CHECK(sanitize_markup("<b>bold</b> a<br>b &amp; c") == "bold a\nb & c");
  CHECK(sanitize_markup("<I>x</I><BR/>y<br />z") == "x\ny\nz");
  CHECK(sanitize_markup("<a href=\"https://x\">link</a>") == "link");
  CHECK(sanitize_markup("<img src=\"a.png\" alt=\"pic\"/>") == "");
  CHECK(sanitize_markup("1 < 2 and <span>kept</span>") == "1 < 2 and <span>kept</span>");
  CHECK(sanitize_markup("&lt;tag&gt; &quot;q&quot; &apos;a&apos; &nbsp;") == "<tag> \"q\" 'a' &nbsp;");
}

TEST_CASE("texts are cut at a character boundary", "[notifications]") {
  CHECK(truncate_utf8("abc", 2) == "ab");
  const std::string word = "\xC3\xA9t\xC3\xA9"; // "été", 5 bytes
  CHECK(truncate_utf8(word, 1).empty());
  CHECK(truncate_utf8(word, 2) == "\xC3\xA9");
  CHECK(truncate_utf8(word, 4) == "\xC3\xA9t");
  CHECK(trim_leading_blank_lines("\n  \nfirst\n\nsecond") == "first\n\nsecond");
  CHECK(trim_leading_blank_lines(" \n\t").empty());
}

TEST_CASE("timeouts, actions and urgency are normalised", "[notifications]") {
  CHECK(normalize_timeout(-1) == kDefaultTimeoutMs);
  CHECK(normalize_timeout(0) == 0);
  CHECK(normalize_timeout(2500) == 2500);
  CHECK(
      sanitize_actions({"", "Empty key", "yes", "  ", "no", "No", "odd"})
      == std::vector<std::string>{"yes", "Action", "no", "No"}
  );
  CHECK(urgency_from_byte(0) == Urgency::Low);
  CHECK(urgency_from_byte(2) == Urgency::Critical);
  CHECK(urgency_from_byte(7) == Urgency::Normal);
}

TEST_CASE("technical ids become readable names", "[notifications]") {
  CHECK(looks_like_technical_id("org.gnome.Nautilus"));
  CHECK(looks_like_technical_id("telegram-desktop"));
  CHECK(looks_like_technical_id("firefox"));
  CHECK_FALSE(looks_like_technical_id("Firefox"));
  CHECK_FALSE(looks_like_technical_id("Visual Studio Code"));
  CHECK(prettify_identifier("telegram-desktop") == "Telegram Desktop");
  CHECK(normalize_desktop_key("/usr/share/applications/org.gnome.Nautilus.desktop") == "org.gnome.Nautilus");
}

TEST_CASE("filter rules match like the reference's", "[notifications][filters]") {
  const FilterFields mail{"Thunderbird Mail", "email.arrived", "org.mozilla.Thunderbird", "Re: lunch", "See you"};

  SECTION("a token matches the app name, contained or equal, ignoring case") {
    CHECK(matches_token("thunderbird", mail));
    CHECK(matches_token("MAIL", mail));
    CHECK(matches_token("email.arrived", mail));
    CHECK(matches_token("org.mozilla.thunderbird", mail));
    CHECK_FALSE(matches_token("email", mail)); // Categories and entries match whole only.
    CHECK_FALSE(matches_token("", mail));
  }

  SECTION("the first enabled match decides") {
    Filter off = filter("thunderbird");
    off.enabled = false;
    off.show_toast = false;
    Filter quiet = filter("thunderbird");
    quiet.save_history = false;
    Filter later = filter("mail");
    later.show_toast = false;
    const Verdict verdict = resolve({off, quiet, later}, mail);
    CHECK(verdict.matched);
    CHECK(verdict.show_toast);
    CHECK_FALSE(verdict.save_history);
  }

  SECTION("content patterns search the summary or the body") {
    CHECK(resolve({filter("", "lunch")}, mail).matched);
    CHECK(resolve({filter("", "^see")}, mail).matched);
    CHECK_FALSE(resolve({filter("", "dinner")}, mail).matched);
    CHECK_FALSE(resolve({filter("thunderbird", "dinner")}, mail).matched); // Both must hold.
  }

  SECTION("an invalid pattern never matches, and an empty filter neither") {
    const Filter broken = filter("", "([");
    CHECK(broken.pattern_invalid);
    CHECK_FALSE(resolve({broken}, mail).matched);
    CHECK_FALSE(resolve({filter("")}, mail).matched);
  }

  SECTION("no filter allows everything") {
    const Verdict verdict = resolve({}, mail);
    CHECK_FALSE(verdict.matched);
    CHECK(verdict.show_toast);
    CHECK(verdict.save_history);
  }

  SECTION("urgency lists: all three, or none, allow everything") {
    CHECK(parse_urgencies({"low", "Normal", "CRITICAL"}).empty());
    CHECK(parse_urgencies({"critical", "bogus"}) == std::set<Urgency>{Urgency::Critical});
  }
}

TEST_CASE("filters are read from the config in their order", "[notifications][filters]") {
  const auto loaded = shelly::config::load_text(R"toml(
[notification]
filter_order = ["zeta", "alpha"]

[notification.filter.alpha]
match = "  Spotify "
show_toast = false

[notification.filter.zeta]
match_content = "build (passed|failed)"
allowed_urgencies = ["critical", "normal"]
override_duration = 2000

[notification.filter.middle]
match = "steam"
)toml");
  REQUIRE(loaded.problems.empty());
  const std::vector<Filter> filters = filters_from_config(
      loaded.snapshot.members("notification.filter"), loaded.snapshot.get_list("notification.filter_order")
  );
  REQUIRE(filters.size() == 3);
  CHECK(filters[0].name == "zeta");
  CHECK(filters[1].name == "alpha");
  CHECK(filters[2].name == "middle");
  CHECK(filters[1].match == "spotify");
  CHECK_FALSE(filters[1].show_toast);
  CHECK(filters[0].override_duration_ms == 2000);
  CHECK(filters[0].allowed_urgencies == std::set<Urgency>{Urgency::Normal, Urgency::Critical});
  CHECK(resolve(filters, FilterFields{"CI", "", "", "Build failed", ""}).matched);
}

TEST_CASE("the manager adds, replaces and closes", "[notifications][manager]") {
  FakeClock clock;
  Manager manager{clock.clocks()};
  Recorder recorder{manager};

  SECTION("ids count up, and a replacement keeps its id") {
    const std::uint32_t first = manager.add(request("app", "one"));
    CHECK(first == 1);
    Request update = request("app", "two");
    update.replaces_id = first;
    CHECK(manager.add(update) == first);
    REQUIRE(manager.live().size() == 1);
    CHECK(manager.live().front().summary == "two");
    CHECK(recorder.events.back() == std::pair{first, Event::Updated});
  }

  SECTION("a replacement of a closed notification is a new one") {
    const std::uint32_t first = manager.add(request("app", "one"));
    manager.close(first, CloseReason::Dismissed);
    Request again = request("app", "two");
    again.replaces_id = first;
    CHECK(manager.add(again) != first);
  }

  SECTION("an unchanged replacement says nothing to toasts") {
    const std::uint32_t id = manager.add(request("app", "same"));
    const std::size_t before = recorder.events.size();
    Request same = request("app", "same");
    same.replaces_id = id;
    manager.add(same);
    CHECK(recorder.events.size() == before);
  }

  SECTION("an identical notification within a second is a duplicate") {
    const std::uint32_t id = manager.add(request("app", "ping"));
    clock.steady += 500;
    CHECK(manager.add(request("app", "ping")) == id);
    clock.steady += 600;
    CHECK(manager.add(request("app", "ping")) != id);
  }

  SECTION("closing sends the reason; closing twice fails") {
    const std::uint32_t id = manager.add(request("app", "x"));
    CHECK(manager.close(id, CloseReason::ClosedByCall));
    CHECK(recorder.closed.back() == std::pair{id, CloseReason::ClosedByCall});
    CHECK_FALSE(manager.close(id, CloseReason::ClosedByCall));
  }
}

TEST_CASE("timeouts expire, pause and resume", "[notifications][manager]") {
  FakeClock clock;
  Manager manager{clock.clocks()};
  Recorder recorder{manager};

  Request timed = request("app", "timed");
  timed.timeout_ms = 2000;
  const std::uint32_t id = manager.add(timed);
  Request stays = request("app", "stays");
  stays.timeout_ms = 0;
  const std::uint32_t persistent = manager.add(stays);

  CHECK(manager.next_expiry_in_ms() == 2000);
  clock.steady += 1500;
  manager.pause_expiry(id); // Hovered.
  CHECK_FALSE(manager.next_expiry_in_ms().has_value());
  clock.steady += 10'000;
  manager.process_expired();
  CHECK(manager.find(id) != nullptr);
  manager.resume_expiry(id, 500);
  clock.steady += 500;
  manager.process_expired();
  CHECK(manager.find(id) == nullptr);
  CHECK(recorder.closed.back() == std::pair{id, CloseReason::Expired});
  CHECK(manager.find(persistent) != nullptr);

  SECTION("a resume without a remainder restarts the full timeout") {
    Request again = request("app", "again");
    again.timeout_ms = 3000;
    const std::uint32_t other = manager.add(again);
    manager.pause_expiry(other);
    manager.resume_expiry(other);
    CHECK(manager.next_expiry_in_ms() == 3000);
  }
}

TEST_CASE("an expired notification with actions holds its close back", "[notifications][manager]") {
  FakeClock clock;
  Manager manager{clock.clocks()};
  Recorder recorder{manager};

  Request ask = request("app", "question");
  ask.actions = {"yes", "Yes", "no", "No"};
  ask.timeout_ms = 1000;
  const std::uint32_t id = manager.add(ask);
  clock.steady += 1000;
  manager.process_expired();
  CHECK(recorder.closed.empty());
  CHECK(manager.has_pending_close(id));

  SECTION("an action from history still works, then the close goes out as dismissed") {
    CHECK(manager.invoke_action(id, "yes"));
    CHECK(recorder.actions.back() == std::pair<std::uint32_t, std::string>{id, "yes"});
    CHECK(recorder.closed.back() == std::pair{id, CloseReason::Dismissed});
    REQUIRE(manager.find_history(id) != nullptr);
    CHECK(manager.find_history(id)->notification.actions.empty());
    CHECK_FALSE(manager.invoke_action(id, "no"));
  }

  SECTION("removing the entry sends the close") {
    manager.remove_history(id);
    CHECK(recorder.closed.back() == std::pair{id, CloseReason::Expired});
  }

  SECTION("shutting down sends it as expired") {
    manager.flush_pending_closes();
    CHECK(recorder.closed.back() == std::pair{id, CloseReason::Expired});
  }
}

TEST_CASE("actions are invoked only when the notification has them", "[notifications][manager]") {
  FakeClock clock;
  Manager manager{clock.clocks()};
  Recorder recorder{manager};
  Request ask = request("app", "q");
  ask.actions = {"default", "Open", "inline-reply", "Reply"};
  const std::uint32_t id = manager.add(ask);
  CHECK_FALSE(manager.invoke_action(id, "missing"));
  CHECK_FALSE(manager.invoke_action(id, "inline-reply")); // Replies go through reply().
  std::string replied;
  manager.signal_reply().connect([&replied](std::uint32_t, const std::string& text, const std::string&) {
    replied = text;
  });
  CHECK_FALSE(manager.reply(id, "   "));
  CHECK(manager.reply(id, "on my way"));
  CHECK(replied == "on my way");
  CHECK(manager.find(id) == nullptr);
  CHECK(recorder.closed.back() == std::pair{id, CloseReason::Dismissed});
}

TEST_CASE("history keeps what the reference keeps", "[notifications][history]") {
  FakeClock clock;
  Manager manager{clock.clocks()};

  SECTION("low urgency, transient and internal notifications stay out") {
    Request low = request("app", "low");
    low.urgency = Urgency::Low;
    manager.add(low);
    Request passing = request("app", "transient");
    passing.transient = true;
    manager.add(passing);
    Request own = request("Shelly", "config");
    own.origin = Origin::Internal;
    manager.add(own);
    CHECK(manager.history().empty());
    manager.add(request("app", "normal"));
    CHECK(manager.history().size() == 1);
  }

  SECTION("unread until seen; a sender's withdrawal counts as seen") {
    const std::uint32_t a = manager.add(request("a", "1"));
    manager.add(request("b", "2"));
    CHECK(manager.unread_count() == 2);
    manager.close(a, CloseReason::ClosedByCall);
    CHECK(manager.unread_count() == 1);
    manager.mark_all_seen();
    CHECK_FALSE(manager.has_unread());
  }

  SECTION("new entries arrive seen while the history is shown") {
    manager.set_history_shown(true);
    manager.add(request("a", "1"));
    CHECK_FALSE(manager.has_unread());
  }

  SECTION("dismissed entries leave history when keep_dismissed_in_history is off") {
    manager.set_keep_dismissed(false);
    const std::uint32_t dismissed = manager.add(request("a", "dismiss me"));
    const std::uint32_t expired = manager.add(request("b", "let me expire"));
    manager.close(dismissed, CloseReason::Dismissed);
    manager.close(expired, CloseReason::Expired);
    CHECK(manager.find_history(dismissed) == nullptr);
    REQUIRE(manager.find_history(expired) != nullptr);
    CHECK_FALSE(manager.find_history(expired)->active);
  }

  SECTION("at most a hundred entries, the oldest go first") {
    for (int i = 0; i < 105; ++i) {
      manager.add(request("app", "n" + std::to_string(i)));
    }
    CHECK(manager.history().size() == kMaxHistory);
    CHECK(manager.history().front().notification.summary == "n5");
  }

  SECTION("retention removes old closed entries only") {
    const std::uint32_t old = manager.add(request("a", "old"));
    manager.close(old, CloseReason::Dismissed);
    const std::uint32_t live = manager.add(request("b", "live"));
    clock.wall += 3 * 3600 * 1000;
    manager.set_retention_hours(2);
    CHECK(manager.find_history(old) == nullptr);
    CHECK(manager.find_history(live) != nullptr);
  }

  SECTION("a replacement moves to the newest place and keeps its seen state") {
    const std::uint32_t a = manager.add(request("a", "1"));
    manager.add(request("b", "2"));
    manager.mark_all_seen();
    Request update = request("a", "1 again");
    update.replaces_id = a;
    manager.add(update);
    CHECK(manager.history().back().notification.id == a);
    CHECK_FALSE(manager.has_unread());
  }
}

TEST_CASE("filters decide toast, history and duration", "[notifications][filters][manager]") {
  FakeClock clock;
  Manager manager{clock.clocks()};
  Recorder recorder{manager};

  SECTION("no toast and no history suppresses, but the id still closes") {
    Filter mute = filter("spam");
    mute.show_toast = false;
    mute.save_history = false;
    manager.set_filters({mute});
    const std::uint32_t id = manager.add(request("spam", "buy now"));
    CHECK(id != 0);
    CHECK(manager.live().empty());
    CHECK(manager.history().empty());
    CHECK(recorder.events.empty());
    CHECK(manager.close(id, CloseReason::ClosedByCall));
  }

  SECTION("an urgency the filter does not allow suppresses everything") {
    Filter only_critical = filter("monitor");
    only_critical.allowed_urgencies = {Urgency::Critical};
    manager.set_filters({only_critical});
    manager.add(request("monitor", "fine"));
    CHECK(manager.live().empty());
    Request alarm = request("monitor", "down");
    alarm.urgency = Urgency::Critical;
    manager.add(alarm);
    CHECK(manager.live().size() == 1);
  }

  SECTION("toast without history, and the reverse") {
    Filter quiet = filter("chat");
    quiet.show_toast = false;
    manager.set_filters({quiet});
    manager.add(request("chat", "hi"));
    CHECK(recorder.events.empty());
    CHECK(manager.history().size() == 1);
  }

  SECTION("override_duration and allow_permanent change the timeout") {
    Filter fast = filter("build");
    fast.override_duration_ms = 1500;
    Filter never_stay = filter("nag");
    never_stay.allow_permanent = false;
    manager.set_filters({fast, never_stay});
    Request build = request("build", "done");
    build.timeout_ms = 0;
    manager.add(build);
    Request nag = request("nag", "update me");
    nag.timeout_ms = 0;
    manager.add(nag);
    CHECK(manager.live()[0].timeout_ms == 1500);
    CHECK(manager.live()[1].timeout_ms == kDefaultTimeoutMs);
  }

  SECTION("bypass_dnd marks the notification") {
    Filter urgent = filter("pager");
    urgent.bypass_dnd = true;
    manager.set_filters({urgent});
    manager.add(request("pager", "wake up"));
    manager.add(request("other", "sleep"));
    CHECK(manager.live()[0].dnd == DndPolicy::Bypass);
    CHECK(manager.live()[1].dnd == DndPolicy::Respect);
  }
}

TEST_CASE("Do Not Disturb is a flag the widget hears about", "[notifications][manager]") {
  FakeClock clock;
  Manager manager{clock.clocks()};
  int changes = 0;
  manager.signal_state().connect([&changes] { ++changes; });
  manager.set_dnd(true);
  manager.set_dnd(true);
  CHECK(manager.dnd());
  CHECK(changes == 1);
}

TEST_CASE("the history file round-trips and merges", "[notifications][history]") {
  FakeClock clock;
  Manager manager{clock.clocks()};
  Request ask = request("Mail", "Hello", "Body\nline");
  ask.actions = {"open", "Open"};
  ask.icon = "mail-unread";
  ask.category = "email";
  Image picture;
  picture.width = 2;
  picture.height = 1;
  picture.row_stride = 8;
  picture.data.assign(8, 255);
  picture.file = "i_abc.rgba";
  ask.image = picture;
  manager.add(ask);
  manager.add(request("Chat", "Hi"));
  manager.mark_all_seen();

  HistoryFile file{manager.history(), manager.next_id(), manager.serial()};
  const std::optional<HistoryFile> back = history_from_json(history_to_json(file));
  REQUIRE(back.has_value());
  REQUIRE(back->entries.size() == 2);
  const Notification& mail = back->entries.front().notification;
  CHECK(mail.summary == "Hello");
  CHECK(mail.body == "Body\nline");
  CHECK(mail.actions == std::vector<std::string>{"open", "Open"});
  CHECK(mail.icon == "mail-unread");
  CHECK(mail.category == "email");
  REQUIRE(mail.image.has_value());
  CHECK(mail.image->file == "i_abc.rgba");
  CHECK(mail.image->width == 2);
  CHECK(mail.image->data.empty()); // Pixels live in their own file.
  CHECK(back->next_id == 3);

  CHECK_FALSE(history_from_json("not json").has_value());
  CHECK_FALSE(history_from_json(R"({"version": 9, "entries": []})").has_value());

  SECTION("loading after something arrived keeps ids apart and marks nothing active") {
    Manager fresh{clock.clocks()};
    fresh.add(request("New", "since start"));
    fresh.load_history(back->entries, back->next_id, back->serial);
    REQUIRE(fresh.history().size() == 3);
    CHECK(fresh.history().back().notification.summary == "since start");
    std::set<std::uint32_t> ids;
    for (const HistoryEntry& entry : fresh.history()) {
      ids.insert(entry.notification.id);
    }
    CHECK(ids.size() == 3);
    CHECK_FALSE(fresh.history().front().active);
  }
}

TEST_CASE("filter tables are config members", "[notifications][config]") {
  using namespace shelly::config;

  SECTION("bad names, unknown fields and wrong types are reported") {
    const LoadResult loaded = load_text(R"(
[notification.filter."has space"]
match = "x"

[notification.filter.ok]
match = "x"
colour = "red"
show_toast = "no"
)");
    CHECK(loaded.problems.size() == 3);
    REQUIRE(loaded.snapshot.members("notification.filter").size() == 1);
    const Member& ok = loaded.snapshot.members("notification.filter").front();
    CHECK(ok.get_bool("show_toast")); // The default stands.
    CHECK_FALSE(ok.is_set("override_duration"));
  }

  SECTION("members are written, changed and removed as tables") {
    TempDir dir;
    const auto file = dir.path() / "config.toml";
    write_file(file, "[notification]\nwidth = 400\n");
    const Change add[] = {
        {"notification.filter.mail.match", Value{std::string{"thunderbird"}}},
        {"notification.filter.mail.show_toast", Value{false}},
        {"notification.filter_order", Value{StringList{"mail"}}},
    };
    REQUIRE(write_changes(file, add).ok);
    LoadResult loaded = load_file(file);
    CHECK(loaded.problems.empty());
    REQUIRE(loaded.snapshot.members("notification.filter").size() == 1);
    CHECK_FALSE(loaded.snapshot.members("notification.filter").front().get_bool("show_toast"));
    CHECK(loaded.snapshot.get_int("notification.width") == 400);

    const Change bad[] = {{"notification.filter.mail.show_toast", Value{std::string{"no"}}}};
    CHECK_FALSE(write_changes(file, bad).ok);
    const Change unnamed[] = {{"notification.filter.bad name.match", Value{std::string{"x"}}}};
    CHECK_FALSE(write_changes(file, unnamed).ok);

    const Change remove[] = {{"notification.filter.mail", std::nullopt}};
    REQUIRE(write_changes(file, remove).ok);
    loaded = load_file(file);
    CHECK(loaded.snapshot.members("notification.filter").empty());
    CHECK(read_file(file).find("[notification.filter") == std::string::npos);
  }

  SECTION("a changed member is reported by its family's key") {
    Snapshot before;
    Snapshot after;
    const std::optional<MemberKey> key = Schema::instance().find_member("notification.filter.x.match");
    REQUIRE(key.has_value());
    after.set_member_field(*key, std::string{"x"});
    CHECK(before.changed_keys(after) == std::vector<std::string>{"notification.filter"});
  }
}
