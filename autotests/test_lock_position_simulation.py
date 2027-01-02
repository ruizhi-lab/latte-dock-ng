#!/usr/bin/env python3
"""Check the parsers and safety guards of scripts/test-lock-position-simulation.py.

The simulation itself needs kwin_wayland, dbus-run-session, qdbus6 and a dock
binary, so ctest cannot run it. These cases cover what it decides from and what
keeps it off the desktop: position/move log parsers, window token extraction,
position tolerance, PlasmaWindowManagement denial detection, exact run-marker
matching, private-bus guards, isolated data directory ordering, layout seed
integrity and desktop file Exec/interface generation. Nothing here needs D-Bus,
KWin or the Python dbus module.
"""

import importlib.util
import os
from pathlib import Path
import re
import shutil
import stat
import subprocess
import sys
import tempfile
import unittest


sys.dont_write_bytecode = True

SCRIPT = Path(__file__).resolve().parents[1] / "scripts/test-lock-position-simulation.py"


def load_script():
    spec = importlib.util.spec_from_file_location("lock_position_simulation", SCRIPT)
    module = importlib.util.module_from_spec(spec)
    # dataclasses look the defining module up in sys.modules.
    sys.modules[spec.name] = module
    spec.loader.exec_module(module)
    return module


simulation = load_script()

KWIN_POSITION_LOG = """kwin_core: some startup message
js: LATTESIM p1 WIN #view#1 0 696 1920 384
js: LATTESIM p1 WIN #view#12 0 0 64 1080
js: LATTESIM p1 END
js: LATTESIM p2 WIN #view#1 -1920 400 60 800
js: LATTESIM p2 WIN #view#10 150 696 1920 384
js: LATTESIM p2 END
js: LATTESIM p3 WIN #view#1 0 696 1920 384
"""

KWIN_MOVE_LOG = """js: LATTESIM m1 MOVE #view#1 0 696 140 696
js: LATTESIM m1 END
js: LATTESIM m2 NOTFOUND
js: LATTESIM m2 END
js: LATTESIM m3 MOVE #view#12 0 0 0 -90
js: LATTESIM m4 MOVE #view#12 0 0 0 -90
js: LATTESIM m4 END
"""

KWIN_DENIAL_LOG = """kwin_core: Interface "org_kde_plasma_activation_feedback" not in X-KDE-Wayland-Interfaces of "/tmp/dock"
kwin_core: Interface "kde_lockscreen_overlay_v1" not in X-KDE-Wayland-Interfaces of "/tmp/dock"
kwin_core: Interface "org_kde_kwin_fake_input" not in X-KDE-Wayland-Interfaces of "/tmp/dock"
"""

KWIN_WMP_DENIAL = (
    'kwin_core: Interface "org_kde_plasma_window_management" not in '
    'X-KDE-Wayland-Interfaces of "/tmp/dock"\n'
)


def run_script(*args):
    return subprocess.run([sys.executable, "-I", str(SCRIPT), *args], capture_output=True, text=True, timeout=30)


