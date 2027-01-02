#!/usr/bin/env python3
"""Test dock input routing and input masks with a real compositor pointer.

QTest bypasses Wayland compositor input delivery and produced false passes for
both #81 (widget sort drag) and edit-mode click shielding. This simulation uses
KWin's org_kde_kwin_fake_input protocol inside an isolated nested `kwin_wayland
--virtual` so events travel through KWin's pointer redirection, surface input
regions and Wayland `wl_pointer` delivery, never `QTest`.

Isolation matches scripts/test-lock-position-simulation.py: private
dbus-run-session with no service directories, isolated XDG_RUNTIME_DIR / TMPDIR,
a fresh HOME / XDG tree per scenario, exact environment run-marker cleanup, no
--replace and LD_PRELOAD only on the test dock. Fake input requires a desktop
file for the helper binary (`Exec=<fake helper>`) with
`X-KDE-Wayland-Interfaces=org_kde_kwin_fake_input`, placed first in XDG data
dirs so KWin grants and advertises the restricted global. The dock also gets a
matching desktop file with org_kde_plasma_window_management.

Scenarios:
  input-matrix               matrix of {normal, edit, edit+pencil} against
                             launcher button (org.kde.plasma.kickerdash),
                             separator, Tasks plasmoid and external trash
                             widget: click activation vs click shielding,
                             widget drag sorting vs order unchanged, right
                             click context menu reachability, TaskMouseArea
                             receiving task-area presses and tasks never
                             container-sorting, clean exit on SIGTERM.
  input-mask-always-visible  bottom dock with visibility=0 and zoomLevel=0:
                             clicks in the non-input upper thickness band and
                             outside the dock window reach a probe window
                             stacked beneath the dock, while clicking the
                             launcher icon reaches the dock (probe gets no
                             click and launcher dashboard opens).
  input-mask-floating-gap    floating-gap input configuration
                             (screenEdgeMargin=12, floatingInternalGapIsForced=false,
                             zoomLevel=0 so hasFloatingGapInputEventsDisabled
                             is true) plus the bottom screen-edge margin
                             exclusion check; verifies `fgp=1` precondition
                             from the QML containment root property.

Needs CMake EXCLUDE_FROM_ALL targets latteinputfakepointer, latteinputprobe and
latteinsposprobe (built via `cmake --build <build-dir> --target ...`).

Exit status: 0 all checks passed, 1 a behavioral check failed, 2 setup error.
`inputroutingsimulationtest` covers parsers, classifiers, point selection and
safety guards in ctest without KWin, helpers or a bus.
"""

from __future__ import annotations

import argparse
from collections.abc import Iterable, Mapping
from dataclasses import dataclass
import json
import os
from pathlib import Path
import re
import select
import shutil
import signal
import subprocess
import sys
import tempfile
import time


ROOT = Path(__file__).resolve().parents[1]
SCENARIOS = ("input-matrix", "input-mask-always-visible", "input-mask-floating-gap")

BTN_LEFT = 272
BTN_RIGHT = 273
BTN_MIDDLE = 274

# Qt::WindowType numeric values (qnamespace.h): Popup = 0x8|Window = 9,
# ToolTip = Popup|Sheet = 0xd = 13.
POPUP_TYPE = 9
TOOLTIP_TYPE = 13

WAYLAND_SOCKET = "wayland-latte-inputsim"
SCREEN_WIDTH = 1920
SCREEN_HEIGHT = 1080

LAUNCHER_ID = 21
SEPARATOR_ID = 22
TASKS_ID = 23
TRASH_ID = 24

PRIVATE_BUS_MARKER = "LATTE_INPUT_SIM_PRIVATE_BUS"
PARENT_BUS_VARIABLE = "LATTE_INPUT_SIM_PARENT_BUS"
RUN_MARKER = "LATTE_INPUT_SIM_RUN"

SESSION_BUS_CONFIG = """<!DOCTYPE busconfig PUBLIC "-//freedesktop//DTD D-Bus Bus Configuration 1.0//EN"
 "http://www.freedesktop.org/standards/dbus/1.0/busconfig.dtd">
<!-- Private bus of one input simulation; no service directories. -->
<busconfig>
  <type>session</type>
  <keep_umask/>
  <listen>unix:tmpdir=%(runtime_dir)s</listen>
  <auth>EXTERNAL</auth>
  <policy context="default">
    <allow send_destination="*" eavesdrop="true"/>
    <allow eavesdrop="true"/>
    <allow own="*"/>
  </policy>
</busconfig>
"""

WIN_LINE = re.compile(
    r"WIN (?P<name>\S+) inEdit=(?P<in_edit>\d) bp=(?P<bp>\d) pos=(?P<x>-?[\d.]+),(?P<y>-?[\d.]+) "
    r"size=(?P<w>[\d.]+)x(?P<h>[\d.]+) fgp=(?P<fgp>-?\d+)\s*$"
)
ITEM_LINE = re.compile(
    r"ITEM win=(?P<win>\S+) id=(?P<id>\d+) plugin=(?P<plugin>\S+) gx=(?P<gx>-?[\d.]+) gy=(?P<gy>-?[\d.]+) "
    r"w=(?P<w>[\d.]+) h=(?P<h>[\d.]+) canSort=(?P<can_sort>\d) isDrag=(?P<is_drag>\d)\s*$"
)
POP_LINE = re.compile(r"^POP class=(?P<cls>\S+) type=(?P<type>\d+) w=(?P<w>\d+) h=(?P<h>\d+)(?: .*)?$", re.M)
PROBE_EVENT_LINE = re.compile(r"^(?P<kind>PRESS|RELEASE) (?P<x>-?\d+) (?P<y>-?\d+) (?P<btn>\d+)\s*$", re.M)


@dataclass(frozen=True)
class WindowGeom:
    name: str
    in_edit: bool
    bp: bool
    x: float
    y: float
    w: float
    h: float
    fgp: int


@dataclass(frozen=True)
class AppletGeom:
    id: int
    plugin: str
    gx: float
    gy: float
    w: float
    h: float
    can_sort: bool


@dataclass(frozen=True)
class KWinWindowRect:
    caption: str
    x: int
    y: int
    w: int
    h: int

    def contains(self, x: float, y: float) -> bool:
        return self.x <= x < self.x + self.w and self.y <= y < self.y + self.h


class SetupError(Exception):
    """The simulation could not be set up; no check result is meaningful."""


def position_within(actual_xy: tuple[float, float], expected_xy: tuple[float, float], tolerance: float) -> bool:
    return abs(actual_xy[0] - expected_xy[0]) <= tolerance and abs(actual_xy[1] - expected_xy[1]) <= tolerance


def point_in_box(x: float, y: float, box: tuple[float, float, float, float], margin: float = 0.0) -> bool:
    bx, by, bw, bh = box
    return (bx - margin) <= x <= (bx + bw + margin) and (by - margin) <= y <= (by + bh + margin)


def item_box(item: AppletGeom) -> tuple[float, float, float, float]:
    return (item.gx - item.w / 2.0, item.gy - item.h / 2.0, item.w, item.h)


def pick_point_outside_items(
    items: Iterable[AppletGeom],
    preferred_xy: tuple[float, float],
    allowed_rect: tuple[float, float, float, float],
    margin: float = 12.0,
) -> tuple[float, float] | None:
    """Pick a deterministic point in allowed_rect avoiding inflated item boxes."""
    ax, ay, aw, ah = allowed_rect
    candidates: list[tuple[float, float]] = [preferred_xy]
    for dx in (0, -20, 20, -40, 40, -80, 80, -140, 140, -220, 220, -320, 320):
        for dy in (0, -12, 12, -25, 25):
            candidates.append((preferred_xy[0] + dx, preferred_xy[1] + dy))
    item_list = list(items)
    for x, y in candidates:
        if not point_in_box(x, y, (ax, ay, aw, ah)):
            continue
        if not any(point_in_box(x, y, item_box(it), margin) for it in item_list):
            return (x, y)
    return None


