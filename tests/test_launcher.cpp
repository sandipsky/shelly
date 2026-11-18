// TEST-01: launcher ranking and calculator integration (docs/parity/launcher.md).

#include "core/fuzzy_match.hpp"
#include "core/launcher.hpp"
#include "services/calculator.hpp"

#include <catch2/catch_approx.hpp>
#include <catch2/catch_test_macros.hpp>
#include <cstdlib>
#include <filesystem>
#include <map>
#include <string>
#include <vector>

using Catch::Approx;
namespace launcher = shelly::launcher;
namespace fuzzy = shelly::fuzzy;

namespace {

  // The fixture of docs/parity/launcher.md, "Ranking examples", in alphabetical order.
  std::vector<launcher::Searchable> fixture() {
    const auto app = [](std::string name, std::string generic, std::string keywords, std::string categories,
                        std::string id, std::string exec, std::vector<std::string> aliases = {}) {
      return launcher::Searchable{
          launcher::ascii_lower(name),
          launcher::ascii_lower(generic),
          launcher::ascii_lower(keywords),
          launcher::ascii_lower(categories),
          launcher::ascii_lower(id),
          launcher::ascii_lower(exec),
          std::move(aliases),
      };
    };
    return {
        app("Calculator", "", "calculation;arithmetic;scientific;financial;", "GNOME;GTK;Utility;Calculator;",
            "org.gnome.Calculator", "gnome-calculator", {"rechner"}),
        app("Files", "", "folder;manager;explore;disk;filesystem;nautilus;", "GNOME;GTK;Utility;Core;FileManager;",
            "org.gnome.Nautilus", "nautilus --new-window %U"),
        app("Firefox", "Web Browser", "Internet;WWW;Browser;Web;Explorer;", "Network;WebBrowser;", "firefox",
            "firefox %u"),
        app("Firewall", "", "", "GTK;System;Settings;Network;", "firewall-config", "firewall-config"),
        app("Foot", "Terminal", "shell;prompt;command;commandline;", "System;TerminalEmulator;", "foot", "foot"),
        app("Text Editor", "", "text;editor;", "GNOME;GTK;Utility;TextEditor;", "org.gnome.TextEditor",
            "gnome-text-editor %U"),
        app("Visual Studio Code", "Text Editor", "vscode;", "TextEditor;Development;IDE;", "code",
            "/usr/share/code/code %F"),
    };
  }

  struct Expected {
    std::string name;
    double score;
  };

  void check_ranking(
      const std::string& query, const std::vector<Expected>& expected, const std::map<std::string, int>& usage = {}
  ) {
    const std::vector<launcher::Searchable> apps = fixture();
    const std::vector<launcher::Ranked> ranked = launcher::rank(query, apps, [&apps, &usage](std::size_t index) {
      const auto found = usage.find(apps[index].name);
      return found != usage.end() ? found->second : 0;
    });
    INFO("query \"" << query << "\"");
    REQUIRE(ranked.size() == expected.size());
    for (std::size_t i = 0; i < expected.size(); ++i) {
      INFO("row " << i);
      CHECK(apps[ranked[i].index].name == launcher::ascii_lower(expected[i].name));
      CHECK(ranked[i].score == Approx(expected[i].score).margin(0.001));
    }
  }

} // namespace

// ---- fzy -------------------------------------------------------------------------------

TEST_CASE("fzy scores as the reference wraps it", "[launcher][fuzzy]") {
  CHECK(fuzzy::score("", "anything") == 0.0);
  CHECK_FALSE(fuzzy::is_match(fuzzy::score("a", "")));
  CHECK_FALSE(fuzzy::is_match(fuzzy::score("zz", "files")));
  CHECK(fuzzy::score("files", "FILES") == fuzzy::kExactMatch);
  // The worked example: D[0][0] = 0.9, D[1][1] = 1.9, three trailing gaps.
  CHECK(fuzzy::score("fi", "files") == Approx(1.885));
  CHECK(fuzzy::score("FI", "files") == Approx(1.885)); // The pattern is lowered.
  // Texts over 1024 bytes never match.
  CHECK_FALSE(fuzzy::is_match(fuzzy::score("a", std::string(1025, 'a'))));
}

// ---- LCH-04: the worked examples of the parity file ----------------------------------------

