// The GPU widget's rules (GPU-10 to GPU-13) and where the system monitor finds its
// figures on a machine (SYS-05), the latter against a made-up /sys and /proc.

#include "core/gpu.hpp"
#include "services/drm_clients.hpp"
#include "services/sysmon_probe.hpp"
#include "support.hpp"

#include <catch2/catch_approx.hpp>
#include <catch2/catch_test_macros.hpp>
#include <filesystem>
#include <format>
#include <string>
#include <vector>

using Catch::Approx;
using namespace shelly;
using gpu::Card;
using gpu::Kind;
using shelly::test::TempDir;
using shelly::test::write_file;

namespace {

  const Card kIntelIgpu{"0000:00:02.0", gpu::kIntel, "i915", true};
  const Card kNvidiaCard{"0000:01:00.0", gpu::kNvidia, "nvidia", false};
  const Card kArc{"0000:03:00.0", gpu::kIntel, "xe", false};
  const Card kRadeon{"0000:03:00.0", gpu::kAmd, "amdgpu", false};
  const Card kApu{"0000:06:00.0", gpu::kAmd, "amdgpu", true};

  std::string uevent(const Card& card, std::string_view device_class = "30000") {
    return "DRIVER="
        + card.driver
        + "\nPCI_CLASS="
        + std::string{device_class}
    + "\nPCI_ID="
        + (card.vendor == gpu::kIntel     ? "8086"
               : card.vendor == gpu::kAmd ? "1002"
                                          : "10DE")
        + ":1F95"
        + "\nPCI_SUBSYS_ID=1043:1E91\nPCI_SLOT_NAME="
        + card.address
        + "\nMODALIAS=pci:v000010DE\n";
  }

  // What i915 writes for a descriptor of the card, with this much render time.
  std::string i915_fdinfo(int client, std::uint64_t render_ns, std::uint64_t video_ns = 0) {
    return std::format(
        "pos:\t0\nflags:\t02100002\nmnt_id:\t26\nino:\t543\ndrm-driver:\ti915\ndrm-client-id:\t{}\n"
        "drm-pdev:\t0000:00:02.0\ndrm-total-system0:\t12 MiB\ndrm-engine-render:\t{} ns\n"
        "drm-engine-copy:\t0 ns\ndrm-engine-video:\t{} ns\ndrm-engine-video-enhance:\t0 ns\n",
        client, render_ns, video_ns
    );
  }

  // One descriptor of a made-up /proc: where it points and what the kernel says of it.
  void open_descriptor(
      const std::filesystem::path& proc, int pid, int fd, const std::string& target, const std::string& fdinfo
  ) {
    const std::filesystem::path process = proc / std::to_string(pid);
    std::filesystem::create_directories(process / "fd");
    std::filesystem::remove(process / "fd" / std::to_string(fd));
    std::filesystem::create_symlink(target, process / "fd" / std::to_string(fd));
    write_file(process / "fdinfo" / std::to_string(fd), fdinfo);
  }

  const std::vector<std::string> kIntelNodes{"/dev/dri/card1", "/dev/dri/renderD128"};

} // namespace

TEST_CASE("a graphics card from its uevent", "[gpu]") {
  const auto card = gpu::parse_uevent(
      "DRIVER=nvidia\nPCI_CLASS=30000\nPCI_ID=10DE:1F95\nPCI_SUBSYS_ID=1043:1E91\nPCI_SLOT_NAME=0000:01:00.0\n"
  );
  REQUIRE(card);
  CHECK(card->driver == "nvidia");
  CHECK(card->vendor == gpu::kNvidia);
  CHECK(card->address == "0000:01:00.0");

  // A 3D controller without a VGA port is a card too; a driver is not needed to be one.
  const auto second = gpu::parse_uevent("PCI_CLASS=30200\nPCI_ID=1002:7480\nPCI_SLOT_NAME=0000:03:00.0\n");
  REQUIRE(second);
  CHECK(second->driver.empty());
  CHECK(second->vendor == gpu::kAmd);

  CHECK_FALSE(
      gpu::parse_uevent("DRIVER=snd_hda_intel\nPCI_CLASS=40300\nPCI_ID=8086:06C8\nPCI_SLOT_NAME=0000:00:1f.3\n")
  );
  CHECK_FALSE(gpu::parse_uevent("DRIVER=simple-framebuffer\nOF_NAME=framebuffer\n")); // No PCI device at all.
  CHECK_FALSE(gpu::parse_uevent(""));
}