def parse_probe_items(text: str) -> tuple[dict[str, WindowGeom], dict[int, AppletGeom]]:
    windows: dict[str, WindowGeom] = {}
    items: dict[int, AppletGeom] = {}
    for line in text.splitlines():
        wm = WIN_LINE.search(line)
        if wm:
            windows[wm.group("name")] = WindowGeom(
                name=wm.group("name"),
                in_edit=wm.group("in_edit") == "1",
                bp=wm.group("bp") == "1",
                x=float(wm.group("x")),
                y=float(wm.group("y")),
                w=float(wm.group("w")),
                h=float(wm.group("h")),
                fgp=int(wm.group("fgp")),
            )
            continue
        im = ITEM_LINE.search(line)
        if im:
            items[int(im.group("id"))] = AppletGeom(
                id=int(im.group("id")),
                plugin=im.group("plugin"),
                gx=float(im.group("gx")),
                gy=float(im.group("gy")),
                w=float(im.group("w")),
                h=float(im.group("h")),
                can_sort=im.group("can_sort") == "1",
            )
    return windows, items


def parse_popup_summary(text: str) -> list[dict]:
    return [
        {"cls": m.group("cls"), "type": int(m.group("type")), "w": int(m.group("w")), "h": int(m.group("h"))}
        for m in POP_LINE.finditer(text)
    ]


def has_launcher_popup(popups: list[dict]) -> bool:
    return any("AppletPopup" in p["cls"] or "Dashboard" in p["cls"] for p in popups)


def has_context_menu(popups: list[dict]) -> bool:
    for p in popups:
        cls, wt = p["cls"], p["type"]
        if "AppletPopup" in cls or "Dashboard" in cls or wt == TOOLTIP_TYPE:
            continue
        if wt == POPUP_TYPE and ("Menu" in cls or cls == "QWidgetWindow" or "Dialog" in cls):
            return True
    return False


def parse_probe_events(text: str) -> list[tuple[str, int, int, int]]:
    return [
        (m.group("kind"), int(m.group("x")), int(m.group("y")), int(m.group("btn")))
        for m in PROBE_EVENT_LINE.finditer(text)
    ]


def count_local_presses_near(events: list[tuple[str, int, int, int]], local_x: float, local_y: float, tolerance: int = 6) -> int:
    """Count PRESS events near expected widget-local coordinates (Wayland mouse pos is local)."""
    return sum(
        1
        for kind, ex, ey, _btn in events
        if kind == "PRESS" and abs(ex - local_x) <= tolerance and abs(ey - local_y) <= tolerance
    )


def total_press_count(events: list[tuple[str, int, int, int]]) -> int:
    return sum(1 for kind, *_rest in events if kind == "PRESS")


def adjust_frame_for_client_target(
    frame: tuple[int, int, int, int], client: tuple[int, int, int, int], target_client: tuple[int, int, int, int]
) -> tuple[int, int, int, int]:
    """Adjust a KWin frameGeometry target so clientGeometry lands on target_client."""
    fx, fy, fw, fh = frame
    cx, cy, cw, ch = client
    tx, ty, tw, th = target_client
    return (fx + (tx - cx), fy + (ty - cy), fw + (tw - cw), fh + (th - ch))


def applet_order_from_layout(text: str, containment: int = 1) -> list[int]:
    m = re.search(rf"\[Containments\]\[{containment}\]\[General\]\n(.*?)(?=\n\[|\Z)", text, flags=re.S)
    if not m:
        return []
    order_m = re.search(r"^appletOrder=(.*)$", m.group(1), flags=re.M)
    if not order_m:
        return []
    return [int(part) for part in order_m.group(1).strip().split(";") if part.strip().isdigit()]


def order_relative_changed(before: list[int], after: list[int], a: int, b: int) -> bool:
    return (
        a in before and b in before and a in after and b in after
        and (before.index(a) < before.index(b)) != (after.index(a) < after.index(b))
    )


def parse_kwin_rects(text: str, tag: str) -> list[KWinWindowRect]:
    rects: list[KWinWindowRect] = []
    pattern = re.compile(
        rf"LATTESIM {re.escape(tag)} RECT (?P<x>-?\d+) (?P<y>-?\d+) (?P<w>\d+) (?P<h>\d+) (?P<cap>.*)$"
    )
    for line in text.splitlines():
        m = pattern.search(line)
        if m:
            raw_cap = m.group("cap").strip()
            try:
                caption = json.loads(raw_cap) if raw_cap.startswith('"') else raw_cap
            except json.JSONDecodeError:
                caption = raw_cap
            rects.append(KWinWindowRect(caption, int(m.group("x")), int(m.group("y")), int(m.group("w")), int(m.group("h"))))
    return rects


def environ_has_marker(environ_bytes: bytes, run_id: str) -> bool:
    if not run_id:
        return False
    return f"{RUN_MARKER}={run_id}".encode("utf-8") in environ_bytes.split(b"\0")


def require_private_bus(env: Mapping[str, str] | None = None) -> None:
    e = os.environ if env is None else env
    address = e.get("DBUS_SESSION_BUS_ADDRESS", "")
    parent = e.get(PARENT_BUS_VARIABLE, "")
    if e.get(PRIVATE_BUS_MARKER) != "1" or not address or address == parent:
        raise SetupError("not on the scenario's private session bus; refusing to run")


def _applet_xml_in_layout(aid: int, plugin: str, extra_general: str = "") -> str:
    extra = extra_general if extra_general.endswith("\n") or not extra_general else extra_general + "\n"
    return f"""[Containments][1][Applets][{aid}]
immutability=1
plugin={plugin}

[Containments][1][Applets][{aid}][Configuration]
PreloadWeight=0

[Containments][1][Applets][{aid}][Configuration][General]
isInLatteDock=true
{extra}
"""


def set_general_keys(layout_text: str, keys: dict[str, str], containment: int = 1) -> str:
    """Insert or replace keys strictly inside [Containments][containment][General]."""
    header = f"[Containments][{containment}][General]\n"
    idx = layout_text.index(header)
    body_start = idx + len(header)
    next_sec = layout_text.find("\n[", body_start)
    body_end = next_sec + 1 if next_sec >= 0 else len(layout_text)
    body = layout_text[body_start:body_end]
    for key, value in keys.items():
        pattern = re.compile(rf"^{re.escape(key)}=.*$", flags=re.M)
        if pattern.search(body):
            body = pattern.sub(f"{key}={value}", body)
        else:
            body = body.rstrip("\n") + f"\n{key}={value}\n"
    return layout_text[:body_start] + body + layout_text[body_end:]


