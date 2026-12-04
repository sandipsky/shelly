// The pure logic of the M3 status widgets: system monitor, audio, battery, network and
// Bluetooth (TEST-01 spirit; the edge cases of each docs/parity file).

#include "core/audio.hpp"
#include "core/battery.hpp"
#include "core/bluetooth.hpp"
#include "core/network.hpp"
#include "core/sysmon.hpp"

#include <catch2/catch_approx.hpp>
#include <catch2/catch_test_macros.hpp>

using Catch::Approx;
using shelly::glyphs::glyph;

// ---- System monitor (docs/parity/system-monitor.md) --------------------------------------------

TEST_CASE("the aggregate CPU line", "[sysmon]") {
  using namespace shelly::sysmon;
  const auto sample = parse_cpu("cpu  100 20 30 700 50 5 5 10 0 0\ncpu0 1 2 3 4\nintr 5\n");
  REQUIRE(sample);
  CHECK(sample->idle == 750);
  CHECK(sample->total == 920);
  CHECK(parse_cpu("cpu  100 20 30 700 50 5 5")->total == 910); // No steal on old kernels.
  CHECK_FALSE(parse_cpu("cpu0 1 2 3 4\n"));                    // A single core is not the aggregate.
  CHECK_FALSE(parse_cpu("cpu 1 2 3\n"));                       // Fewer than four counters.
}

TEST_CASE("CPU usage between two samples", "[sysmon]") {
  using namespace shelly::sysmon;
  CHECK(*cpu_percent({100, 1000}, {125, 1100}) == Approx(75.0));
  CHECK(*cpu_percent({100, 1000}, {200, 1100}) == Approx(0.0));
  CHECK(*cpu_percent({100, 1000}, {100, 1100}) == Approx(100.0));
  CHECK_FALSE(cpu_percent({100, 1000}, {100, 1000}));            // No time passed.
  CHECK_FALSE(cpu_percent({100, 1000}, {50, 900}));              // Went backwards.
  CHECK(*cpu_percent({100, 1000}, {90, 1100}) == Approx(100.0)); // The reference's quirk.
}

TEST_CASE("memory from /proc/meminfo", "[sysmon]") {
  using namespace shelly::sysmon;
  const auto memory = parse_meminfo(
      "MemTotal:       16252948 kB\nMemFree:  1 kB\nMemAvailable:    9752948 kB\nSwapFree: 0 kB\nHugePages_Total: 0\n"
  );
  REQUIRE(memory);
  CHECK(ram_tooltip(memory) == "RAM 6.2 of 15.5 GiB (40 %)");
  CHECK_FALSE(parse_meminfo("MemTotal: 100 kB\n")); // No MemAvailable.
  CHECK_FALSE(parse_meminfo("MemTotal: 100 kB\nMemAvailable: 0 kB\n"));
  CHECK_FALSE(parse_meminfo("MemTotal: 100 kB\nMemAvailable: 200 kB\n")); // More than the total.
  CHECK(ram_tooltip(std::nullopt) == "RAM");
}

TEST_CASE("the ZFS cache counts as available", "[sysmon]") {
  using namespace shelly::sysmon;
  const std::string arc = "name type data\nc_min 4 1048576\nsize 4 3145728\n";
  CHECK(zfs_evictable_kib(arc) == 2048);
  CHECK(zfs_evictable_kib("size 4 100\nc_min 4 200\n") == 0);
  CHECK(with_zfs(Memory{1000, 900}, 500).available_kib == 1000); // Never beyond the total.
}

TEST_CASE("percentages round as std::format does", "[sysmon]") {
  using namespace shelly::sysmon;
  CHECK(format_percent(0.4) == "0 %");
  CHECK(format_percent(12.5) == "12 %");
  CHECK(format_percent(99.5) == "100 %");
  CHECK(format_percent(100.0) == "100 %");
  CHECK(format_number(23.2) == "23");
  CHECK(cpu_tooltip(23.0) == "CPU 23 %");
  CHECK(cpu_tooltip(std::nullopt) == "CPU");
}

