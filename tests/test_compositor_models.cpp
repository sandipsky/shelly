#include "compositor/hyprland/hyprland_model.hpp"
#include "compositor/mango/mango_model.hpp"
#include "compositor/niri/niri_model.hpp"

#include <catch2/catch_test_macros.hpp>
#include <string>
#include <vector>

// The compositor protocols, from the shapes in docs/parity/compositor-*.md. These run
// without any compositor: what the parity files say niri, Hyprland and Mango send is fed
// in as text.

using namespace shelly::compositor;

namespace {

  std::vector<std::string> ids(const std::vector<Workspace>& workspaces) {
    std::vector<std::string> out;
    for (const Workspace& workspace : workspaces) {
      out.push_back(workspace.id);
    }
    return out;
  }

  // A copy, not a reference: the tests call it on temporaries.
  Workspace find(const std::vector<Workspace>& workspaces, const std::string& id) {
    for (const Workspace& workspace : workspaces) {
      if (workspace.id == id) {
        return workspace;
      }
    }
    FAIL("no workspace " << id);
    return {};
  }

} // namespace

// ---- Hyprland ------------------------------------------------------------------------------

TEST_CASE("Hyprland: event lines and their fields", "[hyprland]") {
  const auto event = hyprland::parse_event("openwindow>>80a6f50,2,kitty,a, b, c");
  REQUIRE(event);
  CHECK(event->name == "openwindow");
  // The last field keeps its commas: it is the title.
  CHECK(hyprland::split_arguments(event->data, 4) == std::vector<std::string>{"80a6f50", "2", "kitty", "a, b, c"});
  CHECK(hyprland::split_arguments("only", 3) == std::vector<std::string>{"only", "", ""});
  CHECK_FALSE(hyprland::parse_event("no separator"));

  CHECK(hyprland::normalize_address("0x80A6F50") == "80a6f50");
  CHECK(hyprland::normalize_address("0080a6f50") == "80a6f50");
  CHECK_FALSE(hyprland::normalize_address("0xnothex"));

  CHECK(hyprland::event_changes_model("workspacev2"));
  CHECK(hyprland::event_changes_model("monitoraddedv2"));
  CHECK_FALSE(hyprland::event_changes_model("workspace")); // v1 names are not handled.
  CHECK_FALSE(hyprland::event_changes_model("activewindowv2"));
}

TEST_CASE("Hyprland: the two dispatcher syntaxes", "[hyprland]") {
  CHECK(hyprland::config_is_lua(R"({"configProvider":"lua"})"));
  CHECK_FALSE(hyprland::config_is_lua(R"({"configProvider":"hyprlang"})"));
  CHECK_FALSE(hyprland::config_is_lua("not json"));
  CHECK(hyprland::dispatch_workspace("7", false) == "dispatch workspace 7");
  CHECK(hyprland::dispatch_workspace("name:web", true) == R"(dispatch hl.dsp.focus({workspace = "name:web"}))");
  // PWR-11, as the reference sends them.
  CHECK(hyprland::dispatch_dpms(false, false) == "dispatch dpms off");
  CHECK(hyprland::dispatch_dpms(true, false) == "dispatch dpms on");
  CHECK(hyprland::dispatch_dpms(false, true) == R"(dispatch hl.dsp.dpms({ action = "disable"}))");
  CHECK(hyprland::dispatch_dpms(true, true) == R"(dispatch hl.dsp.dpms({ action = "enable"}))");
}

TEST_CASE("Hyprland: the legacy schema", "[hyprland]") {
  hyprland::Model model;
  REQUIRE(model.apply_workspaces(R"([{"id": -1338, "name": "Grave", "monitor": "DP-1"},
                                      {"id": 8, "name": "8", "monitor": "DP-1"},
                                      {"id": 2, "name": "2", "monitor": "HDMI-A-1"},
                                      {"id": -99, "name": "special:scratch", "monitor": "DP-1"}])"));
  CHECK(model.schema() == hyprland::Schema::LegacyId);
  REQUIRE(model.apply_monitors(R"([{"name":"DP-1","focused":true,"activeWorkspace":{"id":8,"name":"8"}},
                                    {"name":"HDMI-A-1","focused":false,"activeWorkspace":{"id":2,"name":"2"}}])"));
  REQUIRE(model.apply_clients(R"([{"address":"0xabc","workspace":{"id":8,"name":"8"},"class":"kitty","title":"t"}])"));

  const std::vector<Workspace> list = model.workspaces();
  // Scratchpads are left out; legacy ids sort ascending, so the named one comes first.
  CHECK(ids(list) == std::vector<std::string>{"-1338", "2", "8"});
  const Workspace eight = find(list, "8");
  CHECK(eight.active);
  CHECK(eight.focused);
  CHECK(eight.occupied);
  CHECK(eight.number == 8);
  // Active per monitor: the other monitor's workspace is active, but not focused.
  CHECK(find(list, "2").active);
  CHECK_FALSE(find(list, "2").focused);
  // A legacy named workspace is switched to by name, never by its negative id.
  CHECK(model.selector_for("-1338") == "name:Grave");
  CHECK(find(list, "-1338").name == "Grave");
}