TEST_CASE("which card is integrated and which discrete", "[gpu]") {
  using Kinds = std::vector<Kind>;
  // The usual laptops.
  CHECK(gpu::classify({kIntelIgpu, kNvidiaCard}) == Kinds{Kind::Integrated, Kind::Discrete});
  CHECK(gpu::classify({kNvidiaCard, kApu}) == Kinds{Kind::Discrete, Kind::Integrated});
  CHECK(gpu::classify({kIntelIgpu, kRadeon}) == Kinds{Kind::Integrated, Kind::Discrete});
  CHECK(gpu::classify({kIntelIgpu, kArc}) == Kinds{Kind::Integrated, Kind::Discrete});

  // Two cards of AMD's: the one the firmware started on is the integrated one, whichever
  // way round they are listed.
  CHECK(gpu::classify({kRadeon, kApu}) == Kinds{Kind::Discrete, Kind::Integrated});
  Card first_apu = kApu;
  first_apu.address = "0000:01:00.0";
  CHECK(gpu::classify({first_apu, kRadeon}) == Kinds{Kind::Integrated, Kind::Discrete});
  // Neither marked: the last by address.
  Card unmarked = kApu;
  unmarked.boot_vga = false;
  CHECK(gpu::classify({kRadeon, unmarked}) == Kinds{Kind::Discrete, Kind::Integrated});

  // One card.
  CHECK(gpu::classify({kIntelIgpu}) == Kinds{Kind::Integrated});
  CHECK(gpu::classify({kNvidiaCard}) == Kinds{Kind::Discrete});
  CHECK(gpu::classify({kApu}) == Kinds{Kind::Discrete}); // Nothing tells an APU from a card here.
  CHECK(gpu::classify({}).empty());
}

TEST_CASE("the card the widget reads", "[gpu]") {
  // GPU-03: the wanted kind, or the kind the machine has.
  const std::vector<Kind> both{Kind::Integrated, Kind::Discrete};
  CHECK(gpu::choose(both, Kind::Discrete) == gpu::Choice{1, true, true});
  CHECK(gpu::choose(both, Kind::Integrated) == gpu::Choice{0, true, true});
  CHECK(gpu::choose(both, Kind::Discrete).has_both());

  CHECK(gpu::choose({Kind::Integrated}, Kind::Discrete) == gpu::Choice{0, true, false});
  CHECK(gpu::choose({Kind::Discrete}, Kind::Integrated) == gpu::Choice{0, false, true});
  CHECK_FALSE(gpu::choose({Kind::Integrated}, Kind::Discrete).has_both());

  // Two of a kind: the first.
  CHECK(gpu::choose({Kind::Discrete, Kind::Discrete, Kind::Integrated}, Kind::Discrete).card == 0);
  CHECK_FALSE(gpu::choose({}, Kind::Discrete).card);

  CHECK(gpu::kind_id(Kind::Integrated) == "integrated");
  CHECK(gpu::kind_from_id("discrete") == Kind::Discrete);
  CHECK_FALSE(gpu::kind_from_id("auto"));
}