class PositionParserTest(unittest.TestCase):
    def test_complete_listing_returns_keyed_positions(self):
        parsed = simulation.parse_window_positions(KWIN_POSITION_LOG, "p1")
        self.assertEqual(
            parsed,
            {"#view#1": simulation.RectPos(0, 696, 1920, 384), "#view#12": simulation.RectPos(0, 0, 64, 1080)},
        )

    def test_view_1_and_view_12_are_separate_keys_and_negative_coords_kept(self):
        parsed = simulation.parse_window_positions(KWIN_POSITION_LOG, "p2")
        self.assertEqual(parsed["#view#1"], simulation.RectPos(-1920, 400, 60, 800))
        self.assertEqual(parsed["#view#10"], simulation.RectPos(150, 696, 1920, 384))
        self.assertNotIn("#view#1 — extra", parsed)

    def test_unfinished_or_missing_tag_returns_none(self):
        self.assertIsNone(simulation.parse_window_positions(KWIN_POSITION_LOG, "p3"))
        self.assertIsNone(simulation.parse_window_positions(KWIN_POSITION_LOG, "p99"))

    def test_dock_main_window_token_extraction(self):
        self.assertEqual(simulation.is_dock_main_window("#view#1 — Latte Dock NG"), "#view#1")
        self.assertEqual(simulation.is_dock_main_window("#view#12 — Latte Dock NG"), "#view#12")
        self.assertEqual(simulation.is_dock_main_window("#view#3"), "#view#3")
        self.assertIsNone(simulation.is_dock_main_window("#subwindow#1 — Latte Dock NG"))
        self.assertIsNone(simulation.is_dock_main_window("#view#x — broken"))
        self.assertIsNone(simulation.is_dock_main_window(""))

    def test_position_within_tolerance_bounds(self):
        base = (100, 696)
        self.assertTrue(simulation.position_within((100, 696), base, 0))
        self.assertFalse(simulation.position_within((101, 696), base, 0))
        self.assertTrue(simulation.position_within((101, 695), base, 1))
        self.assertTrue(simulation.position_within((99, 697), base, 1))
        self.assertFalse(simulation.position_within((102, 696), base, 1))
        self.assertFalse(simulation.position_within((100, 694), base, 1))
        neg = (-1920, -50)
        self.assertTrue(simulation.position_within((-1921, -51), neg, 1))
        self.assertTrue(simulation.on_screen_rect(simulation.RectPos(0, 696, 1920, 384)))
        self.assertFalse(simulation.on_screen_rect(simulation.RectPos(-9999, -9303, 1920, 384)))
        self.assertFalse(simulation.on_screen_rect(simulation.RectPos(0, 696, 0, 384)))
        self.assertFalse(simulation.on_screen_rect(simulation.RectPos(1920, 0, 50, 50)))


class MoveParserTest(unittest.TestCase):
    def test_move_parsed_only_when_finished_and_matching_key(self):
        self.assertEqual(simulation.parse_move(KWIN_MOVE_LOG, "m1", "#view#1"), ((0, 696), (140, 696)))
        self.assertIsNone(simulation.parse_move(KWIN_MOVE_LOG, "m1", "#view#12"))
        self.assertIsNone(simulation.parse_move(KWIN_MOVE_LOG, "m1", "#view#10"))

    def test_notfound_or_unfinished_move_returns_none(self):
        self.assertIsNone(simulation.parse_move(KWIN_MOVE_LOG, "m2", "#view#1"))
        self.assertIsNone(simulation.parse_move(KWIN_MOVE_LOG, "m3", "#view#12"))
        self.assertEqual(simulation.parse_move(KWIN_MOVE_LOG, "m4", "#view#12"), ((0, 0), (0, -90)))