TEST_CASE("Launcher ranking follows the reference's examples", "[launcher]") {
  check_ranking(
      "f",
      {{"Foot", 3504.425},
       {"Files", 3504.4},
       {"Firefox", 3504.35},
       {"Firewall", 3504.325},
       {"Calculator", 0.688},
       {"Visual Studio Code", -0.11}}
  );
  check_ranking("fi", {{"Files", 3509.425}, {"Firefox", 3509.375}, {"Firewall", 3509.35}, {"Calculator", 1.492}});
  check_ranking("fir", {{"Firefox", 3514.4}, {"Firewall", 3514.375}, {"Files", 0.546}});
  check_ranking("fire", {{"Firefox", 3519.425}, {"Firewall", 3519.4}});
  check_ranking("firefox", {{"Firefox", 8620.0}});
  check_ranking("FIREFOX", {{"Firefox", 8620.0}});
  check_ranking("fire ", {{"Firefox", 3.86}}); // Not trimmed.
  check_ranking(" fire", {});
  check_ranking("fx", {{"Firefox", 3004.25}});
  check_ranking("ff", {{"Firefox", 3004.3}, {"Firewall", 1.17}});
  check_ranking("term", {{"Foot", 7.76}});
  check_ranking("code", {{"Visual Studio Code", 3018.65}, {"Foot", 1.464}});
  check_ranking("vsc", {{"Visual Studio Code", 3011.825}});
  check_ranking("visual code", {{"Visual Studio Code", 3053.15}});
  check_ranking("editor", {{"Text Editor", 3028.875}, {"Visual Studio Code", 11.55}});
  check_ranking("text", {{"Text Editor", 3519.325}, {"Visual Studio Code", 7.73}});
  check_ranking("web", {{"Firefox", 819.2}});
  check_ranking("browser", {{"Firefox", 819.2}});
  check_ranking("nautilus", {{"Files", 819.2}});
  check_ranking("rech", {{"Calculator", 1519.425}});
  check_ranking(
      "e",
      {{"Text Editor", 3003.75},
       {"Files", 2999.9},
       {"Firefox", 2999.85},
       {"Firewall", 2999.825},
       {"Visual Studio Code", 2999.575},
       {"Calculator", 1499.85},
       {"Foot", -0.0075}}
  );
  check_ranking("zzz", {});
}

TEST_CASE("Usage nudges close matches and orders the empty query", "[launcher]") {
  check_ranking(
      "fi", {{"Firewall", 3509.75}, {"Files", 3509.425}, {"Firefox", 3509.375}, {"Calculator", 1.492}},
      {{"firewall", 4}}
  );
  check_ranking(
      "fi", {{"Firewall", 3509.85}, {"Files", 3509.425}, {"Firefox", 3509.375}, {"Calculator", 1.492}},
      {{"firewall", 9}}
  );
  // The cap keeps a keyword hit below every name hit.
  check_ranking(
      "f",
      {{"Foot", 3504.425},
       {"Files", 3504.4},
       {"Firefox", 3504.35},
       {"Firewall", 3504.325},
       {"Calculator", 1.188},
       {"Visual Studio Code", -0.11}},
      {{"calculator", 100}}
  );
  // Empty query: by launch count, then alphabetically; the boost has no cap.
  check_ranking(
      "",
      {{"Firefox", 0.5},
       {"Files", 0.2},
       {"Text Editor", 0.2},
       {"Calculator", 0.0},
       {"Firewall", 0.0},
       {"Foot", 0.0},
       {"Visual Studio Code", 0.0}},
      {{"firefox", 5}, {"files", 2}, {"text editor", 2}}
  );
}

TEST_CASE("A typed query lists at most fifty, ties alphabetically", "[launcher]") {
  std::vector<launcher::Searchable> apps(60);
  for (std::size_t i = 0; i < apps.size(); ++i) {
    apps[i].name = "app";
  }
  const std::vector<launcher::Ranked> ranked = launcher::rank("app", apps, nullptr);
  REQUIRE(ranked.size() == launcher::kMaxResults);
  for (std::size_t i = 0; i < ranked.size(); ++i) {
    CHECK(ranked[i].index == i);
  }
}

// ---- LCH-07: Exec handling, the reference's launch_test cases --------------------------------

