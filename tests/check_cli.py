#!/usr/bin/env python3
"""Command-line checks against the built `shelly` binary (CFG-07, IPC-01).

Only the parts that need neither a display nor a running shell: --version,
--check-config, argument errors, and `msg` when no shell is running.

Usage: check_cli.py PATH_TO_SHELLY
"""

from __future__ import annotations

import os
import shutil
import subprocess
import sys
import tempfile
from pathlib import Path

failures: list[str] = []


def run(binary: str, args: list[str], config_home: Path) -> subprocess.CompletedProcess[str]:
    env = dict(os.environ)
    env["XDG_CONFIG_HOME"] = str(config_home)
    # A private, empty session bus address: `msg` must not find a real running shell.
    env["DBUS_SESSION_BUS_ADDRESS"] = "unix:path=/nonexistent/shelly-test-bus"
    return subprocess.run([binary, *args], env=env, capture_output=True, text=True, timeout=30)


def expect(name: str, condition: bool, detail: str) -> None:
    if condition:
        print(f"ok: {name}")
    else:
        failures.append(name)
        print(f"FAIL: {name}\n{detail}")


def describe(result: subprocess.CompletedProcess[str]) -> str:
    return f"  exit {result.returncode}\n  stdout: {result.stdout!r}\n  stderr: {result.stderr!r}"


def main() -> int:
    if len(sys.argv) != 2:
        print(__doc__, file=sys.stderr)
        return 2
    binary = sys.argv[1]

    with tempfile.TemporaryDirectory(prefix="shelly-cli-") as temp:
        home = Path(temp)
        config = home / "shelly" / "config.toml"

        result = run(binary, ["--version"], home)
        expect("--version prints the version", result.returncode == 0 and result.stdout.startswith("shelly "), describe(result))

        result = run(binary, ["--check-config"], home)
        expect(
            "--check-config: a missing file means defaults",
            result.returncode == 0 and "not found" in result.stdout,
            describe(result),
        )

        config.parent.mkdir(parents=True)
        config.write_text('[bar]\nthickness = 40\nposition = "bottom"\n', encoding="utf-8")
        result = run(binary, ["--check-config"], home)
        expect("--check-config: a clean file is OK", result.returncode == 0 and "OK" in result.stdout, describe(result))

        config.write_text(
            '[bar]\nthickness = 100\nposition = "middle"\nnonsense = 1\n\n[widget.workspaces]\ncount = "six"\n',
            encoding="utf-8",
        )
        result = run(binary, ["--check-config"], home)
        out = result.stdout
        expect(
            "--check-config: problems carry line numbers",
            result.returncode == 1
            and f"{config}:2:" in out  # thickness out of range
            and f"{config}:3:" in out  # position not a valid choice
            and f"{config}:4:" in out  # unknown key
            and f"{config}:7:" in out  # wrong type
            and "4 problems" in out,
            describe(result),
        )
        expect(
            "--check-config: says what it did about each problem",
            "above the maximum 64; using 64" in out and "unknown key" in out and "using the default" in out,
            describe(result),
        )

        config.write_text("[bar\nthickness = 40\n", encoding="utf-8")
        result = run(binary, ["--check-config"], home)
        expect(
            "--check-config: a syntax error is reported with its line",
            result.returncode == 1 and f"{config}:1:" in result.stdout and "error: syntax error" in result.stdout,
            describe(result),
        )

        result = run(binary, ["--bogus"], home)
        expect(
            "an unknown argument prints usage and exits 2",
            result.returncode == 2 and "unknown argument" in result.stderr and "Usage:" in result.stderr,
            describe(result),
        )

        result = run(binary, ["msg", "dance"], home)
        expect(
            "an unknown msg command is rejected before anything is sent",
            result.returncode == 2 and "unknown command" in result.stderr,
            describe(result),
        )

        result = run(binary, ["msg", "launcher", "toggle"], home)
        expect(
            "msg without a session bus says the shell is not running",
            result.returncode == 1 and "not running" in result.stderr,
            describe(result),
        )

        # The usual case: a session bus, but no shell on it. `msg` must not become a shell.
        if shutil.which("dbus-run-session"):
            env = dict(os.environ)
            env["XDG_CONFIG_HOME"] = str(home)
            env.pop("DBUS_SESSION_BUS_ADDRESS", None)
            result = subprocess.run(
                ["dbus-run-session", "--", binary, "msg", "lock"], env=env, capture_output=True, text=True, timeout=30
            )
            expect(
                "msg on a bus without a shell says so and does not start one",
                result.returncode == 1 and "not running" in result.stderr,
                describe(result),
            )
        else:
            print("skipped: dbus-run-session not found")

    if failures:
        print(f"\n{len(failures)} check(s) failed")
        return 1
    return 0


if __name__ == "__main__":
    sys.exit(main())
