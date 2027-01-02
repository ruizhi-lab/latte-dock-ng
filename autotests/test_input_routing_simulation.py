#!/usr/bin/env python3
"""Check parsers, classifiers and safety guards of scripts/test-input-routing-simulation.py.

Needs no KWin, no fake-input helpers and no D-Bus. Covers probe item/popup/event
parsers, launcher vs context-menu vs tooltip popup classification, probe click
proximity counting, layout appletOrder parsing and relative order comparison,
item-aware point selection, Qt popup/tooltip type constants, Linux button codes,
fake-input/dock desktop file privilege declarations and private bus/run-marker
guards.
"""

import importlib.util
from pathlib import Path
import subprocess
import sys
import tempfile
import unittest

sys.dont_write_bytecode = True

SCRIPT = Path(__file__).resolve().parents[1] / "scripts/test-input-routing-simulation.py"


def load_script():
    spec = importlib.util.spec_from_file_location("input_routing_simulation", SCRIPT)
    module = importlib.util.module_from_spec(spec)
    sys.modules[spec.name] = module
    spec.loader.exec_module(module)
    return module


simulation = load_script()

ITEMS_TEXT = """WIN #view#1 inEdit=0 bp=0 pos=0,696 size=1920x384 fgp=0
ITEM win=#view#1 id=21 plugin=org.kde.plasma.kickerdash gx=230.0 gy=1025.5 w=76.0 h=103.0 canSort=1 isDrag=0
ITEM win=#view#1 id=22 plugin=org.kde.latte.separator gx=272.0 gy=1025.5 w=5.0 h=103.0 canSort=0 isDrag=0
ITEM win=#view#1 id=23 plugin=org.kde.latte.plasmoid gx=650.0 gy=1025.5 w=700.0 h=103.0 canSort=0 isDrag=0
ITEM win=#view#1 id=24 plugin=org.kde.plasma.trash gx=1080.0 gy=1025.5 w=74.0 h=103.0 canSort=1 isDrag=0
"""

POPUP_TOOLTIP = [
    {"cls": "PlasmaQuick::Dialog", "type": 13, "w": 300, "h": 90},
]
POPUP_LAUNCHER = [
    {"cls": "DashboardRepresentation_QMLTYPE_394", "type": 1, "w": 1280, "h": 800},
]
POPUP_MENU_QWIDGET = [
    {"cls": "QWidgetWindow", "type": 9, "w": 220, "h": 380},
]
POPUP_MENU_DIALOG = [
    {"cls": "PlasmaQuick::Dialog", "type": 9, "w": 260, "h": 340},
]


class ItemParserTest(unittest.TestCase):
    def test_parse_windows_and_items(self):
        wins, items = simulation.parse_probe_items(ITEMS_TEXT)
        self.assertIn("#view#1", wins)
        self.assertFalse(wins["#view#1"].in_edit)
        self.assertEqual(wins["#view#1"].fgp, 0)
        self.assertEqual(len(items), 4)
        self.assertTrue(items[21].can_sort)
        self.assertFalse(items[23].can_sort)
        self.assertEqual(items[24].plugin, "org.kde.plasma.trash")

    def test_item_box_centers_on_gx_gy(self):
        _, items = simulation.parse_probe_items(ITEMS_TEXT)
        bx, by, bw, bh = simulation.item_box(items[21])
        self.assertAlmostEqual(bx + bw / 2, items[21].gx)
        self.assertAlmostEqual(by + bh / 2, items[21].gy)