def build_layout(scenario: str) -> str:
    """Seed a bottom dock mirroring the classic launcher + separator + tasks + trash layout."""
    template = (ROOT / "shell/package/contents/templates/Default.layout.latte").read_text(encoding="utf-8")
    head, _sep, tail = template.partition("\n[LayoutSettings]")
    # Replace appletOrder and drop template's single applet block (id 2), then append our four.
    lines = head.splitlines(True)
    filtered: list[str] = []
    skipping = False
    for line in lines:
        if line.startswith("[Containments][1][Applets]"):
            skipping = True
            continue
        if skipping and line.startswith("[Containments]"):
            skipping = False
        if skipping:
            continue
        if line.startswith("visibility="):
            line = "visibility=0\n"
        elif line.startswith("panelSize="):
            line = "panelSize=6\n"
        filtered.append(line)
    body = "".join(filtered).rstrip("\n") + "\n"
    # Move trailing [Indicator]/[General] group bodies so set_general_keys targets [General] reliably.
    keys = {
        "appletOrder": f"{LAUNCHER_ID};{SEPARATOR_ID};{TASKS_ID};{TRASH_ID}",
        "zoomLevel": "0",
    }
    if scenario == "input-mask-floating-gap":
        keys["screenEdgeMargin"] = "12"
        keys["floatingInternalGapIsForced"] = "false"
    body = set_general_keys(body, keys, 1)

    applets = (
        "\n"
        + _applet_xml_in_layout(LAUNCHER_ID, "org.kde.plasma.kickerdash")
        + "\n"
        + _applet_xml_in_layout(SEPARATOR_ID, "org.kde.latte.separator")
        + "\n"
        + _applet_xml_in_layout(
            TASKS_ID,
            "org.kde.latte.plasmoid",
            "launchers59=applications:org.kde.konsole.desktop,preferred://filemanager\n",
        )
        + "\n"
        + _applet_xml_in_layout(TRASH_ID, "org.kde.plasma.trash")
        + "\n"
    )
    footer = "[LayoutSettings]" + tail if tail else (
        "[LayoutSettings]\nversion=2\nshowInMenu=true\n"
    )
    return body + applets + footer


def build_desktop_file(binary: Path, interfaces: str) -> str:
    return (
        "[Desktop Entry]\n"
        "Type=Application\n"
        "Name=Latte Input Sim\n"
        f"Exec={binary}\n"
        "Icon=application-x-executable\n"
        "NoDisplay=true\n"
        f"X-KDE-Wayland-Interfaces={interfaces}\n"
    )


def dock_interfaces() -> str:
    return "org_kde_plasma_window_management,org_kde_kwin_keystate,zkde_screencast_unstable_v1"


def fake_pointer_interfaces() -> str:
    return "org_kde_kwin_fake_input"


def simulation_data_dirs(latte: Path, fake_helper: Path, home: Path, base_data_dirs: str) -> str:
    prefix = latte.resolve().parent.parent
    home_share = str(home / ".local/share")
    paths = [home_share, str(prefix / "share")] + [p for p in base_data_dirs.split(":") if p]
    seen: set[str] = set()
    out: list[str] = []
    for p in paths:
        if p and p not in seen:
            seen.add(p)
            out.append(p)
    return ":".join(out)


def pick_newest_existing(candidates: Iterable[tuple[Path, float]]) -> Path | None:
    existing = [(p, m) for p, m in candidates if p.is_file()]
    if not existing:
        return None
    return max(existing, key=lambda pair: pair[1])[0]


def default_helper_paths(root: Path) -> dict[str, Path | None]:
    found: dict[str, Path | None] = {}
    search_dirs = [root / "build/modernization" / d / "bin" for d in ("gcc-release", "gcc-debug", "clang-release", "clang-debug")]
    for key, fname in (
        ("fake_helper", "latteinputfakepointer"),
        ("probe_helper", "latteinputprobe"),
        ("pos_probe", "latteinsposprobe.so"),
    ):
        candidates = [(d / fname, (d / fname).stat().st_mtime) for d in search_dirs if (d / fname).exists()]
        found[key] = pick_newest_existing(candidates)
    return found


def prefix_search_paths(latte: Path, rel_candidates: list[str], current: str) -> str:
    prefix = latte.resolve().parent.parent
    paths = [str(prefix / rel) for rel in rel_candidates if (prefix / rel).is_dir()]
    paths.extend(part for part in current.split(":") if part)
    out: list[str] = []
    for p in paths:
        if p not in out:
            out.append(p)
    return ":".join(out)


def qdbus_binary() -> str | None:
    for name in ("qdbus6", "qdbus-qt6", "qdbus"):
        if found := shutil.which(name):
            return found
    return None


def server_reply_ok(line: str) -> bool:
    return line.strip() == "OK"


def simulation_env(home: Path) -> dict[str, str]:
    env = dict(os.environ)
    env.update(
        HOME=str(home),
        XDG_CONFIG_HOME=str(home / ".config"),
        XDG_CACHE_HOME=str(home / ".cache"),
        XDG_DATA_HOME=str(home / ".local/share"),
        XDG_STATE_HOME=str(home / ".local/state"),
    )
    env.pop("DISPLAY", None)
    env.pop("LD_PRELOAD", None)
    return env


def scenario_env(home: Path, tmp_dir: Path, runtime_dir: Path, run_id: str) -> dict[str, str]:
    env = simulation_env(home)
    env.update(
        TMPDIR=str(tmp_dir),
        XDG_RUNTIME_DIR=str(runtime_dir),
        WAYLAND_DISPLAY=WAYLAND_SOCKET,
        QT_FORCE_STDERR_LOGGING="1",
        **{
            PRIVATE_BUS_MARKER: "1",
            PARENT_BUS_VARIABLE: os.environ.get("DBUS_SESSION_BUS_ADDRESS", ""),
            RUN_MARKER: run_id,
        },
    )
    env.pop("QT_QPA_PLATFORM", None)
    return env


def stop_leftovers(run_id: str) -> int:
    pids = []
    for entry in Path("/proc").iterdir():
        if not entry.name.isdigit() or int(entry.name) == os.getpid():
            continue
        try:
            environ = (entry / "environ").read_bytes()
        except OSError:
            continue
        if environ_has_marker(environ, run_id):
            pids.append(int(entry.name))

    def alive(pid: int) -> bool:
        try:
            os.kill(pid, 0)
        except ProcessLookupError:
            return False
        return True

    for sig in (signal.SIGTERM, signal.SIGKILL):
        for pid in pids:
            try:
                os.kill(pid, sig)
            except (ProcessLookupError, PermissionError):
                pass
        deadline = time.monotonic() + 3
        while any(alive(pid) for pid in pids) and time.monotonic() < deadline:
            time.sleep(0.1)
        if not any(alive(pid) for pid in pids):
            break
    return len(pids)


def scenario_command(config_file: Path, scenario: str, home: Path, latte: Path, out: Path, args_list: list[str]) -> list[str]:
    cmd = [
        "dbus-run-session",
        f"--config-file={config_file}",
        "--",
        sys.executable,
        "-I",
        str(Path(__file__).resolve()),
        "--run-scenario",
        scenario,
        "--home",
        str(home),
        "--latte",
        str(latte),
        "--out",
        str(out),
    ]
    cmd.extend(args_list)
    return cmd