TEST_CASE("temperatures", "[sysmon]") {
  using namespace shelly::sysmon;
  // SYS-05: thousandths of a degree, as hwmon and the thermal zones write them.
  CHECK(*parse_millidegrees("44000\n") == Approx(44.0));
  CHECK(*parse_millidegrees("47875") == Approx(47.875));
  CHECK_FALSE(parse_millidegrees("0\n")); // A sensor without a value.
  CHECK_FALSE(parse_millidegrees("-128000\n"));
  CHECK_FALSE(parse_millidegrees("200000\n")); // Not a temperature a CPU survives.
  CHECK_FALSE(parse_millidegrees(""));
  CHECK_FALSE(parse_millidegrees("n/a\n"));

  CHECK(format_temperature(44.0) == "44 °C");
  CHECK(format_temperature(47.875) == "48 °C");
  CHECK(format_temperature(62.5) == "62 °C"); // Rounded as the percentages are.
  CHECK(format_degrees(47.875) == "48°");

  // SYS-04: the tooltip carries both values, the temperature where there is a sensor.
  CHECK(cpu_tooltip(23.0, 48.2) == "CPU 23 %, 48 °C");
  CHECK(cpu_tooltip(std::nullopt, 48.2) == "CPU 48 °C"); // Before the first usage.
  CHECK(cpu_tooltip(23.0, std::nullopt) == "CPU 23 %");

  // The reference's thresholds for its temperature stats.
  CHECK(tint(55.0, kCpuTemperatureActivity, kCpuTemperatureCritical) == 0.0);
  CHECK(tint(85.0, kCpuTemperatureActivity, kCpuTemperatureCritical) == 1.0);
}

TEST_CASE("the sensor that stands for the CPU", "[sysmon]") {
  using namespace shelly::sysmon;
  // SYS-05, an Intel laptop: the package, not a core, a disk or the mainboard.
  const std::vector<Sensor> intel = {
      {"acpitz", "", "/hwmon1/temp1_input"},         {"nvme", "Composite", "/hwmon3/temp1_input"},
      {"coretemp", "Core 0", "/hwmon6/temp2_input"}, {"coretemp", "Package id 0", "/hwmon6/temp1_input"},
      {"x86_pkg_temp", "", "/thermal_zone6/temp"},
  };
  CHECK(choose_cpu_sensor(intel) == 3);

  // AMD: Tctl before Tdie before the chip's other inputs.
  const std::vector<Sensor> amd = {
      {"amdgpu", "edge", "/a"}, {"k10temp", "Tccd1", "/b"}, {"k10temp", "Tdie", "/c"}, {"k10temp", "Tctl", "/d"}
  };
  CHECK(choose_cpu_sensor(amd) == 3);
  CHECK(choose_cpu_sensor({{"k10temp", "Tccd1", "/b"}, {"k10temp", "Tdie", "/c"}}) == 1);
  CHECK(choose_cpu_sensor({{"zenpower", "", "/a"}, {"acpitz", "", "/b"}}) == 0);

  // A core when the package has no sensor of its own; the first of equals.
  CHECK(choose_cpu_sensor({{"coretemp", "Core 0", "/a"}, {"coretemp", "Core 1", "/b"}}) == 0);
  // Then an ARM SoC's zone, the x86 package zone, and at last ACPI's.
  CHECK(choose_cpu_sensor({{"acpitz", "", "/a"}, {"x86_pkg_temp", "", "/b"}, {"cpu_thermal", "", "/c"}}) == 2);
  CHECK(choose_cpu_sensor({{"acpitz", "", "/a"}, {"x86_pkg_temp", "", "/b"}}) == 1);
  CHECK(choose_cpu_sensor({{"iwlwifi_1", "", "/a"}, {"acpitz", "", "/b"}}) == 1);

  // SYS-06: nothing that speaks for the CPU.
  CHECK_FALSE(choose_cpu_sensor({{"nvme", "Composite", "/a"}, {"iwlwifi_1", "", "/b"}, {"BAT1", "", "/c"}}));
  CHECK_FALSE(choose_cpu_sensor({}));
}