class PrivilegeAndSafetyTest(unittest.TestCase):
    def test_denial_detection_ignores_unrelated_interfaces(self):
        self.assertFalse(simulation.has_window_management_denial(KWIN_DENIAL_LOG))
        self.assertEqual(len(simulation.denied_wayland_interfaces(KWIN_DENIAL_LOG)), 3)
        combined = KWIN_DENIAL_LOG + KWIN_WMP_DENIAL
        self.assertTrue(simulation.has_window_management_denial(combined))
        self.assertEqual(len(simulation.denied_wayland_interfaces(combined)), 4)

    def test_environ_marker_matches_exact_entry_not_prefix(self):
        marker = simulation.RUN_MARKER
        self.assertTrue(simulation.environ_has_marker(f"PATH=/bin\0{marker}=abc1\0HOME=/x\0".encode(), "abc1"))
        self.assertFalse(simulation.environ_has_marker(f"{marker}=abc12\0".encode(), "abc1"))
        self.assertFalse(simulation.environ_has_marker(f"{marker}=abc1\0".encode(), "abc"))
        self.assertFalse(simulation.environ_has_marker(f"OTHER={marker}=abc1\0".encode(), "abc1"))
        self.assertFalse(simulation.environ_has_marker(f"{marker}=abc1\0".encode(), ""))

    def test_require_private_bus_guards_desktop_bus(self):
        valid = {
            "DBUS_SESSION_BUS_ADDRESS": "unix:path=/tmp/sim-bus",
            simulation.PRIVATE_BUS_MARKER: "1",
            simulation.PARENT_BUS_VARIABLE: "unix:path=/tmp/desktop-bus",
        }
        simulation.require_private_bus(valid)
        for broken in (
            {**valid, simulation.PRIVATE_BUS_MARKER: "0"},
            {k: v for k, v in valid.items() if k != simulation.PRIVATE_BUS_MARKER},
            {**valid, "DBUS_SESSION_BUS_ADDRESS": ""},
            {**valid, "DBUS_SESSION_BUS_ADDRESS": "unix:path=/tmp/desktop-bus"},
        ):
            with self.assertRaises(simulation.SetupError):
                simulation.require_private_bus(broken)

    def test_scenario_command_uses_private_bus_config_and_no_replace(self):
        cmd = simulation.scenario_command(
            Path("/tmp/bus.conf"), "edge-nudge", Path("/tmp/home"), Path("/tmp/latte"), Path("/tmp/out"), ["--unprivileged-control"]
        )
        self.assertEqual(cmd[0], "dbus-run-session")
        self.assertIn("--config-file=/tmp/bus.conf", cmd)
        dash = cmd.index("--")
        self.assertEqual(cmd[dash + 2], "-I")
        self.assertIn("--run-scenario", cmd)
        self.assertIn("edge-nudge", cmd)
        self.assertNotIn("--replace", cmd)
        self.assertEqual(cmd[-1], "--unprivileged-control")

    def test_make_runtime_dir_is_private_and_short(self):
        runtime = simulation.make_runtime_dir()
        try:
            mode = stat.S_IMODE(runtime.stat().st_mode)
            self.assertEqual(mode, 0o700)
            self.assertTrue((runtime / "tmp").is_dir())
            self.assertLess(len(str(runtime / simulation.WAYLAND_SOCKET)), 100)
        finally:
            shutil.rmtree(runtime, ignore_errors=True)