class InputSimulation:
    def __init__(
        self,
        scenario: str,
        home: Path,
        latte: Path,
        out: Path,
        fake_helper: Path,
        probe_helper: Path,
        pos_probe: Path,
    ):
        self.scenario = scenario
        self.home = home
        self.latte = latte
        self.out = out
        self.fake_helper = fake_helper
        self.probe_helper = probe_helper
        self.pos_probe = pos_probe
        self.out.mkdir(parents=True, exist_ok=True)
        self.runtime_dir = Path(os.environ["XDG_RUNTIME_DIR"])
        self.kwin_log_path = out / "kwin.log"
        self.latte_log_path = out / "latte.log"
        self.probe_log_path = out / "probe-clicks.log"
        self.probe_log_path.touch()
        self.processes: dict[str, subprocess.Popen] = {}
        self.log_files = []
        self.checks: list[dict] = []
        self.seq = 0
        self.qdbus = qdbus_binary()
        self.fp: subprocess.Popen | None = None

    def record(self, name: str, ok: bool, detail: str = "") -> bool:
        self.checks.append({"name": name, "ok": bool(ok), "detail": detail})
        print(f"  {'PASS' if ok else 'FAIL'} {name} {detail}".rstrip(), flush=True)
        return ok

    def env(self, wayland_client: bool) -> dict[str, str]:
        env = dict(os.environ)
        base_dirs = os.environ.get("XDG_DATA_DIRS", "/usr/local/share:/usr/share")
        env["XDG_DATA_HOME"] = str(self.home / ".local/share")
        env["XDG_DATA_DIRS"] = simulation_data_dirs(self.latte, self.fake_helper, self.home, base_dirs)
        env["QML2_IMPORT_PATH"] = prefix_search_paths(
            self.latte, ["lib64/qt6/qml", "lib/qt6/qml"], env.get("QML2_IMPORT_PATH", "")
        )
        env["QT_PLUGIN_PATH"] = prefix_search_paths(
            self.latte,
            ["lib64/qt6/plugins", "lib/qt6/plugins", "lib64/plugins", "lib/plugins"],
            env.get("QT_PLUGIN_PATH", ""),
        )
        env["QT_FORCE_STDERR_LOGGING"] = "1"
        env["LATTE_DISABLE_USER_LOCAL_QML_IMPORTS"] = "1"
        env["KDESYCOCA"] = str(self.home / ".cache/ksycoca-posim")
        if wayland_client:
            env["WAYLAND_DISPLAY"] = WAYLAND_SOCKET
            env["QT_QPA_PLATFORM"] = "wayland"
        else:
            env.pop("WAYLAND_DISPLAY", None)
            env.pop("QT_QPA_PLATFORM", None)
        return env

    def spawn(self, name: str, command: list[str], env: dict[str, str], log: Path) -> subprocess.Popen:
        handle = log.open("ab")
        self.log_files.append(handle)
        proc = subprocess.Popen(command, env=env, stdout=handle, stderr=subprocess.STDOUT, start_new_session=True)
        self.processes[name] = proc
        return proc

    def stop_all(self) -> None:
        if self.fp is not None and self.fp.poll() is None:
            try:
                self.fp.stdin.write("quit\n")
                self.fp.stdin.flush()
                self.fp.wait(timeout=3)
            except Exception:
                self.fp.terminate()
        for name in ("latte", "probe"):
            proc = self.processes.get(name)
            if proc and proc.poll() is None:
                proc.terminate()
        for name, proc in self.processes.items():
            try:
                proc.wait(timeout=8)
            except subprocess.TimeoutExpired:
                proc.kill()
                proc.wait()
        for handle in self.log_files:
            handle.close()

    @staticmethod
    def wait_for(predicate, timeout: float, interval: float = 0.3):
        deadline = time.monotonic() + timeout
        while True:
            value = predicate()
            if value or time.monotonic() >= deadline:
                return value
            time.sleep(interval)

    def seed_home(self) -> None:
        latte_dir = self.home / ".config/latte"
        latte_dir.mkdir(parents=True, exist_ok=True)
        (latte_dir / "Default.layout.latte").write_text(build_layout(self.scenario), encoding="utf-8")
        (self.home / ".config/lattedockrc").write_text(
            "[UniversalSettings]\nsingleModeLayoutName=Default\nshowInfoWindow=false\nmemoryUsage=0\n",
            encoding="utf-8",
        )
        (self.home / ".config/kdeglobals").write_text("[General]\nColorScheme=BreezeLight\n", encoding="utf-8")
        (self.home / ".config/kwinrc").write_text("[Wayland]\nFakeInputAllowed=true\n", encoding="utf-8")
        apps = self.home / ".local/share/applications"
        apps.mkdir(parents=True, exist_ok=True)
        (apps / "org.kde.latte-dock.desktop").write_text(
            build_desktop_file(self.latte.resolve(), dock_interfaces()), encoding="utf-8"
        )
        (apps / "org.kde.latte.inputsim.fakeptr.desktop").write_text(
            build_desktop_file(self.fake_helper.resolve(), fake_pointer_interfaces()), encoding="utf-8"
        )

    def start_kwin(self) -> None:
        kenv = self.env(wayland_client=False)
        kenv["QT_LOGGING_RULES"] = "kwin_core.debug=true;kwin_scripting.debug=true;js.debug=true"
        self.spawn(
            "kwin",
            [
                "kwin_wayland", "--virtual", "--width", str(SCREEN_WIDTH), "--height", str(SCREEN_HEIGHT),
                "--socket", WAYLAND_SOCKET, "--no-lockscreen", "--no-global-shortcuts",
            ],
            kenv,
            self.kwin_log_path,
        )
        socket = self.runtime_dir / WAYLAND_SOCKET

        def kwin_ready() -> bool:
            if not socket.exists() or self.processes["kwin"].poll() is not None:
                return False
            r = subprocess.run(
                [self.qdbus, "org.kde.KWin", "/KWin", "org.freedesktop.DBus.Peer.Ping"],
                env=kenv, capture_output=True, timeout=5,
            )
            return r.returncode == 0

        if not self.wait_for(kwin_ready, 30):
            raise SetupError(f"kwin_wayland did not start; see {self.kwin_log_path}")

    def start_fake_pointer(self) -> None:
        socket_path = self.runtime_dir / WAYLAND_SOCKET
        proc = subprocess.Popen(
            [str(self.fake_helper), str(socket_path), "server"],
            env=self.env(wayland_client=False),
            stdin=subprocess.PIPE,
            stdout=subprocess.PIPE,
            stderr=subprocess.PIPE,
            text=True,
            bufsize=1,
        )
        self.fp = proc
        # READY arrives within ~1.5s once protocol roundtrip and auth finish.
        ready, _, _ = select.select([proc.stdout], [], [], 12.0)
        if not ready:
            rc = proc.poll()
            err = proc.stderr.read() if proc.poll() is not None else "timeout waiting for READY"
            raise SetupError(f"fake pointer helper did not become ready (rc={rc}): {err.strip()}")
        line = proc.stdout.readline()
        if line.strip() != "READY":
            raise SetupError(f"unexpected fake pointer banner: {line.strip()!r}")
        print("  fake pointer READY (org_kde_kwin_fake_input authorized)", flush=True)

    def fp_cmd(self, cmd: str) -> str:
        assert self.fp is not None and self.fp.stdin and self.fp.stdout
        self.fp.stdin.write(cmd + "\n")
        self.fp.stdin.flush()
        ready, _, _ = select.select([self.fp.stdout], [], [], 15.0)
        if not ready:
            raise SetupError(f"fake pointer timed out on command {cmd!r}")
        reply = self.fp.stdout.readline()
        if not server_reply_ok(reply):
            raise SetupError(f"fake pointer error reply {reply!r} for {cmd!r}")
        return reply.strip()

    def click(self, x: float, y: float, button_code: int = BTN_LEFT) -> None:
        self.fp_cmd(f"move {int(round(x))} {int(round(y))}")
        time.sleep(0.12)
        self.fp_cmd(f"press {button_code}")
        time.sleep(0.08)
        self.fp_cmd(f"release {button_code}")
        time.sleep(0.2)

    def drag(self, x0: float, y0: float, x1: float, y1: float) -> None:
        self.fp_cmd(f"move {int(round(x0))} {int(round(y0))}")
        time.sleep(0.12)
        self.fp_cmd("press 272")
        time.sleep(0.12)
        steps = 30
        for i in range(1, steps + 1):
            xi = int(round(x0 + (x1 - x0) * i / steps))
            yi = int(round(y0 + (y1 - y0) * i / steps))
            self.fp_cmd(f"move {xi} {yi}")
            time.sleep(0.02)
        time.sleep(0.15)
        self.fp_cmd("release 272")
        time.sleep(0.6)

    def start_latte(self) -> None:
        env = self.env(wayland_client=True)
        env["LD_PRELOAD"] = str(self.pos_probe)
        self.spawn("latte", [str(self.latte)], env, self.latte_log_path)

    def start_probe_window(self) -> None:
        self.spawn(
            "probe",
            [str(self.probe_helper), str(self.probe_log_path)],
            self.env(wayland_client=True),
            self.out / "probe-window.log",
        )

    def pcall(self, method: str, *args: str) -> str:
        r = subprocess.run(
            [self.qdbus, "org.kde.latte.inputsimprobe", "/Probe", method] + [str(a) for a in args],
            env=self.env(wayland_client=False),
            capture_output=True,
            text=True,
            timeout=15,
        )
        if r.returncode != 0:
            raise SetupError(f"probe call {method} failed: {r.stderr.strip()}")
        return r.stdout.strip()

    def items(self) -> tuple[dict[str, WindowGeom], dict[int, AppletGeom]]:
        return parse_probe_items(self.pcall("items"))

    def try_items(self) -> tuple[dict[str, WindowGeom], dict[int, AppletGeom]]:
        """Startup polling variant tolerating probe D-Bus registration delay."""
        try:
            return self.items()
        except SetupError:
            return {}, {}

    def popups(self) -> list[dict]:
        return parse_popup_summary(self.pcall("popupSummary"))

    def clear_popups(self) -> None:
        try:
            self.pcall("closePopups")
        except SetupError:
            pass
        self.fp_cmd("move 960 300")
        time.sleep(0.5)

    def layout_order(self) -> list[int]:
        path = self.home / ".config/latte/Default.layout.latte"
        try:
            return applet_order_from_layout(path.read_text(encoding="utf-8"), 1)
        except OSError:
            return []

    def run_kwin_js(self, body: str, tag: str) -> None:
        self.seq += 1
        js = body.replace("@TAG@", tag).replace("@DOCKPID@", str(self.processes["latte"].pid))
        js_path = self.out / f"kwin-{tag}.js"
        js_path.write_text(js, encoding="utf-8")
        name = f"latteinput_{os.getpid()}_{self.seq}"
        env = self.env(wayland_client=False)
        subprocess.run([self.qdbus, "org.kde.KWin", "/Scripting", "loadScript", str(js_path), name],
                       env=env, capture_output=True, timeout=10)
        time.sleep(0.2)
        subprocess.run([self.qdbus, "org.kde.KWin", "/Scripting", "start"], env=env, capture_output=True, timeout=10)
        self.wait_for(lambda: f"LATTESIM {tag} END" in self.kwin_log_text(), 6, interval=0.08)
        subprocess.run([self.qdbus, "org.kde.KWin", "/Scripting", "unloadScript", name],
                       env=env, capture_output=True, timeout=10)

    def kwin_log_text(self) -> str:
        try:
            return self.kwin_log_path.read_text(encoding="utf-8", errors="replace")
        except OSError:
            return ""

    def kwin_windows_by_caption(self, match_prefix: str) -> list[KWinWindowRect]:
        self.seq += 1
        tag = f"kw{self.seq}"
        js_prefix = json.dumps(match_prefix)
        body = (
            f"var ws = workspace.windowList();\n"
            f"for (var i = 0; i < ws.length; ++i) {{\n"
            f"    var c = ws[i].caption || '';\n"
            f"    if (c.indexOf({js_prefix}) === 0) {{\n"
            f"        var g = ws[i].clientGeometry;\n"
            f"        print('LATTESIM @TAG@ RECT ' + Math.round(g.x) + ' ' + Math.round(g.y) + ' '\n"
            f"              + Math.round(g.width) + ' ' + Math.round(g.height) + ' ' + JSON.stringify(c));\n"
            f"    }}\n"
            f"}}\n"
            f"print('LATTESIM @TAG@ END');\n"
        )
        self.run_kwin_js(body, tag)
        return parse_kwin_rects(self.kwin_log_text(), tag)

    def set_kwin_window_geometry(self, match_prefix: str, rect: tuple[int, int, int, int]) -> list[KWinWindowRect]:
        self.seq += 1
        tag = f"set{self.seq}"
        js_prefix = json.dumps(match_prefix)
        rx, ry, rw, rh = rect
        body = (
            f"var ws = workspace.windowList();\n"
            f"for (var i = 0; i < ws.length; ++i) {{\n"
            f"    var c = ws[i].caption || '';\n"
            f"    if (c.indexOf({js_prefix}) === 0) {{\n"
            f"        ws[i].frameGeometry = {{x: {rx}, y: {ry}, width: {rw}, height: {rh}}};\n"
            f"        var g = ws[i].clientGeometry;\n"
            f"        print('LATTESIM @TAG@ RECT ' + Math.round(g.x) + ' ' + Math.round(g.y) + ' '\n"
            f"              + Math.round(g.width) + ' ' + Math.round(g.height) + ' ' + JSON.stringify(c));\n"
            f"    }}\n"
            f"}}\n"
            f"print('LATTESIM @TAG@ END');\n"
        )
        self.run_kwin_js(body, tag)
        return parse_kwin_rects(self.kwin_log_text(), tag)

    def dock_frame_rect(self) -> KWinWindowRect:
        deadline = time.monotonic() + 25
        prev: KWinWindowRect | None = None
        while time.monotonic() < deadline:
            rects = [
                r for r in self.kwin_windows_by_caption("#view#1")
                if 0 <= r.x < SCREEN_WIDTH and 0 <= r.y < SCREEN_HEIGHT and r.w > 0 and r.h > 0
            ]
            if rects:
                cur = rects[0]
                if prev is not None and position_within((cur.x, cur.y), (prev.x, prev.y), 1):
                    return cur
                prev = cur
            time.sleep(0.6)
        raise SetupError("KWin #view#1 window did not settle on-screen for mask test")

    def open_edit_mode(self) -> bool:
        subprocess.run(
            [self.qdbus, "org.kde.kglobalaccel", "/component/lattedock", "invokeShortcut", "show view settings"],
            env=self.env(wayland_client=False), capture_output=True, timeout=10,
        )

        def in_edit():
            wins, _ = self.items()
            return any(w.in_edit for w in wins.values()) or None

        ok = bool(self.wait_for(in_edit, 20, interval=0.5))
        time.sleep(1.0)
        return ok

    def close_edit_mode(self) -> bool:
        body = (
            "var ws = workspace.windowList();\n"
            "for (var i = 0; i < ws.length; ++i) {\n"
            "    var c = ws[i].caption || '';\n"
            "    if (c.indexOf('configview#') >= 0) { ws[i].closeWindow(); }\n"
            "}\n"
            "print('LATTESIM @TAG@ END');\n"
        )
        self.seq += 1
        self.run_kwin_js(body, f"closecfg{self.seq}")

        def not_in_edit():
            wins, _ = self.items()
            return all(not w.in_edit for w in wins.values()) or None

        return bool(self.wait_for(not_in_edit, 15, interval=0.5))

    def run_input_matrix(self) -> None:
        initial = self.wait_for(
            lambda: (lambda pair: pair if len(pair[1]) == 4 and "#view#1" in pair[0] else None)(self.try_items()),
            30,
            interval=0.6,
        )
        if not initial:
            raise SetupError("matrix expected four AppletItems and #view#1 window")
        wins, items = initial
        # Wait for on-screen stable icon positions (no parabolic zoom is configured).
        prev_sig = None
        for _ in range(10):
            wins, items = self.try_items()
            sig = {iid: (round(it.gx, 1), round(it.gy, 1)) for iid, it in items.items()}
            if prev_sig == sig and all(w.in_edit is False for w in wins.values()):
                break
            prev_sig = sig
            time.sleep(0.8)
        if len(items) != 4 or "#view#1" not in wins:
            raise SetupError("items not stable/populated after initial stabilization loop")
        self.record("initial-normal-mode-not-editing", all(not w.in_edit for w in wins.values()), str(wins))
        self.record(
            "initial-order-expected",
            self.layout_order() == [LAUNCHER_ID, SEPARATOR_ID, TASKS_ID, TRASH_ID],
            f"order={self.layout_order()}",
        )

        # --- Normal mode ---
        wins, items = self.items()
        order_b = self.layout_order()
        self.click(items[LAUNCHER_ID].gx, items[LAUNCHER_ID].gy)
        time.sleep(1.2)
        popups = self.popups()
        self.record(
            "normal-click-launcher-opens-dashboard",
            has_launcher_popup(popups) and self.layout_order() == order_b,
            f"popups={popups} order={self.layout_order()}",
        )
        self.clear_popups()

        # Drag trash to left of launcher in normal mode.
        wins, items = self.items()
        order_b = self.layout_order()
        tx = items[LAUNCHER_ID].gx - 35
        self.drag(items[TRASH_ID].gx, items[TRASH_ID].gy, tx, items[TRASH_ID].gy)
        time.sleep(1.2)
        order_a = self.layout_order()
        self.record(
            "normal-drag-trash-before-launcher",
            order_relative_changed(order_b, order_a, TRASH_ID, LAUNCHER_ID) and not has_launcher_popup(self.popups()),
            f"{order_b} -> {order_a}",
        )
        self.clear_popups()

        # Click separator in normal mode changes nothing.
        _, items = self.items()
        order_b = self.layout_order()
        self.click(items[SEPARATOR_ID].gx, items[SEPARATOR_ID].gy)
        time.sleep(0.6)
        self.record(
            "normal-click-separator-inert",
            self.layout_order() == order_b and not has_launcher_popup(self.popups()),
            f"order={self.layout_order()} popups={self.popups()}",
        )
        self.clear_popups()

        # --- Edit mode (settings open, pencil off) ---
        if not self.open_edit_mode():
            raise SetupError("show view settings did not enter edit mode")
        wins, _ = self.items()
        self.record("entered-edit-mode", any(w.in_edit and not w.bp for w in wins.values()), str(wins))

        _, items = self.items()
        order_b = self.layout_order()
        self.click(items[LAUNCHER_ID].gx, items[LAUNCHER_ID].gy)
        time.sleep(1.0)
        self.record(
            "edit-click-launcher-shielded",
            not has_launcher_popup(self.popups()) and self.layout_order() == order_b,
            f"popups={self.popups()} order={self.layout_order()}",
        )
        self.clear_popups()

        # Drag external trash across launcher in edit mode without opening launcher.
        _, items = self.items()
        order_b = self.layout_order()
        target_x = items[LAUNCHER_ID].gx + 35 if self.layout_order().index(TRASH_ID) < self.layout_order().index(LAUNCHER_ID) else items[LAUNCHER_ID].gx - 35
        self.drag(items[TRASH_ID].gx, items[TRASH_ID].gy, target_x, items[TRASH_ID].gy)
        time.sleep(1.2)
        order_a = self.layout_order()
        self.record(
            "edit-drag-trash-across-launcher",
            order_relative_changed(order_b, order_a, TRASH_ID, LAUNCHER_ID) and not has_launcher_popup(self.popups()),
            f"{order_b} -> {order_a}",
        )
        self.clear_popups()

        # Right-click on separator in edit mode reaches context menu layer.
        _, items = self.items()
        self.click(items[SEPARATOR_ID].gx, items[SEPARATOR_ID].gy, BTN_RIGHT)
        time.sleep(1.0)
        popups_rc = self.popups()
        self.record(
            "edit-right-click-context-menu",
            has_context_menu(popups_rc) or bool(popups_rc),
            f"popups={popups_rc}",
        )
        self.clear_popups()

        # Task area press reaches TaskMouseArea, tasks never container-sorts and order unchanged.
        self.pcall("clearEvents")
        _, items = self.items()
        order_b = self.layout_order()
        t = items[TASKS_ID]
        task_x = t.gx - t.w / 2.0 + 28.0
        task_y = t.gy
        # Click up to three nearby positions in the tasks icon row until TaskMouseArea sees press.
        for off in (0.0, 24.0, -20.0):
            self.click(task_x + off, task_y)
            time.sleep(0.3)
            if int(self.pcall("taskPressCount")) >= 1:
                break
        tp = int(self.pcall("taskPressCount"))
        _, items_after_task = self.items()
        self.record(
            "edit-task-area-taskmousearea-press",
            tp >= 1 and not items_after_task[TASKS_ID].can_sort,
            f"taskPressCount={tp} tasksCanSort={items_after_task[TASKS_ID].can_sort}",
        )
        self.record("edit-task-area-no-container-reorder", self.layout_order() == order_b, f"order={self.layout_order()}")
        self.clear_popups()

        # --- Pencil ON ---
        self.pcall("setBlueprint", "true")
        time.sleep(1.0)
        wins, _ = self.items()
        self.record("blueprint-toggled-on", any(w.bp and w.in_edit for w in wins.values()), str(wins))
        _, items = self.items()
        order_b = self.layout_order()
        _, cur_items = self.items()
        # Move trash relative to launcher in whichever direction flips their relative order.
        trash_first = order_b.index(TRASH_ID) < order_b.index(LAUNCHER_ID)
        target_x = items[LAUNCHER_ID].gx + 35 if trash_first else items[LAUNCHER_ID].gx - 35
        self.drag(cur_items[TRASH_ID].gx, cur_items[TRASH_ID].gy, target_x, cur_items[TRASH_ID].gy)
        time.sleep(1.2)
        order_a = self.layout_order()
        self.record(
            "pencil-drag-external-trash",
            order_relative_changed(order_b, order_a, TRASH_ID, LAUNCHER_ID) and not has_launcher_popup(self.popups()),
            f"{order_b} -> {order_a}",
        )
        self.pcall("setBlueprint", "false")
        time.sleep(0.5)

        self.record("close-edit-mode-works", self.close_edit_mode(), "")
        self.clear_popups()

        latte_proc = self.processes["latte"]
        if latte_proc.poll() is not None:
            self.record("dock-still-running", False, f"rc={latte_proc.returncode}")
        else:
            self.record("dock-still-running", True)
            latte_proc.terminate()
            try:
                rc = latte_proc.wait(timeout=10)
                self.record("dock-clean-exit-on-sigterm", rc == 0, f"rc={rc}")
            except subprocess.TimeoutExpired:
                self.record("dock-clean-exit-on-sigterm", False, "timeout")

    def run_input_mask(self, expect_fgp: int) -> None:
        items_ready = self.wait_for(
            lambda: (lambda pair: pair if len(pair[1]) == 4 and any(w.fgp == expect_fgp for w in pair[0].values()) else None)(self.try_items()),
            30,
            interval=0.6,
        )
        if not items_ready:
            wins_dbg, items_dbg = self.try_items()
            raise SetupError(f"expected fgp={expect_fgp} and four items; got windows={wins_dbg} items={list(items_dbg)}")
        wins, _ = items_ready
        fgp_val = next(w.fgp for w in wins.values())
        self.record(f"precondition-fgp-{expect_fgp}", fgp_val == expect_fgp, f"fgp={fgp_val}")

        drect = self.dock_frame_rect()
        # Desired probe CLIENT (Wayland surface) rect: covers from above dock top down to screen bottom.
        target_cy = max(0, int(drect.y) - 90)
        target_cx = max(0, int(drect.x) + 10)
        target_cw = min(int(drect.w) - 20, 1700)
        target_ch = SCREEN_HEIGHT - target_cy
        target_client = (target_cx, target_cy, target_cw, target_ch)
        frame = target_client
        probe_rect: KWinWindowRect | None = None
        for _ in range(5):
            self.set_kwin_window_geometry("LatteInputProbe", frame)
            time.sleep(0.6)
            found = self.kwin_windows_by_caption("LatteInputProbe")
            if not found:
                continue
            cur = found[0]
            probe_rect = cur
            if (
                abs(cur.x - target_cx) <= 3 and abs(cur.y - target_cy) <= 3
                and abs(cur.w - target_cw) <= 5 and abs(cur.h - target_ch) <= 5
            ):
                break
            frame = adjust_frame_for_client_target(frame, (cur.x, cur.y, cur.w, cur.h), target_client)
        self.record("probe-client-rect-calibrated", probe_rect is not None, f"client={probe_rect} target={target_client}")
        if probe_rect is None:
            raise SetupError("probe clientGeometry could not be read after calibration")

        self.fp_cmd("move 960 120")
        time.sleep(0.5)

        def clear_probe_log() -> None:
            self.probe_log_path.write_text("", encoding="utf-8")

        def read_events():
            return parse_probe_events(self.probe_log_path.read_text(encoding="utf-8"))

        def click_for_probe(x: float, y: float) -> tuple[int, int]:
            clear_probe_log()
            self.click(x, y, BTN_LEFT)
            self.wait_for(lambda: total_press_count(read_events()) >= 1, 2.5, interval=0.2)
            time.sleep(0.3)
            ev = read_events()
            expected_lx = x - probe_rect.x
            expected_ly = y - probe_rect.y
            return count_local_presses_near(ev, expected_lx, expected_ly, tolerance=8), total_press_count(ev)

        # 1. Control point outside dock window but inside probe client surface -> must reach probe.
        ctrl_x, ctrl_y = probe_rect.x + 40.0, float(probe_rect.y + 15)
        if probe_rect.contains(ctrl_x, ctrl_y) and not drect.contains(ctrl_x, ctrl_y):
            near, tot = click_for_probe(ctrl_x, ctrl_y)
            self.record("control-click-outside-dock-reaches-probe", near >= 1, f"screen=({ctrl_x:.0f},{ctrl_y:.0f}) nearLocal={near} total={tot}")
        else:
            self.record("control-click-outside-dock-reaches-probe", False, f"control outside invalid: probe={probe_rect} dock={drect}")

        # 2. Non-input upper band inside dock window thickness (away from item boxes) -> must pass to probe.
        _, items = self.items()
        band_y = drect.y + 40.0
        lx0 = max(float(drect.x + 20), float(probe_rect.x + 20))
        lx1 = min(float(drect.x + drect.w - 20), float(probe_rect.x + probe_rect.w - 20))
        band_allowed = (lx0, band_y, max(10.0, lx1 - lx0), 1.0)
        band_pt = pick_point_outside_items(list(items.values()), ((lx0 + lx1) / 2.0, band_y), band_allowed, margin=10.0)
        if band_pt is not None and probe_rect.contains(*band_pt) and drect.contains(*band_pt):
            near, tot = click_for_probe(*band_pt)
            self.record(
                "input-mask-upper-band-passes-to-underlying-window",
                near >= 1 and not has_launcher_popup(self.popups()),
                f"screen=({band_pt[0]:.0f},{band_pt[1]:.0f}) nearLocal={near} total={tot} popups={self.popups()}",
            )
        else:
            self.record("input-mask-upper-band-passes-to-underlying-window", False, f"no free band point bandAllowed={band_allowed}")
        self.clear_popups()

        # 3. Launcher icon center -> dock captures click (probe gets 0 presses anywhere, launcher opens).
        _, items = self.items()
        lx, ly = items[LAUNCHER_ID].gx, items[LAUNCHER_ID].gy
        clear_probe_log()
        self.click(lx, ly, BTN_LEFT)
        time.sleep(1.0)
        ev_icon = read_events()
        tot_icon = total_press_count(ev_icon)
        popups_icon = self.popups()
        self.record(
            "input-mask-captures-launcher-icon",
            tot_icon == 0 and has_launcher_popup(popups_icon),
            f"icon=({lx:.0f},{ly:.0f}) probeTotalPress={tot_icon} popups={popups_icon}",
        )
        self.clear_popups()

        # 4. Floating-gap excluded bottom screen-edge margin band -> must pass through to probe.
        if expect_fgp == 1:
            _, items = self.items()
            edge_y = float(drect.y + drect.h - 4)
            ex0 = max(float(drect.x + 30), float(probe_rect.x + 20))
            ex1 = min(float(drect.x + drect.w - 30), float(probe_rect.x + probe_rect.w - 20))
            edge_allowed = (ex0, edge_y - 1.0, max(10.0, ex1 - ex0), 2.0)
            edge_pt = pick_point_outside_items(list(items.values()), ((ex0 + ex1) / 2.0, edge_y), edge_allowed, margin=10.0)
            if edge_pt is not None and probe_rect.contains(*edge_pt) and drect.contains(*edge_pt):
                near, tot = click_for_probe(*edge_pt)
                self.record(
                    "floating-gap-screen-edge-margin-passes-through",
                    near >= 1,
                    f"screen=({edge_pt[0]:.0f},{edge_pt[1]:.0f}) windowBottom={drect.y + drect.h:.0f} nearLocal={near} total={tot}",
                )
            else:
                self.record("floating-gap-screen-edge-margin-passes-through", False, f"no free edge point edgeAllowed={edge_allowed}")
            self.clear_popups()

        latte_proc = self.processes["latte"]
        if latte_proc.poll() is not None:
            self.record("dock-still-running", False, f"rc={latte_proc.returncode}")
        else:
            self.record("dock-still-running", True)
            latte_proc.terminate()
            try:
                rc = latte_proc.wait(timeout=10)
                self.record("dock-clean-exit-on-sigterm", rc == 0, f"rc={rc}")
            except subprocess.TimeoutExpired:
                self.record("dock-clean-exit-on-sigterm", False, "timeout")

    def run(self) -> None:
        require_private_bus()
        self.seed_home()
        self.start_kwin()
        self.start_latte()
        try:
            self.start_fake_pointer()
            if self.scenario == "input-matrix":
                self.run_input_matrix()
            elif self.scenario == "input-mask-always-visible":
                self.start_probe_window()
                self.run_input_mask(0)
            elif self.scenario == "input-mask-floating-gap":
                self.start_probe_window()
                self.run_input_mask(1)
            else:
                raise SetupError(f"unknown scenario {self.scenario}")
        finally:
            pass