TEST_CASE("Hyprland: the newer schemas", "[hyprland]") {
  hyprland::Model typed;
  REQUIRE(typed.apply_workspaces(
      R"([{"address":"8","type":"named","name":"Named Eight","monitor":"DP-1"},
                                      {"address":"8","type":"numbered","name":"8","monitor":"DP-1"},
                                      {"address":"special:scratch","type":"special","name":"Scratch","monitor":"DP-1"}])"
  ));
  CHECK(typed.schema() == hyprland::Schema::TypedIdentity);
  // "8" and "name:8" are different workspaces.
  CHECK(ids(typed.workspaces()) == std::vector<std::string>{"name:8", "8"});

  hyprland::Model normal;
  REQUIRE(normal.apply_workspaces(R"([{"address":"web","type":"normal","name":"web","monitor":"DP-1"},
                                       {"address":"3","id":3,"type":"normal","name":"3","monitor":"DP-1"}])"));
  CHECK(normal.schema() == hyprland::Schema::NormalIdentity);
  CHECK(ids(normal.workspaces()) == std::vector<std::string>{"name:web", "3"});
  CHECK(normal.selector_for("name:web") == "name:web");
}

TEST_CASE("Hyprland: replies that cannot be trusted are rejected", "[hyprland]") {
  hyprland::Model model;
  REQUIRE(model.apply_workspaces(R"([{"id": 1, "name": "1", "monitor": "DP-1"}])"));
  // A different schema on the same connection.
  CHECK_FALSE(model.apply_workspaces(R"([{"address":"1","type":"numbered","name":"1","monitor":"DP-1"}])"));
  // Not JSON, not an array, a malformed entry.
  CHECK_FALSE(model.apply_workspaces("garbage"));
  CHECK_FALSE(model.apply_workspaces(R"({"id":1})"));
  CHECK_FALSE(model.apply_workspaces(R"([{"id":"one"}])"));
  // The last good list stays.
  CHECK(ids(model.workspaces()) == std::vector<std::string>{"1"});

  // An array of special workspaces alone reads under two schemas: ambiguous.
  hyprland::Model fresh;
  CHECK_FALSE(fresh.apply_workspaces(R"([{"address":"special:a","type":"special","name":"a","monitor":"DP-1"}])"));
  CHECK_FALSE(fresh.apply_workspaces("[]")); // Nothing to learn the schema from.

  // A reset forgets the schema: after a reconnect, Hyprland may have been upgraded.
  model.reset();
  CHECK(model.apply_workspaces(R"([{"address":"1","type":"numbered","name":"1","monitor":"DP-1"}])"));
}

TEST_CASE("Hyprland: persistent workspaces and default names", "[hyprland]") {
  hyprland::Model model;
  REQUIRE(model.apply_workspaces(R"([{"id": 1, "name": "1", "monitor": "DP-1"}])"));
  model.apply_rules(R"([{"workspaceString":"1","defaultName":"Code","persistent":true,"monitor":"DP-1"},
                        {"workspaceString":"4","persistent":true,"monitor":"DP-1"},
                        {"workspaceString":"name:chat","persistent":true,"monitor":"DP-1"},
                        {"workspaceString":"r[1-5]","persistent":true,"monitor":"DP-1"},
                        {"workspaceString":"6","persistent":true},
                        {"workspaceString":"7","persistent":true,"monitor":"DP-1","enabled":false}])");
  const std::vector<Workspace> list = model.workspaces();
  // Listed before they exist; selectors and monitor-less rules are skipped.
  CHECK(ids(list) == std::vector<std::string>{"name:chat", "1", "4"});
  CHECK(find(list, "1").name == "Code"); // The default name stands in for the bare number.
  CHECK_FALSE(find(list, "4").occupied);
  CHECK(model.selector_for("4") == "4");
  CHECK(model.selector_for("name:chat") == "name:chat");
}