TEST_CASE("memory in use, as an amount", "[sysmon]") {
  using namespace shelly::sysmon;
  // RAM-02: the same figure the tooltip gives.
  const Memory memory{16252948, 9752948};
  CHECK(format_used(memory) == "6.2 GiB");
  CHECK(format_used_number(memory) == "6.2");
  CHECK(ram_tooltip(memory) == "RAM 6.2 of 15.5 GiB (40 %)");
  CHECK(format_used(Memory{16252948, 15452948}) == "0.8 GiB"); // Always GiB, as the tooltip.
  CHECK(format_used(Memory{67108864, 33554432}) == "32.0 GiB");
}

TEST_CASE("how full a filesystem is", "[sysmon]") {
  using namespace shelly::sysmon;
  // DISK-10: 4 KiB blocks; a 234 GiB ext4 with 5 % kept back for root, as df shows it
  // ("234G 74G 148G 34%").
  const auto disk = disk_from_blocks(4096, 61'255'492, 41'860'000, 38'740'000);
  REQUIRE(disk);
  CHECK(disk->total == 61'255'492ull * 4096);
  CHECK(disk->used() == (61'255'492ull - 41'860'000ull) * 4096);
  // Of what is used and what the user can still fill, not of the whole: root's share
  // is out of reach.
  CHECK(disk->percent() == Approx(100.0 * 19'395'492 / (19'395'492 + 38'740'000)));
  CHECK(format_percent(disk->percent()) == "33 %");

  // Full for the user at 100 %, though blocks are still free for root.
  const auto full = disk_from_blocks(4096, 1000, 50, 0);
  REQUIRE(full);
  CHECK(full->percent() == Approx(100.0));
  CHECK(disk_from_blocks(4096, 1000, 1000, 1000)->percent() == Approx(0.0));
  // A filesystem that offers more than is free is not believed.
  CHECK(disk_from_blocks(4096, 1000, 400, 900)->available == 400ull * 4096);

  // No size (procfs and the like), no block size, or more free than there is.
  CHECK_FALSE(disk_from_blocks(4096, 0, 0, 0));
  CHECK_FALSE(disk_from_blocks(0, 1000, 500, 500));
  CHECK_FALSE(disk_from_blocks(4096, 1000, 1001, 900));
}

TEST_CASE("the space in use, as an amount", "[sysmon]") {
  using namespace shelly::sysmon;
  constexpr std::uint64_t kGib = 1024ull * 1024 * 1024;
  const auto of = [](std::uint64_t total, std::uint64_t used) { return Disk{total, total - used, total - used}; };

  // DISK-02: one decimal while the number is short, none from 100 on.
  CHECK(format_disk_used(of(234 * kGib, 74 * kGib + kGib / 10)) == "74.1 GiB");
  CHECK(format_disk_used_number(of(234 * kGib, 74 * kGib + kGib / 10)) == "74.1");
  CHECK(format_disk_used(of(500 * kGib, 118 * kGib + kGib / 2)) == "118 GiB"); // 118.5 rounds to even.
  CHECK(format_disk_used(of(500 * kGib, 99 * kGib + 99 * (kGib / 100))) == "100 GiB");
  CHECK(format_disk_used(of(500 * kGib, 5 * kGib)) == "5.0 GiB");
  // The unit follows the size.
  CHECK(format_disk_used(of(4096 * kGib, 1536 * kGib)) == "1.5 TiB");
  CHECK(format_disk_used(of(8 * kGib, kGib / 2)) == "512 MiB");
  CHECK(format_disk_used(of(8 * kGib, 0)) == "0 MiB");

  // SYS-04: both values, the two sizes in the unit of the whole.
  CHECK(disk_tooltip(of(234 * kGib, 74 * kGib + kGib / 10)) == "Disk 74.1 of 234 GiB (32 %)");
  CHECK(disk_tooltip(of(2048 * kGib, 512 * kGib)) == "Disk 0.5 of 2.0 TiB (25 %)");
  CHECK(disk_tooltip(of(64 * kGib, kGib / 2)) == "Disk 0.5 of 64.0 GiB (1 %)");
  CHECK(disk_tooltip(std::nullopt) == "Disk");

  // The reference's thresholds for a disk: nothing up to 80 %, all of it from 95 %.
  CHECK(tint(80.0, kDiskActivity, kDiskCritical) == 0.0);
  CHECK(tint(85.0, kDiskActivity, kDiskCritical) == Approx(0.5));
  CHECK(tint(95.0, kDiskActivity, kDiskCritical) == 1.0);
}