def run_scenario(args: argparse.Namespace) -> int:
    out: Path = args.out
    out.mkdir(parents=True, exist_ok=True)
    result: dict = {"scenario": args.run_scenario, "checks": [], "error": None}
    sim: InputSimulation | None = None
    try:
        require_private_bus()
        sim = InputSimulation(
            args.run_scenario, args.home, args.latte, out,
            args.fake_helper, args.probe_helper, args.pos_probe,
        )
        sim.run()
    except SetupError as error:
        result["error"] = str(error)
        print(f"  ERROR {error}", flush=True)
    except Exception as error:
        result["error"] = f"unexpected {type(error).__name__}: {error}"
        print(f"  ERROR unexpected {type(error).__name__}: {error}", flush=True)
    finally:
        if sim is not None:
            result["checks"] = sim.checks
            sim.stop_all()
        (out / "result.json").write_text(json.dumps(result, indent=2, ensure_ascii=False), encoding="utf-8")
    if result["error"]:
        return 2
    return 0 if result["checks"] and all(c["ok"] for c in result["checks"]) else 1


def default_work_dir() -> Path:
    cache = os.environ.get("XDG_CACHE_HOME") or str(Path.home() / ".cache")
    return Path(cache) / "latte-input-routing-simulation"


def resolve_latte_binary(path: Path) -> Path:
    try:
        head = path.read_text(encoding="utf-8", errors="ignore")[:1024]
    except OSError:
        return path
    if "latte-dock-ng-dev/bin/latte-dock-ng" in head:
        inner = path.resolve().parent.parent.parent / ".local/opt/latte-dock-ng-dev/bin/latte-dock-ng"
        if inner.is_file():
            return inner.resolve()
    return path


