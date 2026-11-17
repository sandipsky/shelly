#include "compositor/generic/generic_backend.hpp"
#include "compositor/hyprland/hyprland_backend.hpp"
#include "compositor/mango/mango_backend.hpp"
#include "compositor/niri/niri_backend.hpp"
#include "fake_socket_server.hpp"
#include "support.hpp"

#include <algorithm>
#include <catch2/catch_test_macros.hpp>
#include <giomm/init.h>
#include <mutex>
#include <string>

// The three IPC backends against fake compositors on real Unix sockets: framing, the
// asynchronous requests, the event streams and reconnecting (ARCH-11, ARCH-13, NFR-01).
// The fakes answer the way docs/parity/compositor-*.md says the compositors do.

using namespace shelly::compositor;
using shelly::test::FakeSocketServer;
using shelly::test::spin_until;
using shelly::test::TempDir;

namespace {

  struct GioReady {
    GioReady() { Gio::init(); }
  };
  const GioReady gio_ready;

  // A reply the test can change while the server thread reads it.
  class Shared {
  public:
    explicit Shared(std::string value) : value_(std::move(value)) {}
    void set(std::string value) {
      const std::lock_guard lock{mutex_};
      value_ = std::move(value);
    }
    [[nodiscard]] std::string get() const {
      const std::lock_guard lock{mutex_};
      return value_;
    }

  private:
    mutable std::mutex mutex_;
    std::string value_;
  };

  bool has(const std::vector<Workspace>& workspaces, const std::string& id) {
    return std::ranges::any_of(workspaces, [&id](const Workspace& workspace) { return workspace.id == id; });
  }

  const Workspace* find(const std::vector<Workspace>& workspaces, const std::string& id) {
    for (const Workspace& workspace : workspaces) {
      if (workspace.id == id) {
        return &workspace;
      }
    }
    return nullptr;
  }

} // namespace

TEST_CASE("niri over its socket", "[niri][ipc]") {
  const TempDir dir;
  const auto path = dir.path() / "niri.sock";
  FakeSocketServer niri{path, FakeSocketServer::RequestEnd::Newline, [](const std::string& request) {
                          if (request == "\"EventStream\"") {
                            return FakeSocketServer::Answer{"{\"Ok\":\"Handled\"}\n", true};
                          }
                          return FakeSocketServer::Answer{"{\"Ok\":\"Handled\"}\n", false};
                        }};

  NiriBackend backend{path.string()};
  int changes = 0;
  backend.signal_workspaces_changed().connect([&changes] { ++changes; });
  REQUIRE(spin_until([&] { return niri.streams_opened() == 1 && backend.connected(); }));
  CHECK_FALSE(backend.capabilities().workspaces); // Nothing has arrived yet.

  niri.push(
      R"({"WorkspacesChanged":{"workspaces":[)"
      R"({"id":1,"idx":1,"name":null,"output":"DP-1","is_active":true,"is_focused":true,"is_urgent":false},)"
      R"({"id":2,"idx":2,"name":null,"output":"DP-1","is_active":false,"is_focused":false,"is_urgent":false}]}})"
  );
  niri.push(
      R"({"WindowsChanged":{"windows":[{"id":7,"title":"T","app_id":"foot","workspace_id":1,"is_focused":true}]}})"
  );
  REQUIRE(spin_until([&] { return backend.workspaces().size() == 2 && backend.active_window().has_value(); }));
  CHECK(backend.capabilities().workspaces);
  CHECK(changes >= 1);
  CHECK(backend.active_window()->app_id == "foot");

  backend.switch_to(*find(backend.workspaces(), "2"));
  REQUIRE(spin_until([&] { return niri.received(R"({"Action":{"FocusWorkspace":{"reference":{"Id":2}}}})"); }));
  backend.toggle_maximize();
  backend.close_active_window();
  REQUIRE(spin_until([&] {
    return niri.received(R"({"Action":{"MaximizeColumn":{}}})")
        && niri.received(R"({"Action":{"CloseWindow":{"id":null}}})");
  }));

  // A Fixed slot past the last workspace leads to niri's trailing empty one.
  backend.switch_to_number(5, "DP-1");
  REQUIRE(spin_until([&] {
    const auto requests = niri.requests();
    return std::ranges::count(requests, R"({"Action":{"FocusWorkspace":{"reference":{"Id":2}}}})") == 2;
  }));

  // ARCH-13: the compositor goes away and comes back; the stream is opened again.
  niri.drop_streams();
  REQUIRE(spin_until([&] { return !backend.connected(); }));
  CHECK(backend.workspaces().size() == 2); // The last picture is kept meanwhile.
  REQUIRE(spin_until([&] { return niri.streams_opened() == 2 && backend.connected(); }, 5000));
}