class SeedIntegrityTest(unittest.TestCase):
    def test_layout_applet_orders_match_applet_groups(self):
        for scenario in simulation.SCENARIOS:
            text = simulation.build_layout(scenario)
            groups = set(re.findall(r"^\[(.+)\]$", text, flags=re.M))
            self.assertIn("Containments][1", groups)
            for m in re.finditer(r"\[Containments\]\[(\d+)\]\[General\]\n(.*?)(?=\n\[|\Z)", text, flags=re.S):
                cid, body = m.group(1), m.group(2)
                order = re.search(r"^appletOrder=(.+)$", body, flags=re.M).group(1)
                visibility = re.search(r"^visibility=(\d+)$", body, flags=re.M)
                for aid in order.split(";"):
                    if aid:
                        self.assertIn(f"Containments][{cid}][Applets][{aid}", groups)

    def test_dual_layout_has_expected_edges_and_visibility_always_visible(self):
        single = simulation.build_layout("edge-nudge")
        self.assertIn("location=4", single)
        self.assertNotIn("[Containments][12]", single)
        dual = simulation.build_layout("title-prefix-isolation")
        self.assertIn("[Containments][12]", dual)
        self.assertIn("location=4", dual)
        self.assertIn("location=5", dual)
        for line in simulation.build_layout("title-prefix-isolation").splitlines():
            if line.startswith("visibility="):
                self.assertEqual(line, "visibility=0")
        with self.assertRaises(ValueError):
            simulation.build_layout("does-not-exist")

    def test_desktop_file_matches_binary_and_declares_window_management(self):
        binary = Path("/tmp/latte-posim/bin/latte-dock-ng")
        text = simulation.build_desktop_file(binary)
        self.assertIn(f"Exec={binary}\n", text)
        wm_line = re.search(r"^X-KDE-Wayland-Interfaces=(.*)$", text, flags=re.M).group(1)
        self.assertIn("org_kde_plasma_window_management", wm_line.split(","))
        unpriv = simulation.build_desktop_file(binary, privileged=False)
        unpriv_line = re.search(r"^X-KDE-Wayland-Interfaces=(.*)$", unpriv, flags=re.M).group(1)
        self.assertNotIn("org_kde_plasma_window_management", unpriv_line.split(","))

    def test_data_dirs_put_scenario_desktop_home_first_and_dedup(self):
        with tempfile.TemporaryDirectory() as tmp:
            prefix = Path(tmp) / "prefix"
            (prefix / "share").mkdir(parents=True)
            home = Path(tmp) / "home"
            latte = prefix / "bin/latte-dock-ng"
            latte.parent.mkdir(parents=True)
            latte.touch()
            dirs = simulation.simulation_data_dirs(latte, home, f"/usr/share:{home / '.local/share'}").split(":")
            self.assertEqual(dirs[0], str(home / ".local/share"))
            self.assertIn(str(prefix / "share"), dirs)
            self.assertIn("/usr/share", dirs)
            self.assertEqual(len(dirs), len(set(dirs)))

            (prefix / "lib64/qt6/qml").mkdir(parents=True)
            qml_dirs = simulation.prefix_search_paths(latte, ["lib64/qt6/qml", "lib/qt6/qml"], "/usr/lib/qt6/qml").split(":")
            self.assertEqual(qml_dirs[0], str(prefix / "lib64/qt6/qml"))
            self.assertIn("/usr/lib/qt6/qml", qml_dirs)
            self.assertNotIn(str(prefix / "lib/qt6/qml"), qml_dirs)


class CliGuardTest(unittest.TestCase):
    def test_invalid_scenario_rejected_by_argparse(self):
        result = run_script("--scenario", "not-a-scenario")
        self.assertNotEqual(result.returncode, 0)

    def test_negative_control_cannot_mix_with_internal_run_scenario(self):
        result = run_script("--negative-control", "--run-scenario", "edge-nudge")
        self.assertEqual(result.returncode, 2)
        self.assertIn("--negative-control", result.stderr)


    def test_resolve_latte_binary_unwraps_debug_wrapper_to_inner_binary(self):
        with tempfile.TemporaryDirectory() as tmp:
            home = Path(tmp)
            bindir = home / ".local/bin"
            inner = home / ".local/opt/latte-dock-ng-dev/bin/latte-dock-ng"
            bindir.mkdir(parents=True)
            inner.parent.mkdir(parents=True)
            inner.write_text("real binary")
            wrapper = bindir / "latte-dock-ng-dev"
            wrapper.write_text(
                "#!/usr/bin/bash\nsource \"${HOME}/.config/latte-dock-ng/dev-env.sh\"\n"
                "exec \"${HOME}/.local/opt/latte-dock-ng-dev/bin/latte-dock-ng\" \"$@\"\n"
            )
            self.assertEqual(simulation.resolve_latte_binary(wrapper), inner.resolve())
            plain = bindir / "latte-dock-ng"
            plain.write_bytes(b"\x7fELF")
            self.assertEqual(simulation.resolve_latte_binary(plain), plain)
            self.assertEqual(simulation.resolve_latte_binary(bindir / "missing"), bindir / "missing")

    def test_missing_binary_refuses_before_starting_dbus_or_kwin(self):
        with tempfile.TemporaryDirectory() as tmp:
            result = run_script("--work-dir", str(Path(tmp) / "work"), "--scenario", "edge-nudge")
            self.assertEqual(result.returncode, 2)
            self.assertIn("no dock binary", result.stderr)
            self.assertFalse((Path(tmp) / "work/runs").exists())


if __name__ == "__main__":
    unittest.main(verbosity=2)