TEST_CASE("the CPU and RAM tint", "[sysmon]") {
  using namespace shelly::sysmon;
  CHECK(tint(40.0, kCpuActivity, kCpuCritical) == 0.0);
  CHECK(tint(50.0, kCpuActivity, kCpuCritical) == 0.0);
  CHECK(tint(50.1, kCpuActivity, kCpuCritical) == Approx(0.25).margin(0.01));
  CHECK(tint(90.0, kCpuActivity, kCpuCritical) == 1.0);
  CHECK(tint(95.0, kRamActivity, 0.0) == 0.0); // A critical of 0 turns it off.
}

// ---- Audio (docs/parity/audio.md) -----------------------------------------------------------------

TEST_CASE("audio glyphs at their boundaries", "[audio]") {
  using namespace shelly::audio;
  CHECK(output_glyph(0.004, false) == glyph("volume-off"));
  CHECK(output_glyph(0.006, false) == glyph("volume-2"));
  CHECK(output_glyph(0.399, false) == glyph("volume-2"));
  CHECK(output_glyph(0.4, false) == glyph("volume"));
  CHECK(output_glyph(0.8, true) == glyph("volume-off"));
  CHECK(input_glyph(0.5, false) == glyph("microphone"));
  CHECK(input_glyph(0.5, true) == glyph("microphone-off"));
  CHECK(percent(0.399) == 40);
  CHECK(percent(-0.1) == 0);
}

TEST_CASE("headphones show a headset (AUD-05)", "[audio]") {
  using namespace shelly::audio;
  CHECK(output_glyph(0.2, false, true) == glyph("headset"));
  CHECK(output_glyph(0.8, false, true) == glyph("headset"));
  CHECK(output_glyph(0.8, true, true) == glyph("headset-off"));
  CHECK(output_glyph(0.004, false, true) == glyph("headset-off"));

  // What PipeWire reported on the owner's laptop: Bluetooth earbuds, and the built-in card
  // on its speakers and on the jack.
  CHECK(is_headphones("headphone", "headphones", "headphone-output"));
  CHECK_FALSE(is_headphones("internal", "speaker", "analog-output-speaker"));
  CHECK(is_headphones("internal", "headphones", "analog-output-headphones"));
  CHECK_FALSE(is_headphones("internal", "hdmi", "hdmi-output-0"));
  // A headset, wired or Bluetooth (headset or hands-free profile), and a USB headset whose
  // card names no port type.
  CHECK(is_headphones("internal", "headset", "analog-output-headset"));
  CHECK(is_headphones("hands-free", "handsfree", "handsfree-output"));
  CHECK(is_headphones("headset", "", "analog-output"));
  // A UCM card's route, untyped.
  CHECK(is_headphones("internal", "", "[Out] Headphones"));
  CHECK_FALSE(is_headphones("internal", "", "[Out] Speaker"));
  // Bluetooth speakers are speakers; no device at all is no headphones.
  CHECK_FALSE(is_headphones("speaker", "speaker", "speaker-output"));
  CHECK_FALSE(is_headphones("", "", ""));
}

TEST_CASE("scrolling the volume", "[audio]") {
  using namespace shelly::audio;
  CHECK(scroll_target(0.53, 1) == Approx(0.58)); // Not snapped to fives.
  CHECK(scroll_target(0.98, 1) == Approx(1.0));  // AUD-02: capped at 100 %.
  CHECK(scroll_target(1.3, 1) == Approx(1.3));   // Up never lowers a level set elsewhere.
  CHECK(scroll_target(1.3, -1) == Approx(1.0));
  CHECK(scroll_target(0.02, -1) == Approx(0.0));
  CHECK(scroll_target(0.5, -2) == Approx(0.4));
}