class PopupClassifierTest(unittest.TestCase):
    def test_constants_match_qt(self):
        self.assertEqual(simulation.BTN_LEFT, 272)
        self.assertEqual(simulation.BTN_RIGHT, 273)
        self.assertEqual(simulation.BTN_MIDDLE, 274)
        self.assertEqual(simulation.POPUP_TYPE, 9)
        self.assertEqual(simulation.TOOLTIP_TYPE, 13)

    def test_tooltip_is_not_launcher_or_context_menu(self):
        self.assertFalse(simulation.has_launcher_popup(POPUP_TOOLTIP))
        self.assertFalse(simulation.has_context_menu(POPUP_TOOLTIP))

    def test_launcher_popup_detected_and_not_context_menu(self):
        self.assertTrue(simulation.has_launcher_popup(POPUP_LAUNCHER))
        self.assertFalse(simulation.has_context_menu(POPUP_LAUNCHER))

    def test_context_menu_variants_detected_and_not_launcher(self):
        for sample in (POPUP_MENU_QWIDGET, POPUP_MENU_DIALOG):
            self.assertTrue(simulation.has_context_menu(sample))
            self.assertFalse(simulation.has_launcher_popup(sample))


class ProbeEventsTest(unittest.TestCase):
    def test_parse_and_count_presses_near(self):
        text = "PRESS 100 200 1\nRELEASE 100 200 1\nPRESS 150 200 1\nnoise line\nPRESS -50 -60 273\n"
        ev = simulation.parse_probe_events(text)
        self.assertEqual(len(ev), 4)
        self.assertEqual(simulation.count_local_presses_near(ev, 102, 199, tolerance=3), 1)
        self.assertEqual(simulation.count_local_presses_near(ev, 150, 200, tolerance=0), 1)
        self.assertEqual(simulation.total_press_count(ev), 3)
        self.assertEqual(simulation.count_local_presses_near(ev, 100, 200, tolerance=0), 1)
        self.assertEqual(simulation.count_local_presses_near(ev, 102, 200, tolerance=1), 0)
        self.assertEqual(
            simulation.adjust_frame_for_client_target((200, 400, 900, 500), (204, 431, 892, 465), (204, 431, 892, 465)),
            (200, 400, 900, 500),
        )
        self.assertEqual(
            simulation.adjust_frame_for_client_target((200, 400, 900, 500), (204, 431, 892, 465), (210, 500, 800, 600)),
            (206, 469, 808, 635),
        )

class OrderAndPointSelectionTest(unittest.TestCase):
    def test_layout_order_parse_and_relative_change(self):
        text = "[Containments][1][General]\nappletOrder=21;22;23;24\nfoo=1\n"
        self.assertEqual(simulation.applet_order_from_layout(text, 1), [21, 22, 23, 24])
        self.assertEqual(simulation.applet_order_from_layout(text, 2), [])
        self.assertTrue(simulation.order_relative_changed([21, 22, 23, 24], [24, 21, 22, 23], 24, 21))
        self.assertFalse(simulation.order_relative_changed([21, 24, 23], [21, 22, 24], 21, 24))
        self.assertFalse(simulation.order_relative_changed([21, 24, 23], [21, 24, 23], 24, 21))

    def test_pick_point_avoids_item_boxes_and_respects_allowed_rect(self):
        _, items = simulation.parse_probe_items(ITEMS_TEXT)
        item_list = list(items.values())
        allowed = (0.0, 695.0, 1920.0, 80.0)
        pt = simulation.pick_point_outside_items(item_list, (230.0, 735.0), allowed, margin=10)
        self.assertIsNotNone(pt)
        for it in item_list:
            self.assertFalse(simulation.point_in_box(pt[0], pt[1], simulation.item_box(it), margin=10))
        # Fully crowded rect has no free point.
        tiny = (226.0, 1021.0, 8.0, 8.0)
        self.assertIsNone(simulation.pick_point_outside_items(item_list, (230.0, 1025.5), tiny, margin=10))

    def test_point_in_box_bounds(self):
        box = (10.0, 20.0, 100.0, 50.0)
        self.assertTrue(simulation.point_in_box(10.0, 20.0, box))
        self.assertFalse(simulation.point_in_box(9.9, 20.0, box))
        self.assertTrue(simulation.point_in_box(9.5, 20.0, box, margin=1.0))

    def test_kwin_rect_parser_decodes_json_caption(self):
        text = 'js: LATTESIM r1 RECT 100 200 300 400 "LatteInputProbe"\njs: LATTESIM r1 RECT -10 5 60 80 "Other"\n'
        rects = simulation.parse_kwin_rects(text, "r1")
        self.assertEqual(len(rects), 2)
        self.assertEqual(rects[0].caption, "LatteInputProbe")
        self.assertTrue(rects[0].contains(150, 250))
        self.assertFalse(rects[0].contains(50, 250))
        self.assertTrue(rects[1].contains(-10, 5))