TEST_CASE("Hyprland over its two sockets", "[hyprland][ipc]") {
  const TempDir dir;
  const auto requests_path = dir.path() / ".socket.sock";
  const auto events_path = dir.path() / ".socket2.sock";

  Shared monitors{R"([{"name":"DP-1","focused":true,"activeWorkspace":{"id":1,"name":"1"}}])"};
  FakeSocketServer requests{
      requests_path, FakeSocketServer::RequestEnd::EndOfStream, [&monitors](const std::string& request) {
        FakeSocketServer::Answer answer;
        if (request == "j/status") {
          answer.reply = R"({"configProvider":"hyprlang"})";
        } else if (request == "j/workspaces") {
          answer.reply = R"([{"id":1,"name":"1","monitor":"DP-1"},{"id":2,"name":"2","monitor":"DP-1"}])";
        } else if (request == "j/workspacerules") {
          answer.reply = R"([{"workspaceString":"3","persistent":true,"monitor":"DP-1"}])";
        } else if (request == "j/monitors") {
          answer.reply = monitors.get();
        } else if (request == "j/clients") {
          answer.reply = R"([{"address":"0xb","workspace":{"id":2,"name":"2"},"class":"foot","title":"t"}])";
        } else {
          answer.reply = "ok";
        }
        return answer;
      }
  };
  FakeSocketServer events{events_path, FakeSocketServer::RequestEnd::None, [](const std::string&) {
                            return FakeSocketServer::Answer{"", true};
                          }};

  HyprlandBackend backend{{requests_path.string(), events_path.string()}, std::make_unique<GenericBackend>(nullptr)};
  REQUIRE(spin_until([&] { return backend.workspaces().size() == 3; }));
  const std::vector<Workspace>& list = backend.workspaces();
  CHECK(find(list, "1")->focused);
  CHECK(find(list, "2")->occupied);
  CHECK(has(list, "3")); // Persistent, before it exists.
  CHECK(backend.capabilities().global_workspace_numbers);

  // An urgent window, then a burst of events: answered by one refresh.
  events.push("urgent>>b");
  REQUIRE(spin_until([&] {
    return find(backend.workspaces(), "2") != nullptr && find(backend.workspaces(), "2")->urgent;
  }));

  monitors.set(R"([{"name":"DP-1","focused":true,"activeWorkspace":{"id":2,"name":"2"}}])");
  const auto before = requests.requests().size();
  events.push("workspacev2>>2,2");
  events.push("focusedmonv2>>DP-1,2");
  REQUIRE(spin_until([&] { return find(backend.workspaces(), "2")->focused; }));
  CHECK_FALSE(find(backend.workspaces(), "2")->urgent); // Cleared by being switched to.
  shelly::test::spin_for(100);
  CHECK(requests.requests().size() - before == 4); // j/workspaces, rules, monitors, clients: once.

  backend.switch_to(*find(backend.workspaces(), "1"));
  backend.switch_to_number(7, "DP-1");
  REQUIRE(spin_until([&] {
    return requests.received("dispatch workspace 1") && requests.received("dispatch workspace 7");
  }));

  // The event socket drops: nothing is known until it is back.
  events.drop_streams();
  REQUIRE(spin_until([&] { return !backend.connected() && backend.workspaces().empty(); }));
  REQUIRE(spin_until([&] { return backend.connected() && backend.workspaces().size() == 3; }, 5000));
}

TEST_CASE("Mango over its socket", "[mango][ipc]") {
  const TempDir dir;
  const auto path = dir.path() / "mango.sock";
  FakeSocketServer mango{path, FakeSocketServer::RequestEnd::Newline, [](const std::string& request) {
                           if (request == "watch all-monitors") {
                             return FakeSocketServer::Answer{"", true};
                           }
                           if (request == "get all-clients") {
                             return FakeSocketServer::Answer{
                                 R"({"clients":[]})"
                                 "\n",
                                 false
                             };
                           }
                           return FakeSocketServer::Answer{
                               R"({"success":true})"
                               "\n",
                               false
                           };
                         }};

  MangoBackend backend{path.string()};
  REQUIRE(spin_until([&] { return mango.streams_opened() == 1 && backend.connected(); }));
  mango.push(
      R"({"monitors":[{"name":"eDP-1","active":true,"active_client":{"id":3,"title":"T","appid":"foot"},)"
      R"("tags":[{"index":1,"is_active":true,"client_count":1},{"index":2,"is_active":false,"client_count":0}]}]})"
  );
  REQUIRE(spin_until([&] { return backend.workspaces().size() == 2; }));
  CHECK(backend.active_window()->title == "T");
  REQUIRE(spin_until([&] { return mango.received("get all-clients"); }));

  backend.switch_to(*find(backend.workspaces(), "eDP-1:2"));
  backend.switch_to_number(4, "eDP-1");
  backend.toggle_maximize();
  backend.close_active_window();
  REQUIRE(spin_until([&] {
    return mango.received("dispatch viewcrossmon,2,eDP-1")
        && mango.received("dispatch viewcrossmon,4,eDP-1")
        && mango.received("dispatch togglemaximizescreen")
        && mango.received("dispatch killclient");
  }));
}

TEST_CASE("A request to a socket nobody listens on fails quietly", "[ipc]") {
  const TempDir dir;
  bool answered = false;
  std::optional<std::string> result = "unset";
  ipc::request((dir.path() / "nobody.sock").string(), "j/workspaces", {}, [&](std::optional<std::string> reply) {
    answered = true;
    result = std::move(reply);
  });
  REQUIRE(spin_until([&] { return answered; }));
  CHECK_FALSE(result.has_value());
}

TEST_CASE("A peer that never answers times out", "[ipc]") {
  const TempDir dir;
  const auto path = dir.path() / "silent.sock";
  FakeSocketServer silent{path, FakeSocketServer::RequestEnd::None, [](const std::string&) {
                            return FakeSocketServer::Answer{"", true};
                          }};
  bool answered = false;
  std::optional<std::string> result = "unset";
  ipc::RequestOptions options;
  options.reply_end = ipc::ReplyEnd::FirstLine;
  options.timeout_ms = 150;
  ipc::request(path.string(), "hello\n", options, [&](std::optional<std::string> reply) {
    answered = true;
    result = std::move(reply);
  });
  REQUIRE(spin_until([&] { return answered; }, 2000));
  CHECK_FALSE(result.has_value());
}