TEST_CASE("audio device names and the tooltip", "[audio]") {
  using namespace shelly::audio;
  CHECK(device_label("Speakers", "nick", "alsa_output.x") == "Speakers");
  CHECK(device_label("", "nick", "alsa_output.x") == "nick");
  CHECK(device_label("", "", "alsa_output.x") == "alsa_output.x");
  CHECK(output_tooltip(true, "Speakers", 0.42, false) == "Speakers · 42 %");
  CHECK(output_tooltip(true, "Speakers", 0.42, true) == "Speakers · Muted");
  CHECK(output_tooltip(false, "", 0.0, false) == "No output device");
}

// ---- Battery (docs/parity/battery.md) -------------------------------------------------------------

TEST_CASE("battery glyphs", "[battery]") {
  using namespace shelly::battery;
  CHECK(glyph(std::nullopt) == ::glyph("plug")); // BAT-05.
  CHECK(glyph(Battery{50, State::Charging, 0, 0}) == ::glyph("battery-charging"));
  CHECK(glyph(Battery{100, State::FullyCharged, 0, 0}) == ::glyph("battery-charging-2"));
  CHECK(glyph(Battery{80, State::PendingCharge, 0, 0}) == ::glyph("battery-charging-2"));
  CHECK(glyph(Battery{0, State::Unknown, 0, 0}) == ::glyph("battery-exclamation"));
  CHECK(glyph(Battery{85.0, State::Discharging, 0, 0}) == ::glyph("battery-4"));
  CHECK(glyph(Battery{84.9, State::Discharging, 0, 0}) == ::glyph("battery-3"));
  CHECK(glyph(Battery{9.6, State::Discharging, 0, 0}) == ::glyph("battery"));
  CHECK(glyph(Battery{10.4, State::Discharging, 0, 0}) == ::glyph("battery-1"));
}

TEST_CASE("the low battery warning", "[battery]") {
  using namespace shelly::battery;
  CHECK(is_low(Battery{9.6, State::Discharging, 0, 0})); // Rounded to 10: at the threshold.
  CHECK_FALSE(is_low(Battery{10.6, State::Discharging, 0, 0}));
  CHECK_FALSE(is_low(Battery{5, State::Charging, 0, 0}));
  CHECK(is_low(Battery{5, State::Unknown, 0, 0}));
}

TEST_CASE("battery state and time", "[battery]") {
  using namespace shelly::battery;
  CHECK(format_duration(30) == "<1 min");
  CHECK(format_duration(42 * 60) == "42 min");
  CHECK(format_duration(3 * 3600) == "3 h");
  CHECK(format_duration(3 * 3600 + 10 * 60 + 59) == "3 h 10 min");
  CHECK(state_text(Battery{40, State::Charging, 0, 42 * 60}) == "Charging, 42 min until full");
  CHECK(state_text(Battery{40, State::Charging, 0, 0}) == "Charging");
  CHECK(state_text(Battery{40, State::Discharging, 11400, 0}) == "3 h 10 min remaining");
  CHECK(state_text(Battery{100, State::FullyCharged, 0, 0}) == "Fully charged");
  CHECK(state_text(Battery{50, State::Unknown, 0, 0}).empty());
  CHECK(tooltip(Battery{87, State::Discharging, 11400, 0}) == "Battery 87 % · 3 h 10 min remaining");
  CHECK(tooltip(std::nullopt) == "Mains power");
  CHECK(state_from_upower(9) == State::Unknown);
}

TEST_CASE("missing battery times are estimated", "[battery]") {
  using namespace shelly::battery;
  const Battery empty = with_estimates(Battery{50, State::Discharging, 0, 0}, Energy{20.0, 40.0, 10.0});
  CHECK(empty.seconds_to_empty == 7200);
  const Battery full = with_estimates(Battery{50, State::Charging, 0, 0}, Energy{20.0, 40.0, 10.0});
  CHECK(full.seconds_to_full == 7200);
  CHECK(with_estimates(Battery{50, State::Discharging, 0, 0}, Energy{20.0, 40.0, 0.0}).seconds_to_empty == 0);
}