TEST_CASE("Exec lines become arguments as in the reference", "[launcher]") {
  launcher::PrepareOptions options;
  options.exists = [](const std::string& program) { return program == "/tmp/x" || program == "gnome-terminal"; };
  options.home = "/home/user";
  using Args = std::vector<std::string>;
  const auto prepare = [&options](std::string_view exec, bool terminal = false) {
    return launcher::prepare_command(exec, terminal, options);
  };

  CHECK(prepare("Telegram -- %U") == Args{"Telegram", "--"});
  CHECK(
      prepare("sample --name %% --file %f --url %U --keep")
      == Args{"sample", "--name", "%", "--file", "--url", "--keep"}
  );
  CHECK(
      prepare("sample --title \"Hello World\" --single 'Two Words'")
      == Args{"sample", "--title", "Hello World", "--single", "Two Words"}
  );
  CHECK(prepare("/bin/sh -c \"\\\\$SHELL -i -c scrcpy\"") == Args{"/bin/sh", "-c", "$SHELL -i -c scrcpy"});
  CHECK(
      prepare("SAL_USE_VCLPLUGIN=gtk3 libreoffice --writer %U")
      == Args{"env", "SAL_USE_VCLPLUGIN=gtk3", "libreoffice", "--writer"}
  );
  CHECK(
      prepare("FOO=\"a b\" _BAR1=2 sample --opt=value") == Args{"env", "FOO=a b", "_BAR1=2", "sample", "--opt=value"}
  );
  CHECK_FALSE(prepare("FOO=bar").has_value());
  CHECK_FALSE(prepare(" %f %U ").has_value());
  CHECK(prepare("~/bin/tool --x") == Args{"/home/user/bin/tool", "--x"});

  options.terminal_candidates = {"/tmp/x"};
  CHECK(prepare("sample --flag", true) == Args{"/tmp/x", "-e", "sh", "-lc", "sample --flag"});
  options.terminal_candidates = {"gnome-terminal"};
  CHECK(prepare("sample --flag", true) == Args{"gnome-terminal", "--", "sh", "-lc", "sample --flag"});
  options.terminal_candidates = {"no-such-terminal"};
  CHECK_FALSE(prepare("sample --flag", true).has_value());

  // $TERMINAL first, then the built-in list.
  options.terminal_candidates.clear();
  options.exists = [](const std::string& program) { return program == "foot" || program == "kitty"; };
  CHECK(prepare("htop", true) == Args{"kitty", "-e", "sh", "-lc", "htop"});
  options.terminal_variable = "foot --app-id=term";
  CHECK(prepare("htop", true) == Args{"foot", "--app-id=term", "-e", "sh", "-lc", "htop"});
}

TEST_CASE("Usage counts survive a round trip and bad files", "[launcher]") {
  const std::map<std::string, int> usage = {{"/usr/share/applications/firefox.desktop", 3}};
  CHECK(launcher::parse_usage(launcher::serialize_usage(usage)) == usage);
  CHECK(launcher::parse_usage("").empty());
  CHECK(launcher::parse_usage("not json").empty());
  CHECK(launcher::parse_usage("{\"a\": \"x\", \"b\": -2, \"c\": 4}") == std::map<std::string, int>{{"c", 4}});
  CHECK(launcher::dbus_object_path("org.gnome.Nautilus") == "/org/gnome/Nautilus");
  CHECK(launcher::dbus_object_path("org.foo-bar.App") == "/org/foo_bar/App");
}

// ---- LCH-05: the calculator, with libqalculate itself -----------------------------------------

TEST_CASE("The calculator evaluates as the reference's provider", "[launcher][calculator]") {
  // libqalculate reads and writes user files under this directory; keep the tests off
  // the real one.
  const std::filesystem::path home = std::filesystem::temp_directory_path() / "shelly-test-qalculate";
  std::filesystem::create_directories(home);
  setenv("QALCULATE_USER_DIR", home.c_str(), 1);

  using shelly::services::CalculatorEngine;
  CHECK_FALSE(CalculatorEngine::looks_like_math("firefox"));
  CHECK_FALSE(CalculatorEngine::looks_like_math("5")); // Two characters at least.
  CHECK(CalculatorEngine::looks_like_math("2+2"));

  CalculatorEngine engine;
  const auto value = [&engine](std::string_view text) {
    const std::optional<shelly::services::Calculation> result = engine.evaluate(text);
    return result ? result->value : std::string{"(none)"};
  };
  CHECK(value("2+2") == "4");
  CHECK(value(" 2 + 2 ") == "4");
  CHECK(value("12 * 3.5") == "42");
  CHECK(value("sqrt(16)") == "4");
  CHECK(value("0xff") == "255");
  CHECK(value("2048") == "(none)"); // A bare number repeats the input.
  CHECK(value("firefox") == "(none)");
  CHECK(value("10 cm to in").ends_with(" in"));
  // Functions that run programs or touch files are switched off.
  CHECK(value("command(\"touch\", \"/tmp/shelly-qalc-test\")") == "(none)");
  CHECK_FALSE(std::filesystem::exists("/tmp/shelly-qalc-test"));
  const std::optional<shelly::services::Calculation> result = engine.evaluate("2+2");
  REQUIRE(result);
  CHECK(result->expression == "2+2");
}