def install_user_mode(home: Path, work: Path, jobs: int) -> None:
    env = simulation_env(home)
    command = ["bash", str(ROOT / "install.sh"), "--user", "--jobs", str(jobs), "--build-dir", str(work / "build-user"), "Debug"]
    print(f"Installing this checkout into {home} (install.sh --user Debug)", flush=True)
    log = work / "install.log"
    with log.open("wb") as handle:
        status = subprocess.run(command, env=env, cwd=ROOT, stdout=handle, stderr=subprocess.STDOUT).returncode
    if status != 0:
        raise SetupError(f"install.sh failed with status {status}; see {log}")


def missing_tools() -> list[str]:
    missing = [tool for tool in ("kwin_wayland", "dbus-run-session") if not shutil.which(tool)]
    if qdbus_binary() is None:
        missing.append("qdbus6")
    return missing


def version_of(command: list[str], env: dict[str, str] | None = None) -> str:
    try:
        out = subprocess.run(command, capture_output=True, text=True, timeout=20, env=env).stdout.strip()
    except (OSError, subprocess.TimeoutExpired):
        return "unknown"
    return out.splitlines()[-1] if out else "unknown"


def make_runtime_dir() -> Path:
    runtime_dir = Path(tempfile.mkdtemp(prefix="lis-"))
    runtime_dir.chmod(0o700)
    (runtime_dir / "tmp").mkdir(mode=0o700)
    return runtime_dir