class LayoutAndDesktopSeedTest(unittest.TestCase):
    def test_matrix_layout_has_expected_plugins_and_order(self):
        text = simulation.build_layout("input-matrix")
        self.assertEqual(
            simulation.applet_order_from_layout(text, 1),
            [simulation.LAUNCHER_ID, simulation.SEPARATOR_ID, simulation.TASKS_ID, simulation.TRASH_ID],
        )
        for plugin in ("org.kde.plasma.kickerdash", "org.kde.latte.separator", "org.kde.latte.plasmoid", "org.kde.plasma.trash"):
            self.assertIn(f"plugin={plugin}\n", text)
        self.assertIn("visibility=0\n", text)
        self.assertIn("zoomLevel=0\n", text)
        # All ordered applet ids have matching applet groups.
        for aid in simulation.applet_order_from_layout(text, 1):
            self.assertIn(f"[Containments][1][Applets][{aid}]", text)

    def test_floating_gap_layout_enables_floating_gap_conditions(self):
        text = simulation.build_layout("input-mask-floating-gap")
        self.assertIn("screenEdgeMargin=12\n", text)
        self.assertIn("floatingInternalGapIsForced=false\n", text)
        self.assertIn("zoomLevel=0\n", text)

    def test_set_general_keys_places_keys_in_general_not_indicator(self):
        layout = "[Containments][1][General]\nappletOrder=2\nzoomLevel=10\n\n[Containments][1][Indicator]\nenabled=true\n"
        out = simulation.set_general_keys(layout, {"screenEdgeMargin": "12", "zoomLevel": "0", "appletOrder": "21"}, 1)
        self.assertIn("[Containments][1][General]\nappletOrder=21\nzoomLevel=0\nscreenEdgeMargin=12", out)
        gen_body = out.split("[Containments][1][General]")[1].split("[Containments]")[0]
        ind_body = out.split("[Containments][1][Indicator]")[1]
        self.assertIn("screenEdgeMargin=12", gen_body)
        self.assertNotIn("screenEdgeMargin", ind_body)
        fg = simulation.build_layout("input-mask-floating-gap")
        gen_fg = fg.split("[Containments][1][General]")[1].split("[Containments]")[0]
        self.assertIn("screenEdgeMargin=12", gen_fg)
        self.assertIn("floatingInternalGapIsForced=false", gen_fg)

    def test_desktop_files_declare_exact_exec_and_interfaces(self):
        helper = Path("/tmp/sim/latteinputfakepointer")
        fp = simulation.build_desktop_file(helper, simulation.fake_pointer_interfaces())
        self.assertIn(f"Exec={helper}\n", fp)
        self.assertIn("X-KDE-Wayland-Interfaces=org_kde_kwin_fake_input\n", fp)
        dock = simulation.build_desktop_file(Path("/tmp/sim/latte-dock-ng"), simulation.dock_interfaces())
        self.assertIn("org_kde_plasma_window_management", dock)
        self.assertNotIn("org_kde_kwin_fake_input", dock.split("X-KDE-Wayland-Interfaces=")[1])

    def test_data_dirs_order_and_newest_helper_selection(self):
        with tempfile.TemporaryDirectory() as tmp:
            latte = Path(tmp) / "prefix/bin/latte-dock-ng"
            fake = Path(tmp) / "helpers/fake"
            home = Path(tmp) / "home"
            latte.parent.mkdir(parents=True)
            fake.parent.mkdir(parents=True)
            latte.touch(); fake.touch()
            dirs = simulation.simulation_data_dirs(latte, fake, home, "/usr/share").split(":")
            self.assertEqual(dirs[0], str(home / ".local/share"))
            self.assertIn(str(latte.resolve().parent.parent / "share"), dirs)
            older = Path(tmp) / "older"
            newer = Path(tmp) / "newer"
            older.touch(); newer.touch()
            import os, time
            now = time.time()
            os.utime(older, (now - 100, now - 100))
            os.utime(newer, (now, now))
            picked = simulation.pick_newest_existing([(older, older.stat().st_mtime), (newer, newer.stat().st_mtime), (Path(tmp) / "missing", 1)])
            self.assertEqual(picked, newer)
            self.assertIsNone(simulation.pick_newest_existing([]))

    def test_server_reply_ok_strict(self):
        self.assertTrue(simulation.server_reply_ok("OK\n"))
        self.assertFalse(simulation.server_reply_ok("ERROR\n"))
        self.assertFalse(simulation.server_reply_ok(""))