TEST_CASE("battery health", "[battery]") {
  using namespace shelly::battery;
  CHECK(health(92.0, 52.3, 57.0)->percent == Approx(92.0)); // UPower's Capacity first.
  CHECK(health(0.0, 52.3, 57.0)->percent == Approx(91.75).margin(0.01));
  CHECK(health(0.0, 60.0, 57.0)->percent == Approx(100.0)); // A re-learned charge above design.
  CHECK_FALSE(health(0.0, 0.0, 57.0));
  CHECK(health_detail(*health(92.0, 52.3, 57.0)) == "52.3 Wh of 57.0 Wh design");
  CHECK(health_detail(*health(92.0, 0.0, 0.0)).empty());
}

TEST_CASE("a brightness step always moves", "[battery]") {
  using namespace shelly::battery;
  CHECK(brightness_step(5, 10, -1, 0.0) == 4); // The reference stalls here.
  CHECK(brightness_step(3, 7, 1, 0.0) == 4);
  CHECK(brightness_step(128, 255, 1, 0.0) == 141);
  CHECK(brightness_step(255, 255, 1, 0.0) == 255);
  CHECK(brightness_step(0, 255, -1, 0.0) == 0);
  CHECK(brightness_step(30, 255, -2, 0.1) == 26); // Never under the floor.
}

TEST_CASE("refresh rates at the current size", "[battery]") {
  using namespace shelly::battery;
  const std::vector<Mode> modes = {
      {2560, 1440, 59951}, {2560, 1440, 60000}, {2560, 1440, 143998},
      {1920, 1080, 60000}, {2560, 1440, 0},     {2560, 1440, 60000},
  };
  const auto choices = rate_choices(modes, 1);
  REQUIRE(choices.size() == 3);
  CHECK(choices[0].label == "59.95 Hz");
  CHECK(choices[1].label == "60.00 Hz");
  CHECK(choices[1].current);
  CHECK(choices[1].mode_index == 1);
  CHECK(choices[2].label == "144 Hz");
  CHECK(rate_choices(modes, 99).empty());
}

// ---- Network (docs/parity/network.md) -------------------------------------------------------------

TEST_CASE("access point security", "[network]") {
  using namespace shelly::network;
  AccessPoint ap;
  apply_security(ap, 0, 0);
  CHECK_FALSE(ap.secured);
  apply_security(ap, 0, kKeyPsk);
  CHECK(ap.key_management == "wpa-psk");
  apply_security(ap, 0, kKeyPsk | kKeySae);
  CHECK(ap.key_management == "sae"); // A WPA2/WPA3 transition network is joined as SAE.
  apply_security(ap, 0, kKeyOwe);
  CHECK(ap.key_management == "owe");
  CHECK_FALSE(ap.needs_credentials());
  apply_security(ap, 0, kKeyOwe | kKeyPsk);
  CHECK(ap.key_management == "wpa-psk");
  apply_security(ap, 0, kKey8021x);
  CHECK(ap.enterprise());
  apply_security(ap, 0, kKeySuiteB192 | kKey8021x);
  CHECK(ap.key_management == "wpa-eap-suite-b-192");
  apply_security(ap, 0x2, 0);
  CHECK(ap.key_management == "wpa-psk"); // WPA1 only.
}

TEST_CASE("access points merge by SSID", "[network]") {
  using namespace shelly::network;
  std::vector<AccessPoint> list;
  merge(list, AccessPoint{"home", "/ap/1", "/dev/1", 40, true, "wpa-psk", false, false});
  merge(list, AccessPoint{"home", "/ap/2", "/dev/1", 70, true, "wpa-psk", false, false});
  REQUIRE(list.size() == 1);
  CHECK(list[0].path == "/ap/2"); // The strongest.
  merge(list, AccessPoint{"home", "/ap/3", "/dev/1", 20, true, "wpa-psk", true, false});
  CHECK(list[0].path == "/ap/3"); // The active one, though weaker.
  merge(list, AccessPoint{"home", "/ap/4", "/dev/1", 90, true, "wpa-psk", false, false});
  CHECK(list[0].path == "/ap/3");
  merge(list, AccessPoint{"cafe", "/ap/5", "/dev/1", 50, false, "", false, false});
  CHECK(list.size() == 2);
}