TEST_CASE("Hyprland: urgency comes and goes with the workspace", "[hyprland]") {
  hyprland::Model model;
  REQUIRE(model.apply_workspaces(R"([{"id":1,"name":"1","monitor":"DP-1"},{"id":2,"name":"2","monitor":"DP-1"}])"));
  REQUIRE(model.apply_monitors(R"([{"name":"DP-1","focused":true,"activeWorkspace":{"id":1,"name":"1"}}])"));
  REQUIRE(model.apply_clients(R"([{"address":"0xa","workspace":{"id":1,"name":"1"}},
                                   {"address":"0xb","workspace":{"id":2,"name":"2"}}])"));

  model.mark_urgent("0xb");
  CHECK(find(model.workspaces(), "2").urgent);
  // A refresh whose window list says nothing about urgency keeps it.
  REQUIRE(model.apply_clients(R"([{"address":"0xa","workspace":{"id":1,"name":"1"}},
                                   {"address":"0xb","workspace":{"id":2,"name":"2"}}])"));
  CHECK(find(model.workspaces(), "2").urgent);
  // Switching to the workspace clears it.
  REQUIRE(model.apply_monitors(R"([{"name":"DP-1","focused":true,"activeWorkspace":{"id":2,"name":"2"}}])"));
  CHECK_FALSE(find(model.workspaces(), "2").urgent);

  // A window that turns urgent before the shell has seen it, on the workspace in view.
  model.mark_urgent("0xc");
  REQUIRE(model.apply_clients(R"([{"address":"0xc","workspace":{"id":2,"name":"2"}}])"));
  CHECK(find(model.workspaces(), "2").urgent);
  // It stays urgent until that workspace is switched to again, as in the reference.
  REQUIRE(model.apply_monitors(R"([{"name":"DP-1","focused":true,"activeWorkspace":{"id":2,"name":"2"}}])"));
  CHECK(find(model.workspaces(), "2").urgent);
}

// ---- niri ----------------------------------------------------------------------------------

TEST_CASE("niri: the event stream", "[niri]") {
  niri::Model model;
  CHECK(model.apply(R"({"Ok":"Handled"})") == niri::Model::Result::Unchanged); // The handshake.
  CHECK_FALSE(model.has_workspaces());

  REQUIRE(
      model.apply(R"({"WorkspacesChanged":{"workspaces":[
      {"id":5,"idx":2,"name":null,"output":"DP-1","is_urgent":false,"is_active":false,"is_focused":false},
      {"id":1,"idx":1,"name":"development","output":"DP-1","is_urgent":false,"is_active":true,"is_focused":true},
      {"id":9,"idx":1,"name":null,"output":"HDMI-A-1","is_urgent":true,"is_active":true,"is_focused":false}]}})")
      == niri::Model::Result::Changed
  );
  CHECK(model.has_workspaces());
  REQUIRE(
      model.apply(R"({"WindowsChanged":{"windows":[
      {"id":41,"title":"a\nb","app_id":"foot","workspace_id":1,"is_focused":true},
      {"id":42,"title":"x","app_id":"","class":"Legacy","workspace_id":9,"is_focused":false}]}})")
      == niri::Model::Result::Changed
  );

  std::vector<Workspace> list = model.workspaces();
  CHECK(ids(list) == std::vector<std::string>{"1", "5", "9"}); // By output, then index.
  CHECK(find(list, "1").number == 1);
  CHECK(find(list, "1").active);
  CHECK(find(list, "1").occupied);
  CHECK_FALSE(find(list, "5").occupied);
  CHECK(find(list, "9").urgent);
  REQUIRE(model.active_window());
  CHECK(model.active_window()->title == "a b");
  CHECK(model.active_window()->output == "DP-1");

  // Switching on one output leaves the other output's active workspace alone.
  model.apply(R"({"WorkspaceActivated":{"id":5,"focused":true}})");
  list = model.workspaces();
  CHECK(find(list, "5").active);
  CHECK(find(list, "5").focused);
  CHECK_FALSE(find(list, "1").active);
  CHECK(find(list, "9").active);

  // A window being dragged reports no workspace: it stays where it was.
  model.apply(R"({"WindowOpenedOrChanged":{"window":{"id":41,"workspace_id":null,"title":"a","app_id":"foot"}}})");
  CHECK(find(model.workspaces(), "1").occupied);
  model.apply(R"({"WindowClosed":{"id":41}})");
  CHECK_FALSE(find(model.workspaces(), "1").occupied);
  CHECK_FALSE(model.active_window());

  model.apply(R"({"WindowFocusChanged":{"id":42}})");
  REQUIRE(model.active_window());
  CHECK(model.active_window()->app_id == "Legacy"); // `class` when `app_id` is empty.
  model.apply(R"({"WindowFocusChanged":{"id":null}})");
  CHECK_FALSE(model.active_window());

  CHECK_FALSE(model.overview_open());
  model.apply(R"({"OverviewOpenedOrClosed":{"is_open":true}})");
  CHECK(model.overview_open() == true);

  CHECK(model.apply(R"({"Err":"no"})") == niri::Model::Result::Error);
  CHECK(model.apply("not json") == niri::Model::Result::Unchanged);
  CHECK(model.apply(R"({"Two":1,"Keys":2})") == niri::Model::Result::Unchanged);
}