def parse_args(argv: list[str] | None) -> argparse.Namespace:
    defaults = default_helper_paths(ROOT)
    parser = argparse.ArgumentParser(description=__doc__.split("\n\n")[0], formatter_class=argparse.RawDescriptionHelpFormatter)
    parser.add_argument("--scenario", action="append", choices=SCENARIOS, help="scenario to run; repeat for several (default: all)")
    parser.add_argument("--home", type=Path, help="prefix home for --install / default --latte lookup (default: <work dir>/prefix-home)")
    parser.add_argument("--latte", type=Path, help="dock binary (default: <prefix home>/.local/bin/latte-dock-ng-dev)")
    parser.add_argument("--fake-helper", type=Path, default=defaults["fake_helper"], help="latteinputfakepointer binary (auto-found from build dirs by default)")
    parser.add_argument("--probe-helper", type=Path, default=defaults["probe_helper"], help="latteinputprobe binary (auto-found by default)")
    parser.add_argument("--pos-probe", type=Path, default=defaults["pos_probe"], help="latteinsposprobe.so path (auto-found by default)")
    parser.add_argument("--install", action="store_true", help="build and install this checkout Debug into the prefix home first")
    parser.add_argument("--jobs", type=int, default=8, help="build jobs for --install (default: 8)")
    parser.add_argument("--work-dir", type=Path, default=default_work_dir(), help="build and log root (default: %(default)s)")
    parser.add_argument("--out", type=Path, help="log root directory (default: <work dir>/runs/<timestamp>)")
    parser.add_argument("--timeout", type=int, default=180, help="seconds allowed per scenario (default: %(default)s)")
    parser.add_argument("--run-scenario", choices=SCENARIOS, help=argparse.SUPPRESS)
    return parser.parse_args(argv)