class SafetyGuardTest(unittest.TestCase):
    def test_environ_marker_and_private_bus(self):
        m = simulation.RUN_MARKER
        self.assertTrue(simulation.environ_has_marker(f"{m}=r1\0".encode(), "r1"))
        self.assertFalse(simulation.environ_has_marker(f"{m}=r10\0".encode(), "r1"))
        valid = {
            "DBUS_SESSION_BUS_ADDRESS": "unix:path=/tmp/sim",
            simulation.PRIVATE_BUS_MARKER: "1",
            simulation.PARENT_BUS_VARIABLE: "unix:path=/tmp/desktop",
        }
        simulation.require_private_bus(valid)
        with self.assertRaises(simulation.SetupError):
            simulation.require_private_bus({**valid, "DBUS_SESSION_BUS_ADDRESS": valid[simulation.PARENT_BUS_VARIABLE]})
        with self.assertRaises(simulation.SetupError):
            simulation.require_private_bus({**valid, simulation.PRIVATE_BUS_MARKER: "0"})

    def test_scenario_command_no_replace_and_private_bus_config(self):
        cmd = simulation.scenario_command(Path("/tmp/b.conf"), "input-matrix", Path("/tmp/h"), Path("/tmp/l"), Path("/tmp/o"), ["--fake-helper", "/tmp/f"])
        self.assertEqual(cmd[0], "dbus-run-session")
        self.assertIn("--config-file=/tmp/b.conf", cmd)
        self.assertNotIn("--replace", cmd)
        self.assertIn("-I", cmd)

    def test_missing_helpers_refuse_with_exit_2(self):
        # Use a temporary chmod +x file instead of /bin/true, which does not exist on NixOS.
        with tempfile.TemporaryDirectory() as tmp:
            fake_latte = Path(tmp) / "fake-latte"
            fake_latte.write_text("#!/bin/sh\n", encoding="utf-8")
            fake_latte.chmod(0o755)
            missing = str(Path(tmp) / "definitely-missing")
            result = subprocess.run(
                [
                    sys.executable, "-I", str(SCRIPT),
                    "--work-dir", str(Path(tmp) / "work"),
                    "--latte", str(fake_latte),
                    "--fake-helper", missing,
                    "--probe-helper", missing,
                    "--pos-probe", missing,
                    "--scenario", "input-matrix",
                ],
                capture_output=True, text=True, timeout=30,
            )
            self.assertEqual(result.returncode, 2)
            self.assertIn("--fake-helper", result.stderr)
            self.assertFalse((Path(tmp) / "work/runs").exists())

if __name__ == "__main__":
    unittest.main(verbosity=2)