TEST_CASE("niri: requests", "[niri]") {
  CHECK(niri::kEventStreamRequest == "\"EventStream\"\n");
  CHECK(niri::focus_workspace_request(8) == "{\"Action\":{\"FocusWorkspace\":{\"reference\":{\"Id\":8}}}}\n");
  CHECK(niri::close_window_request() == "{\"Action\":{\"CloseWindow\":{\"id\":null}}}\n");
  CHECK(
      niri::power_monitors_request(false)
      == R"({"Action":{"PowerOffMonitors":{}}})"
         "\n"
  ); // PWR-11
  CHECK(
      niri::power_monitors_request(true)
      == R"({"Action":{"PowerOnMonitors":{}}})"
         "\n"
  );
  CHECK(niri::reply_is_ok(R"({"Ok":"Handled"})"));
  CHECK_FALSE(niri::reply_is_ok(R"({"Err":"nope"})"));
}

// ---- Mango ---------------------------------------------------------------------------------

TEST_CASE("Mango: tags become workspaces", "[mango]") {
  mango::Model model;
  CHECK_FALSE(model.apply_monitors(R"({"ok":true})")); // Not a monitor table.
  REQUIRE(model.apply_monitors(R"({"monitors":[
      {"name":"eDP-1","active":true,"active_client":{"id":375,"title":"t","appid":"foot"},
       "tags":[{"index":1,"is_active":true,"is_urgent":false,"client_count":2},
               {"index":2,"is_active":false,"is_urgent":true,"client_count":0},
               {"index":3,"is_active":false,"is_urgent":false,"client_count":0}],
       "active_tags":[1,3]},
      {"name":"HDMI-A-1","active":false,
       "tags":[{"index":1,"is_active":true,"is_urgent":false,"client_count":0}]}]})"));

  const std::vector<Workspace> list = model.workspaces();
  // Every monitor has its own tag 1.
  CHECK(ids(list) == std::vector<std::string>{"eDP-1:1", "eDP-1:2", "eDP-1:3", "HDMI-A-1:1"});
  CHECK(find(list, "eDP-1:1").occupied);
  CHECK(find(list, "eDP-1:2").urgent);
  // active_tags decides what is in view: two tags at once.
  CHECK(find(list, "eDP-1:3").active);
  CHECK(find(list, "eDP-1:3").focused);
  CHECK(find(list, "HDMI-A-1:1").active);
  CHECK_FALSE(find(list, "HDMI-A-1:1").focused);

  REQUIRE(model.active_window());
  CHECK(model.active_window()->app_id == "foot");
  CHECK(model.active_window()->output == "eDP-1");
}

TEST_CASE("Mango: the overview shows every tag", "[mango]") {
  mango::Model model;
  REQUIRE(model.apply_monitors(R"({"monitors":[{"name":"eDP-1","active":true,
      "active_client":{"id":"7","title":"t","appid":"foot"},
      "tags":[{"index":1,"is_active":true,"client_count":1},{"index":2,"is_active":true,"client_count":1},
              {"index":3,"is_active":true,"client_count":0}]}]})"));
  // Without the client list, only the first tag counts as in view.
  std::vector<Workspace> list = model.workspaces();
  CHECK(find(list, "eDP-1:1").active);
  CHECK_FALSE(find(list, "eDP-1:2").active);

  // With it, the focused client's tags do.
  REQUIRE(model.apply_clients(R"({"clients":[{"id":7,"monitor":"eDP-1","tags":[2],"is_focused":true}]})"));
  list = model.workspaces();
  CHECK_FALSE(find(list, "eDP-1:1").active);
  CHECK(find(list, "eDP-1:2").active);
}

TEST_CASE("Mango: requests", "[mango]") {
  CHECK(mango::view_tag_request(3, "eDP-1") == "dispatch viewcrossmon,3,eDP-1\n");
  CHECK(mango::view_tag_request(3, "") == "dispatch view,3\n");
  CHECK(mango::monitor_power_request(false, "eDP-1") == "dispatch sleep_monitor,eDP-1\n"); // PWR-11
  CHECK(mango::monitor_power_request(true, "DP-2") == "dispatch wakeup_monitor,DP-2\n");
  CHECK(mango::reply_is_success(R"({"success":true})"));
  CHECK_FALSE(mango::reply_is_success(R"({"success":false})"));
}