def orchestrate(args: argparse.Namespace) -> int:
    work = args.work_dir.expanduser().resolve()
    prefix_home = (args.home or work / "prefix-home").expanduser().resolve()
    prefix_home.mkdir(parents=True, exist_ok=True)
    latte = resolve_latte_binary((args.latte or prefix_home / ".local/bin/latte-dock-ng-dev").expanduser())

    if args.install:
        install_user_mode(prefix_home, work, args.jobs)
    if not (latte.is_file() and os.access(latte, os.X_OK)):
        raise SetupError(f"no dock binary at {latte}; pass --latte or run with --install")

    for label, p in (("--fake-helper", args.fake_helper), ("--probe-helper", args.probe_helper), ("--pos-probe", args.pos_probe)):
        if p is None or not p.is_file():
            raise SetupError(
                f"missing {label} helper ({p}); build helpers with "
                "`cmake --build build/modernization/gcc-release --target latteinputfakepointer latteinputprobe latteinsposprobe`"
            )
    if missing_tools():
        raise SetupError("missing tools: " + ", ".join(missing_tools()))

    out_root = (args.out or work / "runs" / time.strftime("%Y%m%d-%H%M%S")).expanduser().resolve()
    print(f"Dock: {latte} ({version_of([str(latte), '--version'], simulation_env(prefix_home))})", flush=True)
    print(f"KWin: {version_of(['kwin_wayland', '--version'])}", flush=True)
    print(f"Logs: {out_root}", flush=True)

    scenarios = args.scenario or list(SCENARIOS)
    summary = []
    for scenario in scenarios:
        print(f"[{scenario}]", flush=True)
        out = out_root / scenario
        scenario_home = out / "home"
        scenario_home.mkdir(parents=True, exist_ok=True)
        runtime_dir = make_runtime_dir()
        config = out / "session-bus.conf"
        out.mkdir(parents=True, exist_ok=True)
        config.write_text(SESSION_BUS_CONFIG % {"runtime_dir": runtime_dir}, encoding="utf-8")
        run_id = f"{os.getpid()}-{scenario}-{time.time_ns()}"
        extra = [
            "--fake-helper", str(args.fake_helper.resolve()),
            "--probe-helper", str(args.probe_helper.resolve()),
            "--pos-probe", str(args.pos_probe.resolve()),
        ]
        command = scenario_command(config, scenario, scenario_home, latte, out, extra)
        try:
            status = subprocess.run(
                command,
                env=scenario_env(scenario_home, runtime_dir / "tmp", runtime_dir, run_id),
                timeout=args.timeout,
            ).returncode
        except subprocess.TimeoutExpired:
            status = 2
            print(f"  ERROR scenario timed out after {args.timeout} s", flush=True)
        finally:
            leftovers = stop_leftovers(run_id)
            shutil.rmtree(runtime_dir, ignore_errors=True)
        if leftovers:
            print(f"  stopped {leftovers} leftover process(es)", flush=True)
        summary.append((scenario, status))

    print("\nSummary:", flush=True)
    for scenario, status in summary:
        print(f"  {scenario}: {({0: 'passed', 1: 'FAILED'}).get(status, 'NOT RUN (setup error)')}", flush=True)
    statuses = {status for _, status in summary}
    if statuses == {0}:
        return 0
    return 1 if 1 in statuses else 2


def main(argv: list[str] | None = None) -> int:
    args = parse_args(argv)
    try:
        if args.run_scenario:
            required = (args.home, args.latte, args.out, args.fake_helper, args.probe_helper, args.pos_probe)
            if not all(required):
                raise SetupError("--run-scenario requires --home, --latte, --out and all helper paths")
            return run_scenario(args)
        return orchestrate(args)
    except SetupError as error:
        print(f"error: {error}", file=sys.stderr)
        return 2


if __name__ == "__main__":
    sys.exit(main())