TEST_CASE("the network glyph", "[network]") {
  using namespace shelly::network;
  State state;
  state.available = true;
  state.has_wifi_device = true;
  CHECK(glyph(state) == ::glyph("wifi-off")); // Radio off.
  state.wireless_enabled = true;
  CHECK(glyph(state) == ::glyph("wifi-question")); // Nothing connected.
  state.kind = Kind::Wireless;
  state.resolving = true;
  CHECK(glyph(state) == ::glyph("wifi-exclamation"));
  state.resolving = false;
  state.connected = true;
  state.strength = 80;
  CHECK(glyph(state) == ::glyph("wifi"));
  state.strength = 14;
  CHECK(glyph(state) == ::glyph("wifi-0"));
  state.kind = Kind::Wired;
  CHECK(glyph(state) == ::glyph("ethernet"));
  state.connected = false;
  state.resolving = true;
  bool spinner = false;
  CHECK(glyph(state, &spinner) == ::glyph("ethernet-off"));
  CHECK(spinner);
  State wired_only;
  wired_only.available = true;
  CHECK(glyph(wired_only) == ::glyph("ethernet-off")); // No Wi-Fi device (D131).
}

TEST_CASE("network label, band and tooltip", "[network]") {
  using namespace shelly::network;
  State state;
  state.available = true;
  state.has_wifi_device = true;
  state.wireless_enabled = true;
  state.kind = Kind::Wireless;
  state.connected = true;
  state.ssid = "home";
  state.strength = 72;
  state.frequency_mhz = 5180;
  state.ipv4 = "192.168.1.20";
  CHECK(label(state) == "home");
  CHECK(tooltip(state) == "home · 72 % · 5 GHz · 192.168.1.20");
  state.kind = Kind::Wired;
  CHECK(label(state) == "Ethernet"); // NET-01, D56.
  CHECK(band(2412) == "2.4 GHz");
  CHECK(band(6115) == "6 GHz");
  CHECK(band(0).empty());
  State off;
  CHECK(tooltip(off) == "Network service unavailable");
  CHECK(display_ssid(std::string{"caf\xE9", 4}) == "caf\xEF\xBF\xBD"); // Not UTF-8: made valid.
}

TEST_CASE("network failure texts", "[network]") {
  using namespace shelly::network;
  CHECK(failure_text(7) == "The password was rejected or not provided.");
  CHECK(failure_text(53) == "The network is no longer in range.");
  CHECK(failure_text(17) == "Connected to the network but could not get an IP address.");
  CHECK(failure_text(999) == "NetworkManager could not complete the connection.");
  CHECK(
      request_error_text("org.freedesktop.NetworkManager.PermissionDenied", "x", false).starts_with("Not authorized")
  );
  CHECK(request_error_text("", "", true).starts_with("NetworkManager did not answer"));
  CHECK(request_error_text("org.example.Other", "Something broke", false) == "Something broke");
}

TEST_CASE("the 802.1X form", "[network]") {
  using namespace shelly::network;
  Enterprise form;
  CHECK(validate(form, "secret") == "Enter the identity your organization issued you.");
  form.identity = "me";
  CHECK(validate(form, "") == "Enter your password.");
  form.inner = "pap";
  CHECK(validate(form, "secret") == "PEAP requires MSCHAPv2 inner authentication.");
  form.eap = "ttls";
  form.ca_certificate = "certs/ca.pem";
  CHECK(validate(form, "secret") == "The certificate path must be absolute, starting with /.");
  form.ca_certificate = "/etc/ssl/ca.pem";
  CHECK(validate(form, "secret").empty());
}

TEST_CASE("the Wi-Fi list order does not follow every percent", "[network]") {
  using namespace shelly::network;
  const AccessPoint a{"alpha", "", "", 61, false, "", false, false};
  const AccessPoint b{"beta", "", "", 79, false, "", false, false};
  CHECK(panel_before(a, b)); // Same level (3): by name.
  const AccessPoint c{"gamma", "", "", 81, false, "", false, false};
  CHECK(panel_before(c, a)); // A stronger level first.
}