TEST_CASE("a client's engine time from its fdinfo", "[gpu]") {
  // GPU-11. i915: nanoseconds for each kind of engine.
  const auto client = gpu::parse_fdinfo(i915_fdinfo(27, 25'662'044'495, 1'000));
  REQUIRE(client);
  CHECK(client->id == 27);
  REQUIRE(client->engines.size() == 4);
  CHECK(client->engines.at("render") == gpu::EngineTime{25'662'044'495, 0, 1});
  CHECK(client->engines.at("video").busy == 1'000);
  CHECK(client->engines.at("video-enhance").busy == 0);

  // xe: ticks of the engine's clock, the clock itself, and how many engines there are.
  const auto arc = gpu::parse_fdinfo(
      "drm-driver:\txe\ndrm-client-id:\t78\ndrm-pdev:\t0000:03:00.0\ndrm-total-system:\t0\n"
      "drm-cycles-rcs:\t28257900\ndrm-total-cycles-rcs:\t7655183225\ndrm-engine-capacity-rcs:\t1\n"
      "drm-cycles-vcs:\t0\ndrm-total-cycles-vcs:\t7655183225\ndrm-engine-capacity-vcs:\t2\n"
  );
  REQUIRE(arc);
  CHECK(arc->id == 78);
  CHECK(arc->engines.at("rcs") == gpu::EngineTime{28'257'900, 7'655'183'225, 1});
  CHECK(arc->engines.at("vcs") == gpu::EngineTime{0, 7'655'183'225, 2});

  // Hardware the driver keeps no engine time for: a client, with nothing to add up.
  const auto bare = gpu::parse_fdinfo("drm-driver:\ti915\ndrm-client-id:\t3\ndrm-pdev:\t0000:00:02.0\n");
  REQUIRE(bare);
  CHECK(bare->engines.empty());

  // A kernel from before 5.19 says nothing of the kind, and neither does another file.
  CHECK_FALSE(gpu::parse_fdinfo("pos:\t0\nflags:\t02100002\nmnt_id:\t26\n"));
  CHECK_FALSE(gpu::parse_fdinfo(""));
}

TEST_CASE("usage from the clients' engine time", "[gpu]") {
  // GPU-11: of 2 s, the compositor rendered for 60 ms and a browser for 40 ms: 5 %.
  gpu::EngineSample before;
  before.at_ms = 10'000;
  before.clients[1]["render"] = {1'000'000'000, 0, 1};
  before.clients[2]["render"] = {500'000'000, 0, 1};
  before.clients[2]["video"] = {0, 0, 1};
  gpu::EngineSample after = before;
  after.at_ms = 12'000;
  after.clients[1]["render"].busy += 60'000'000;
  after.clients[2]["render"].busy += 40'000'000;
  CHECK(*gpu::engine_percent(before, after) == Approx(5.0));

  SECTION("the card is as busy as its busiest kind of engine") {
    after.clients[2]["video"].busy += 800'000'000; // A film: 40 % of the decoder.
    CHECK(*gpu::engine_percent(before, after) == Approx(40.0));
  }
  SECTION("a client that was not there before starts counting now") {
    after.clients[3]["render"] = {900'000'000'000, 0, 1}; // All it ever did is not the last 2 s.
    CHECK(*gpu::engine_percent(before, after) == Approx(5.0));
  }
  SECTION("a client that left takes its time with it") {
    after.clients.erase(2);
    CHECK(*gpu::engine_percent(before, after) == Approx(3.0));
  }
  SECTION("two engines of a kind share the work") {
    before.clients[2]["video"].capacity = 2;
    after.clients[2]["video"] = {1'600'000'000, 0, 2}; // 1.6 s of work in 2 s, on two decoders.
    CHECK(*gpu::engine_percent(before, after) == Approx(40.0));
  }
  SECTION("never more than all of it, never less than none") {
    after.clients[1]["render"].busy += 5'000'000'000;
    CHECK(*gpu::engine_percent(before, after) == Approx(100.0));
    after.clients[1]["render"].busy = 5; // The counter went back: the driver restarted.
    CHECK(*gpu::engine_percent(before, after) == Approx(2.0));
  }
  SECTION("no clients at all is an idle card") {
    CHECK(*gpu::engine_percent(gpu::EngineSample{{}, 10'000}, gpu::EngineSample{{}, 12'000}) == Approx(0.0));
  }
  SECTION("nothing without time between the samples, or where the kernel does not tell") {
    after.at_ms = before.at_ms;
    CHECK_FALSE(gpu::engine_percent(before, after));
    after.at_ms = 12'000;
    after.told = false;
    CHECK_FALSE(gpu::engine_percent(before, after));
    CHECK_FALSE(gpu::engine_percent(after, before));
  }
}

TEST_CASE("xe counts in ticks of the engine's own clock", "[gpu]") {
  // GPU-11: the clock moved 2000 ticks, two clients ran for 300 and 200 of them: 25 %.
  gpu::EngineSample before;
  before.at_ms = 0;
  before.clients[1]["rcs"] = {1'000, 50'000, 1};
  before.clients[2]["rcs"] = {7'000, 50'000, 1};
  gpu::EngineSample after;
  after.at_ms = 2'000;
  after.clients[1]["rcs"] = {1'300, 52'000, 1};
  after.clients[2]["rcs"] = {7'200, 52'000, 1};
  CHECK(*gpu::engine_percent(before, after) == Approx(25.0));
}

TEST_CASE("a sleeping card is told from its runtime status", "[gpu]") {
  CHECK(gpu::asleep("suspended\n"));
  CHECK(gpu::asleep("suspending\n"));
  CHECK(gpu::asleep("resuming\n")); // Somebody else is waking it; it is read once it is up.
  CHECK_FALSE(gpu::asleep("active\n"));
  CHECK_FALSE(gpu::asleep("unsupported\n"));
  CHECK_FALSE(gpu::asleep("")); // No such file: a card that cannot sleep.

  CHECK(gpu::may_sleep("auto\n"));
  CHECK_FALSE(gpu::may_sleep("on\n"));
  CHECK_FALSE(gpu::may_sleep(""));

  CHECK_FALSE(gpu::nvidia_may_sleep("Runtime D3 status:          Not supported\nVideo Memory:               Active\n"));
  CHECK_FALSE(gpu::nvidia_may_sleep("Runtime D3 status:          Disabled by default\n"));
  CHECK(gpu::nvidia_may_sleep("Runtime D3 status:          Enabled (fine-grained)\nVideo Memory:  Off\n"));
  CHECK(gpu::nvidia_may_sleep("Runtime D3 status:          Enabled (coarse-grained)\n"));
  CHECK(gpu::nvidia_may_sleep("")); // An older driver says nothing: careful.
}

TEST_CASE("a card that may sleep is not kept awake by being read", "[gpu]") {
  // GPU-12.
  gpu::Pace pace;
  pace.may_sleep = true;
  pace.now_ms = 100'000;

  SECTION("asleep: never") {
    pace.asleep = true;
    CHECK_FALSE(gpu::due(pace));
    pace.may_sleep = false; // Even a card that says it cannot sleep, if it does.
    CHECK_FALSE(gpu::due(pace));
  }
  SECTION("never read, or just woken: at once") {
    CHECK(gpu::due(pace));
    pace.last_read_ms = 99'000;
    pace.usage = 0.0;
    CHECK_FALSE(gpu::due(pace));
    pace.was_asleep = true;
    CHECK(gpu::due(pace));
  }
  SECTION("under load: every tick") {
    pace.last_read_ms = 98'000;
    pace.usage = 37.0;
    CHECK(gpu::due(pace));
    pace.usage = 0.6; // Shows as 1 %.
    CHECK(gpu::due(pace));
  }
  SECTION("no load: every thirty seconds") {
    pace.usage = 0.2; // Shows as 0 %.
    pace.last_read_ms = 100'000 - gpu::kIdleReadMs + 1;
    CHECK_FALSE(gpu::due(pace));
    pace.last_read_ms = 100'000 - gpu::kIdleReadMs;
    CHECK(gpu::due(pace));
  }
  SECTION("a card that reports no usage is read as an idle one") {
    pace.last_read_ms = 98'000;
    CHECK_FALSE(gpu::due(pace));
  }
  SECTION("a first sample of engine time is followed by a second") {
    pace.last_read_ms = 98'000;
    pace.awaiting_usage = true;
    CHECK(gpu::due(pace));
  }
  SECTION("a card that cannot sleep: every tick") {
    pace.may_sleep = false;
    pace.last_read_ms = 98'000;
    pace.usage = 0.0;
    CHECK(gpu::due(pace));
  }
}

TEST_CASE("the GPU tooltip", "[gpu]") {
  // GPU-06: both values; the kind only where there are two to tell apart.
  CHECK(gpu::tooltip(std::nullopt, false, 12.0, 49.0) == "GPU 12 %, 49 °C");
  CHECK(gpu::tooltip(Kind::Discrete, false, 12.0, 49.0) == "Discrete GPU 12 %, 49 °C");
  CHECK(gpu::tooltip(Kind::Integrated, false, 3.4, std::nullopt) == "Integrated GPU 3 %");
  CHECK(gpu::tooltip(std::nullopt, false, std::nullopt, 61.5) == "GPU 62 °C");
  CHECK(gpu::tooltip(Kind::Discrete, true, 0.0, std::nullopt) == "Discrete GPU asleep");
  CHECK(gpu::tooltip(std::nullopt, false, std::nullopt, std::nullopt) == "GPU");
}

// ---- The machine, as sysfs shows it -------------------------------------------------------------

TEST_CASE("the cards and sensors of an Intel and NVIDIA laptop", "[gpu][probe]") {
  const TempDir dir;
  const auto sys = dir.path() / "sys/class";
  // card0 is NVIDIA's, card1 Intel's: the order of the cards is not the order of the bus.
  write_file(sys / "drm/card0/device/uevent", uevent(kNvidiaCard));
  write_file(sys / "drm/card0/device/boot_vga", "0\n");
  write_file(sys / "drm/card0-HDMI-A-1/status", "disconnected\n");
  write_file(sys / "drm/card1/device/uevent", uevent(kIntelIgpu));
  write_file(sys / "drm/card1/device/boot_vga", "1\n");
  write_file(sys / "drm/card1/device/drm/card1/dev", "226:1\n");
  write_file(sys / "drm/card1/device/drm/controlD65/dev", "226:65\n");
  write_file(sys / "drm/card1/device/drm/renderD128/dev", "226:128\n");
  write_file(sys / "drm/card1-eDP-1/status", "connected\n");
  write_file(sys / "drm/renderD128/device/uevent", uevent(kNvidiaCard));
  write_file(sys / "drm/version", "drm 1.1.0 20060810\n");

  write_file(sys / "hwmon/hwmon1/name", "acpitz\n");
  write_file(sys / "hwmon/hwmon1/temp1_input", "40000\n");
  write_file(sys / "hwmon/hwmon3/name", "nvme\n");
  write_file(sys / "hwmon/hwmon3/temp1_input", "24850\n");
  write_file(sys / "hwmon/hwmon3/temp1_label", "Composite\n");
  write_file(sys / "hwmon/hwmon6/name", "coretemp\n");
  write_file(sys / "hwmon/hwmon6/temp1_input", "44000\n");
  write_file(sys / "hwmon/hwmon6/temp1_label", "Package id 0\n");
  write_file(sys / "hwmon/hwmon6/temp2_input", "45000\n");
  write_file(sys / "hwmon/hwmon6/temp2_label", "Core 0\n");
  write_file(sys / "thermal/thermal_zone6/type", "x86_pkg_temp\n");
  write_file(sys / "thermal/thermal_zone6/temp", "48000\n");

  const services::sysmon_probe::Probe probe = services::sysmon_probe::probe(dir.path());
  REQUIRE(probe.cpu_sensor);
  CHECK(*probe.cpu_sensor == (sys / "hwmon/hwmon6/temp1_input").string()); // SYS-05: the package.

  REQUIRE(probe.gpus.size() == 2); // The connectors and the render node are not cards.
  const auto& integrated = probe.gpus[0];
  CHECK(integrated.card == kIntelIgpu);
  CHECK(integrated.kind == Kind::Integrated);
  // GPU-11: its usage is added up from the programs that hold these open.
  CHECK(integrated.clients);
  CHECK(integrated.nodes == kIntelNodes);
  CHECK(integrated.has_usage());
  CHECK_FALSE(integrated.nvml);
  // GPU-11: no sensor of its own, so the CPU's, whose die it is on.
  CHECK(integrated.temperature.empty());
  CHECK(probe.temperature_file(integrated) == *probe.cpu_sensor);
  CHECK(probe.has_temperature(integrated));

  const auto& discrete = probe.gpus[1];
  CHECK(discrete.card == kNvidiaCard);
  CHECK(discrete.kind == Kind::Discrete);
  CHECK(discrete.nvml);
  CHECK_FALSE(discrete.clients);
  CHECK(discrete.has_usage());
  CHECK(probe.has_temperature(discrete));
  CHECK(probe.temperature_file(discrete).empty()); // Not a file: the driver's library.
  CHECK(discrete.device == (sys / "drm/card0/device").string());
}

TEST_CASE("the files of AMD's and Intel's other drivers", "[gpu][probe]") {
  const TempDir dir;
  const auto sys = dir.path() / "sys/class";
  // An APU with a Radeon card: the busy percentage and each card's own sensor.
  write_file(sys / "drm/card0/device/uevent", uevent(kApu));
  write_file(sys / "drm/card0/device/boot_vga", "1\n");
  write_file(sys / "drm/card0/device/gpu_busy_percent", "7\n");
  write_file(sys / "drm/card0/device/hwmon/hwmon4/temp1_input", "51000\n");
  write_file(sys / "drm/card1/device/uevent", uevent(kRadeon, "38000"));
  write_file(sys / "drm/card1/device/boot_vga", "0\n");
  write_file(sys / "drm/card1/device/gpu_busy_percent", "0\n");
  write_file(sys / "drm/card1/device/hwmon/hwmon5/temp1_input", "38000\n");
  write_file(sys / "hwmon/hwmon2/name", "k10temp\n");
  write_file(sys / "hwmon/hwmon2/temp1_input", "47000\n");
  write_file(sys / "hwmon/hwmon2/temp1_label", "Tctl\n");

  services::sysmon_probe::Probe probe = services::sysmon_probe::probe(dir.path());
  REQUIRE(probe.gpus.size() == 2);
  CHECK(probe.gpus[0].card == kRadeon); // By address.
  CHECK(probe.gpus[0].kind == Kind::Discrete);
  CHECK(probe.gpus[0].busy_percent == (sys / "drm/card1/device/gpu_busy_percent").string());
  CHECK(probe.gpus[0].temperature == (sys / "drm/card1/device/hwmon/hwmon5/temp1_input").string());
  CHECK(probe.gpus[1].kind == Kind::Integrated);
  CHECK(probe.temperature_file(probe.gpus[1]) == (sys / "drm/card0/device/hwmon/hwmon4/temp1_input").string());
  CHECK(*probe.cpu_sensor == (sys / "hwmon/hwmon2/temp1_input").string());

  // An Arc card under xe: its clients' engine time, as for i915.
  const TempDir arc;
  const auto arc_sys = arc.path() / "sys/class";
  write_file(arc_sys / "drm/card0/device/uevent", uevent(kArc));
  write_file(arc_sys / "drm/card0/device/drm/card0/dev", "226:0\n");
  write_file(arc_sys / "drm/card0/device/drm/renderD129/dev", "226:129\n");
  probe = services::sysmon_probe::probe(arc.path());
  REQUIRE(probe.gpus.size() == 1);
  CHECK(probe.gpus[0].kind == Kind::Discrete);
  CHECK(probe.gpus[0].clients);
  CHECK(probe.gpus[0].nodes == std::vector<std::string>{"/dev/dri/card0", "/dev/dri/renderD129"});
  // A discrete card without a sensor does not borrow the CPU's, and here there is none.
  CHECK_FALSE(probe.has_temperature(probe.gpus[0]));
  CHECK_FALSE(probe.cpu_sensor);

  // A card whose driver keeps no figures but a temperature.
  const TempDir free;
  Card nouveau = kNvidiaCard;
  nouveau.driver = "nouveau";
  write_file(free.path() / "sys/class/drm/card0/device/uevent", uevent(nouveau));
  write_file(free.path() / "sys/class/drm/card0/device/hwmon/hwmon2/temp1_input", "42000\n");
  probe = services::sysmon_probe::probe(free.path());
  REQUIRE(probe.gpus.size() == 1);
  CHECK_FALSE(probe.gpus[0].nvml);
  CHECK_FALSE(probe.gpus[0].has_usage()); // GPU-05: temperature only.
  CHECK(probe.has_temperature(probe.gpus[0]));
}

TEST_CASE("a machine without cards or sensors", "[gpu][probe]") {
  const TempDir dir;
  const services::sysmon_probe::Probe empty = services::sysmon_probe::probe(dir.path()); // No /sys at all.
  CHECK(empty.gpus.empty());
  CHECK_FALSE(empty.cpu_sensor);

  // A virtual machine: a display that is no PCI device, and no CPU sensor.
  write_file(
      dir.path() / "sys/class/drm/card0/device/uevent", "DRIVER=virtio_gpu\nMODALIAS=virtio:d00000010v00001AF4\n"
  );
  write_file(dir.path() / "sys/class/hwmon/hwmon0/name", "nvme\n");
  write_file(dir.path() / "sys/class/hwmon/hwmon0/temp1_input", "30000\n");
  const services::sysmon_probe::Probe vm = services::sysmon_probe::probe(dir.path());
  CHECK(vm.gpus.empty()); // GPU-13
  CHECK_FALSE(vm.cpu_sensor);
}

TEST_CASE("the filesystem a path is on", "[sysmon][probe]") {
  // DISK-10: asked of the kernel, here for the test's own directory.
  const TempDir dir;
  const auto disk = services::sysmon_probe::read_disk(dir.path());
  REQUIRE(disk);
  CHECK(disk->total > 0);
  CHECK(disk->free <= disk->total);
  CHECK(disk->available <= disk->free);
  CHECK(disk->percent() >= 0.0);
  CHECK(disk->percent() <= 100.0);
  CHECK(services::sysmon_probe::read_disk("/")); // Every machine has one.
  CHECK_FALSE(services::sysmon_probe::read_disk(dir.path() / "nothing-here"));
}

// ---- The card's clients, as /proc shows them ----------------------------------------------------

TEST_CASE("the programs that have a card open", "[gpu][probe]") {
  // GPU-11.
  const TempDir dir;
  const auto proc = dir.path() / "proc";
  write_file(proc / "uptime", "100.00 90.00\n");
  write_file(proc / "self/stat", "1\n"); // Not a process by its number: skipped.
  // The compositor has the card open twice, and has passed one descriptor on to a helper.
  open_descriptor(proc, 100, 7, "/dev/dri/card1", i915_fdinfo(1, 1'000'000'000));
  open_descriptor(proc, 100, 9, "/dev/dri/renderD128", i915_fdinfo(2, 300'000'000));
  open_descriptor(proc, 101, 4, "/dev/dri/renderD128", i915_fdinfo(2, 300'000'000));
  open_descriptor(proc, 100, 3, "/dev/null", "pos:\t0\n");
  // A browser, and a game on the other card.
  open_descriptor(proc, 200, 12, "/dev/dri/renderD128", i915_fdinfo(5, 2'000'000'000));
  open_descriptor(proc, 300, 5, "/dev/dri/renderD129", i915_fdinfo(9, 50'000'000'000));

  services::DrmClients clients(proc);
  const gpu::EngineSample first = clients.sample(kIntelNodes, 10'000);
  CHECK(first.told);
  CHECK(first.at_ms == 10'000);
  REQUIRE(first.clients.size() == 3); // The shared descriptor once; the other card's not at all.
  CHECK(first.clients.at(2).at("render").busy == 300'000'000);

  // Two seconds on: the compositor rendered for 100 ms, the browser for 60 ms.
  open_descriptor(proc, 100, 7, "/dev/dri/card1", i915_fdinfo(1, 1'100'000'000));
  open_descriptor(proc, 200, 12, "/dev/dri/renderD128", i915_fdinfo(5, 2'060'000'000));
  const gpu::EngineSample second = clients.sample(kIntelNodes, 12'000);
  CHECK(*gpu::engine_percent(first, second) == Approx(8.0));

  SECTION("a closed descriptor, or one whose number another file took, drops out") {
    std::filesystem::remove_all(proc / "200");
    open_descriptor(proc, 100, 9, "/tmp/log", "pos:\t0\n");
    const gpu::EngineSample third = clients.sample(kIntelNodes, 14'000);
    REQUIRE(third.clients.size() == 2);
    CHECK(third.clients.contains(1));
    CHECK(third.clients.contains(2)); // The helper still holds it.
  }
  SECTION("a program started since is found at the next walk, and counts from there") {
    open_descriptor(proc, 400, 3, "/dev/dri/renderD128", i915_fdinfo(11, 700'000'000));
    gpu::EngineSample last = second;
    for (int i = 2; i < services::DrmClients::kWalkEvery; ++i) {
      last = clients.sample(kIntelNodes, 12'000 + i);
      CHECK_FALSE(last.clients.contains(11));
    }
    const gpu::EngineSample walked = clients.sample(kIntelNodes, 20'000);
    REQUIRE(walked.clients.contains(11));
    CHECK(*gpu::engine_percent(last, walked) == Approx(0.0));
  }
  SECTION("forgetting the descriptors walks again at once") {
    open_descriptor(proc, 400, 3, "/dev/dri/renderD128", i915_fdinfo(11, 700'000'000));
    clients.reset();
    CHECK(clients.sample(kIntelNodes, 14'000).clients.contains(11));
  }
}

TEST_CASE("a card whose clients are told no engine time", "[gpu][probe]") {
  // GPU-11: no figure is better than a 0 % that is not one.
  const TempDir dir;
  const auto proc = dir.path() / "proc";
  services::DrmClients clients(proc);

  // Nobody has the card open (and no /proc at all): idle, and known to be.
  CHECK(clients.sample(kIntelNodes, 1'000).told);
  CHECK(clients.sample(kIntelNodes, 1'000).clients.empty());

  SECTION("a kernel from before 5.19") {
    open_descriptor(proc, 100, 7, "/dev/dri/card1", "pos:\t0\nflags:\t02100002\nmnt_id:\t26\n");
    clients.reset();
    CHECK_FALSE(clients.sample(kIntelNodes, 2'000).told);
  }
  SECTION("hardware the driver does not count for") {
    open_descriptor(proc, 100, 7, "/dev/dri/card1", "drm-driver:\ti915\ndrm-client-id:\t3\n");
    clients.reset();
    CHECK_FALSE(clients.sample(kIntelNodes, 2'000).told);
  }
  SECTION("one client that is told is enough") {
    open_descriptor(proc, 100, 7, "/dev/dri/card1", "drm-driver:\ti915\ndrm-client-id:\t3\n");
    open_descriptor(proc, 100, 8, "/dev/dri/renderD128", i915_fdinfo(4, 5));
    clients.reset();
    CHECK(clients.sample(kIntelNodes, 2'000).told);
  }
}