// ---- Bluetooth (docs/parity/bluetooth.md) ---------------------------------------------------------

TEST_CASE("Bluetooth device kinds", "[bluetooth]") {
  using namespace shelly::bluetooth;
  CHECK(kind_of("audio-headset", 0) == Kind::Headset);
  CHECK(kind_of("input-gaming", 0) == Kind::Gamepad);
  CHECK(kind_of("", 0x240404) == Kind::Headset);  // Audio/video, wearable headset.
  CHECK(kind_of("", 0x000540) == Kind::Keyboard); // Peripheral, keyboard bit.
  CHECK(kind_of("", 0x000580) == Kind::Mouse);    // Peripheral, pointer bit.
  CHECK(kind_of("", 0x000508) == Kind::Gamepad);  // Peripheral, gamepad (D134).
  CHECK(kind_of("", 0x00010C) == Kind::Computer);
  CHECK(kind_of("whatever", 0) == Kind::Unknown);
  CHECK(glyph_of(Kind::Keyboard) == ::glyph("bluetooth")); // The reference's choice.
  CHECK(glyph_of(Kind::Mouse) == ::glyph("mouse-2"));
}

TEST_CASE("Bluetooth signal and order", "[bluetooth]") {
  using namespace shelly::bluetooth;
  CHECK(signal_percent(-40) == 100);
  CHECK(signal_percent(-100) == 0);
  CHECK(signal_percent(-120) == 0);
  CHECK(signal_percent(-70) == 50);
  CHECK(signal_band(-40) == 4);
  Device near{"/b", "", "beta", Kind::Unknown, false, false, false, false, -45, std::nullopt};
  Device far{"/a", "", "alpha", Kind::Unknown, false, false, false, false, -95, std::nullopt};
  Device silent{"/c", "", "aardvark", Kind::Unknown, false, false, false, false, std::nullopt, std::nullopt};
  CHECK(panel_before(near, far));   // Stronger first among available ones.
  CHECK(panel_before(far, silent)); // A signal before none.
  near.paired = far.paired = true;
  CHECK(panel_before(far, near)); // Paired ones by name.
  CHECK(group_of(near) == Group::Paired);
}

TEST_CASE("the Bluetooth tooltip", "[bluetooth]") {
  using namespace shelly::bluetooth;
  Adapter adapter;
  adapter.present = true;
  CHECK(tooltip(adapter, {}) == "Bluetooth off");
  adapter.blocked = true;
  CHECK(tooltip(adapter, {}) == "Bluetooth blocked");
  adapter.powered = true;
  CHECK(tooltip(adapter, {}) == "Bluetooth on, no devices connected");
  Device headset{"/h", "", "Headset", Kind::Headset, true, true, true, false, std::nullopt, 87};
  CHECK(tooltip(adapter, {headset}) == "Bluetooth on, 1 device connected\nHeadset · 87 %");
  CHECK(widget_glyph(adapter, 1) == ::glyph("bluetooth-connected"));
  adapter.powered = false;
  CHECK(widget_glyph(adapter, 1) == ::glyph("bluetooth-off"));
}

TEST_CASE("pairing codes and service names", "[bluetooth]") {
  using namespace shelly::bluetooth;
  CHECK(format_passkey(42) == "000042");
  CHECK(parse_passkey("123456") == 123456U);
  CHECK_FALSE(parse_passkey("12a456"));
  CHECK_FALSE(parse_passkey("1234567"));
  CHECK(uuid_short_id("0000110b-0000-1000-8000-00805f9b34fb") == 0x110B);
  CHECK(uuid_short_id("110B") == 0x110B);
  CHECK_FALSE(uuid_short_id("0001110b-0000-1000-8000-00805f9b34fb"));
  CHECK(service_label("0000110B-0000-1000-8000-00805F9B34FB") == "Audio Sink");
  CHECK(service_label("0000ffff-0000-1000-8000-00805f9b34fb") == "0xffff");
  CHECK(service_label("6E400001-B5A3-F393-E0A9-E50E24DCCA9E") == "Nordic UART");
  CHECK(service_label("").empty());
}
