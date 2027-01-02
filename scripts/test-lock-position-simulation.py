#!/usr/bin/env python3
"""Simulate KWin moving dock windows internally after lock/power cycles.

On Wayland QWindow::position() does not track positions KWin applies on its own
(lock screen, display power cycle, internal rearrange), and PlasmaShellSurface
ignores a setPosition() value equal to its last commit. Positioner (#68 fix
3f82f4216) tracks PlasmaWindow geometry and pulls a displaced dock back to its
intended edge position with two distinct surface positions in separate commits.

Each scenario runs on a private session bus (dbus-run-session with a config that
has no service directories), its own `kwin_wayland --virtual --no-lockscreen`, a
fresh isolated HOME / XDG tree and a short private XDG_RUNTIME_DIR / TMPDIR. Every
child inherits a unique run marker in its environment and leftover processes
matching that exact marker are stopped at scenario end. The dock is never
started with --replace and is never run on the desktop's session bus.

To let KWin grant org_kde_plasma_window_management (which Positioner needs to
observe PlasmaWindow geometry), the script seeds
<home>/.local/share/applications/org.kde.latte-dock.desktop with Exec=<latte> and
X-KDE-Wayland-Interfaces and puts <home>/.local/share first in XDG_DATA_DIRS for
both KWin and the dock. Without that privilege position tracking is absent, so
the scenario refuses to report a normal pass (exit 2); use --negative-control to
verify the harness fails when position tracking is absent.

Scenarios:
  edge-nudge            displaces the bottom dock along x only, y only and
                        diagonally via KWin scripting (internal compositor move),
                        checks the move happened, the dock returns within the
                        +/-1 px position tolerance, then stays put for 2 s.
  title-prefix-isolation uses containments 1 and 12 so window titles are #view#1
                        and #view#12 (shared prefix without space): moving each
                        dock pulls that dock back without moving or binding to
                        the other one.

Exit status: 0 when checks passed (or negative control failed to restore as
expected), 1 on a failed check, 2 on setup error. `lockpositionsimulationtest`
covers the parsers and safety guards in ctest without KWin or a bus.
"""

from __future__ import annotations

import argparse
from collections.abc import Mapping
from dataclasses import dataclass
import json
import os
from pathlib import Path
import re
import shutil
import signal
import subprocess
import sys
import tempfile
import time


ROOT = Path(__file__).resolve().parents[1]
SCENARIOS = ("edge-nudge", "title-prefix-isolation")

WAYLAND_SOCKET = "wayland-latte-posim"
SCREEN_WIDTH = 1920
SCREEN_HEIGHT = 1080
POSITION_TOLERANCE_PX = 1
STABLE_SAMPLES = 4
STABLE_INTERVAL_S = 0.5
RESTORE_TIMEOUT_S = 12.0

PRIVATE_BUS_MARKER = "LATTE_POSITION_SIM_PRIVATE_BUS"
PARENT_BUS_VARIABLE = "LATTE_POSITION_SIM_PARENT_BUS"
RUN_MARKER = "LATTE_POSITION_SIM_RUN"

SESSION_BUS_CONFIG = """<!DOCTYPE busconfig PUBLIC "-//freedesktop//DTD D-Bus Bus Configuration 1.0//EN"
 "http://www.freedesktop.org/standards/dbus/1.0/busconfig.dtd">
<!-- Private bus of one position simulation; no service directories so D-Bus
     activation can never start desktop services with the simulation env. -->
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

POSITION_LINE = re.compile(
    r"LATTESIM (?P<tag>\S+) WIN (?P<key>#view#\d+) (?P<x>-?\d+) (?P<y>-?\d+) (?P<w>-?\d+) (?P<h>-?\d+)\s*$"
)
END_LINE = re.compile(r"LATTESIM (?P<tag>\S+) END\s*$")
MOVE_LINE = re.compile(
    r"LATTESIM (?P<tag>\S+) MOVE (?P<key>#view#\d+) (?P<bx>-?\d+) (?P<by>-?\d+) (?P<ax>-?\d+) (?P<ay>-?\d+)\s*$"
)
NOTFOUND_LINE = re.compile(r"LATTESIM (?P<tag>\S+) NOTFOUND\s*$")
DENIED_INTERFACE_LINE = re.compile(r'Interface "([^"]+)" not in X-KDE-Wayland-Interfaces')
VIEW_TOKEN = re.compile(r"^(#view#\d+)(?:\s|$)")

X_KDE_WAYLAND_INTERFACES = "org_kde_plasma_window_management,org_kde_kwin_keystate,zkde_screencast_unstable_v1"


class SetupError(Exception):
    """The simulation could not be set up; no check result is meaningful."""


@dataclass(frozen=True)
class RectPos:
    x: int
    y: int
    w: int
    h: int

    @property
    def xy(self) -> tuple[int, int]:
        return (self.x, self.y)


def position_within(actual_xy: tuple[int, int], expected_xy: tuple[int, int], tolerance: int) -> bool:
    return abs(actual_xy[0] - expected_xy[0]) <= tolerance and abs(actual_xy[1] - expected_xy[1]) <= tolerance


def on_screen_rect(rect: RectPos, screen_w: int = SCREEN_WIDTH, screen_h: int = SCREEN_HEIGHT) -> bool:
    return rect.w > 0 and rect.h > 0 and 0 <= rect.x < screen_w and 0 <= rect.y < screen_h


def is_dock_main_window(caption: str) -> str | None:
    match = VIEW_TOKEN.match(caption or "")
    return match.group(1) if match else None


def parse_window_positions(log: str, tag: str) -> dict[str, RectPos] | None:
    positions: dict[str, RectPos] = {}
    finished = False
    for line in log.splitlines():
        end = END_LINE.search(line)
        if end and end.group("tag") == tag:
            finished = True
            continue
        match = POSITION_LINE.search(line)
        if match and match.group("tag") == tag:
            positions[match.group("key")] = RectPos(
                int(match.group("x")), int(match.group("y")), int(match.group("w")), int(match.group("h"))
            )
    return positions if finished else None


def parse_move(log: str, tag: str, expected_key: str) -> tuple[tuple[int, int], tuple[int, int]] | None:
    moved = None
    finished = False
    not_found = False
    for line in log.splitlines():
        end = END_LINE.search(line)
        if end and end.group("tag") == tag:
            finished = True
            continue
        nf = NOTFOUND_LINE.search(line)
        if nf and nf.group("tag") == tag:
            not_found = True
            continue
        match = MOVE_LINE.search(line)
        if match and match.group("tag") == tag and match.group("key") == expected_key:
            moved = ((int(match.group("bx")), int(match.group("by"))), (int(match.group("ax")), int(match.group("ay"))))
    if not finished or not_found or moved is None:
        return None
    return moved


def denied_wayland_interfaces(kwin_log: str) -> list[str]:
    return DENIED_INTERFACE_LINE.findall(kwin_log)


def has_window_management_denial(kwin_log: str) -> bool:
    return "org_kde_plasma_window_management" in denied_wayland_interfaces(kwin_log)


def environ_has_marker(environ_bytes: bytes, run_id: str) -> bool:
    if not run_id:
        return False
    needle = f"{RUN_MARKER}={run_id}".encode("utf-8")
    return needle in environ_bytes.split(b"\0")


def require_private_bus(env: Mapping[str, str] | None = None) -> None:
    e = os.environ if env is None else env
    address = e.get("DBUS_SESSION_BUS_ADDRESS", "")
    parent = e.get(PARENT_BUS_VARIABLE, "")
    if e.get(PRIVATE_BUS_MARKER) != "1" or not address or address == parent:
        raise SetupError("not on the scenario's private session bus; refusing to run")


def _containment_block(cid: int, aid: int, name: str, location: int) -> str:
    return f"""[Containments][{cid}]
activityId=
dockWindowBehavior=true
enableKWinEdges=true
formfactor=2
immutability=1
isPreferredForShortcuts=false
lastScreen=-1
layoutId=
location={location}
name={name}
onPrimary=true
plugin=org.kde.latte.containment
raiseOnActivityChange=false
raiseOnDesktopChange=false
timerHide=700
timerShow=200
viewType=0
visibility=0
wallpaperplugin=org.kde.image

[Containments][{cid}][Applets][{aid}]
immutability=1
plugin=org.kde.latte.plasmoid

[Containments][{cid}][Applets][{aid}][Configuration]
PreloadWeight=0

[Containments][{cid}][Applets][{aid}][Configuration][General]
isInLatteDock=true

[Containments][{cid}][ConfigDialog]
DialogHeight=600
DialogWidth=586

[Containments][{cid}][Configuration]
PreloadWeight=0

[Containments][{cid}][General]
advanced=false
alignmentUpgraded=true
appletOrder={aid}
configurationSticker=true
panelSize=6
shadowOpacity=60
shadowSize=45
shadows=All
shadowsUpgraded=true
tasksUpgraded=true
titleTooltips=true
zoomLevel=17

[Containments][{cid}][Indicator]
customType=
enabled=true
type=org.kde.latte.default
"""


def build_layout(scenario: str) -> str:
    if scenario == "edge-nudge":
        blocks = [_containment_block(1, 11, "PosSim Bottom", 4)]
    elif scenario == "title-prefix-isolation":
        blocks = [
            _containment_block(1, 11, "PosSim Bottom", 4),
            _containment_block(12, 121, "PosSim Left Twelve", 5),
        ]
    else:
        raise ValueError(f"unknown scenario: {scenario}")

    header = (
        "[ActionPlugins][1]\n"
        "RightButton;NoModifier=org.kde.latte.contextmenu\n\n"
    )
    footer = (
        "[LayoutSettings]\n"
        "activities=\n"
        "backgroundStyle=0\n"
        "color=blue\n"
        "customBackground=\n"
        "customTextColor=\n"
        "icon=\n"
        "lastUsedActivity=\n"
        "launchers=\n"
        "popUpMargin=-1\n"
        "preferredForShortcutsTouched=false\n"
        "showInMenu=true\n"
        "version=2\n"
    )
    return header + "\n".join(blocks) + "\n" + footer


def build_desktop_file(latte: Path, privileged: bool = True) -> str:
    interfaces = X_KDE_WAYLAND_INTERFACES if privileged else "org_kde_kwin_keystate,zkde_screencast_unstable_v1"
    return (
        "[Desktop Entry]\n"
        "Type=Application\n"
        "Name=Latte Dock NG\n"
        f"Exec={latte}\n"
        "Icon=latte-dock\n"
        "Categories=Utility;\n"
        "NoDisplay=true\n"
        f"X-KDE-Wayland-Interfaces={interfaces}\n"
    )


def _dedup_paths(paths: list[str]) -> list[str]:
    seen: set[str] = set()
    result: list[str] = []
    for path in paths:
        if path and path not in seen:
            seen.add(path)
            result.append(path)
    return result


def resolve_latte_binary(path: Path) -> Path:
    """Resolve an install.sh Debug wrapper to its inner real binary for scenario HOMEs.

    install.sh --user Debug writes a wrapper at <home>/.local/bin/latte-dock-ng-dev
    that reads $HOME/.config/latte-dock-ng/dev-env.sh and execs a $HOME-based path.
    Scenarios run with a fresh HOME, so invoke the inner binary directly and set
    its QML, plugin and data search paths from its resolved prefix instead.
    """
    try:
        head = path.read_text(encoding="utf-8", errors="ignore")[:1024]
    except OSError:
        return path
    if "latte-dock-ng-dev/bin/latte-dock-ng" in head:
        inner = path.resolve().parent.parent.parent / ".local/opt/latte-dock-ng-dev/bin/latte-dock-ng"
        if inner.is_file():
            return inner.resolve()
    return path


def simulation_data_dirs(latte: Path, home: Path, base_data_dirs: str) -> str:
    prefix = latte.resolve().parent.parent
    candidates = [str(home / ".local/share"), str(prefix / "share"), base_data_dirs]
    paths: list[str] = []
    for entry in candidates:
        paths.extend(part for part in entry.split(":") if part)
    return ":".join(_dedup_paths(paths))


def prefix_search_paths(latte: Path, rel_candidates: list[str], current: str) -> str:
    prefix = latte.resolve().parent.parent
    paths = [str(prefix / rel) for rel in rel_candidates if (prefix / rel).is_dir()]
    paths.extend(part for part in current.split(":") if part)
    return ":".join(_dedup_paths(paths))


def qdbus_binary() -> str | None:
    for name in ("qdbus6", "qdbus-qt6", "qdbus"):
        if found := shutil.which(name):
            return found
    return None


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


def scenario_command(
    config_file: Path,
    scenario: str,
    home: Path,
    latte: Path,
    out: Path,
    extra_internal: list[str] | None = None,
) -> list[str]:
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
    cmd.extend(extra_internal or [])
    return cmd


class PositionSimulation:
    def __init__(self, scenario: str, home: Path, latte: Path, out: Path, unprivileged: bool):
        self.scenario = scenario
        self.home = home
        self.latte = latte
        self.out = out
        self.unprivileged = unprivileged
        self.out.mkdir(parents=True, exist_ok=True)
        self.runtime_dir = Path(os.environ["XDG_RUNTIME_DIR"])
        self.kwin_log_path = out / "kwin.log"
        self.latte_log_path = out / "latte.log"
        self.processes: dict[str, subprocess.Popen] = {}
        self.log_files = []
        self.checks: list[dict] = []
        self.seq = 0
        self.qdbus = qdbus_binary()

    def record(self, name: str, ok: bool, detail: str = "") -> bool:
        self.checks.append({"name": name, "ok": bool(ok), "detail": detail})
        print(f"  {'PASS' if ok else 'FAIL'} {name} {detail}".rstrip(), flush=True)
        return ok

    def env(self, wayland_client: bool) -> dict[str, str]:
        env = dict(os.environ)
        base_dirs = os.environ.get("XDG_DATA_DIRS", "/usr/local/share:/usr/share")
        env["XDG_DATA_HOME"] = str(self.home / ".local/share")
        env["XDG_DATA_DIRS"] = simulation_data_dirs(self.latte, self.home, base_dirs)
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
        latte = self.processes.get("latte")
        if latte and latte.poll() is None:
            latte.terminate()
            try:
                latte.wait(timeout=10)
            except subprocess.TimeoutExpired:
                latte.kill()
                latte.wait()
        for name, proc in self.processes.items():
            if name != "latte" and proc.poll() is None:
                proc.terminate()
        for proc in self.processes.values():
            try:
                proc.wait(timeout=6)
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
        apps = self.home / ".local/share/applications"
        apps.mkdir(parents=True, exist_ok=True)
        (apps / "org.kde.latte-dock.desktop").write_text(
            build_desktop_file(self.latte, privileged=not self.unprivileged), encoding="utf-8"
        )

    def start_kwin(self) -> None:
        kenv = self.env(wayland_client=False)
        kenv["QT_LOGGING_RULES"] = "kwin_core.debug=true;kwin_scripting.debug=true;js.debug=true"
        self.spawn(
            "kwin",
            [
                "kwin_wayland",
                "--virtual",
                "--width",
                str(SCREEN_WIDTH),
                "--height",
                str(SCREEN_HEIGHT),
                "--socket",
                WAYLAND_SOCKET,
                "--no-lockscreen",
                "--no-global-shortcuts",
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
                env=kenv,
                capture_output=True,
                timeout=5,
            )
            return r.returncode == 0

        if not self.wait_for(kwin_ready, 30):
            raise SetupError(f"kwin_wayland did not start; see {self.kwin_log_path}")

    def start_latte(self) -> None:
        self.spawn("latte", [str(self.latte)], self.env(wayland_client=True), self.latte_log_path)

    def kwin_log_text(self) -> str:
        try:
            return self.kwin_log_path.read_text(encoding="utf-8", errors="replace")
        except OSError:
            return ""

    def run_kwin_js(self, body: str, tag: str) -> None:
        self.seq += 1
        js = body.replace("@TAG@", tag).replace("@DOCKPID@", str(self.processes["latte"].pid))
        js_path = self.out / f"kwin-{tag}.js"
        js_path.write_text(js, encoding="utf-8")
        name = f"lattepos_{os.getpid()}_{self.seq}"
        env = self.env(wayland_client=False)
        subprocess.run([self.qdbus, "org.kde.KWin", "/Scripting", "loadScript", str(js_path), name],
                       env=env, capture_output=True, timeout=10)
        time.sleep(0.2)
        subprocess.run([self.qdbus, "org.kde.KWin", "/Scripting", "start"], env=env, capture_output=True, timeout=10)
        self.wait_for(lambda: f"LATTESIM {tag} END" in self.kwin_log_text(), 6, interval=0.08)
        subprocess.run([self.qdbus, "org.kde.KWin", "/Scripting", "unloadScript", name],
                       env=env, capture_output=True, timeout=10)

    def query_positions(self) -> dict[str, RectPos] | None:
        self.seq += 1
        tag = f"p{self.seq}"
        body = (
            "var ws = workspace.windowList();\n"
            "for (var i = 0; i < ws.length; ++i) {\n"
            "    var c = ws[i].caption || '';\n"
            "    var parts = c.split(' ');\n"
            "    if (ws[i].pid === @DOCKPID@ && parts[0].indexOf('#view#') === 0) {\n"
            "        var g = ws[i].frameGeometry;\n"
            "        print('LATTESIM @TAG@ WIN ' + parts[0] + ' ' + Math.round(g.x) + ' ' + Math.round(g.y)\n"
            "              + ' ' + Math.round(g.width) + ' ' + Math.round(g.height));\n"
            "    }\n"
            "}\n"
            "print('LATTESIM @TAG@ END');\n"
        )
        self.run_kwin_js(body, tag)
        return parse_window_positions(self.kwin_log_text(), tag)

    def move_window_internal(self, view_key: str, dx: int, dy: int) -> tuple[tuple[int, int], tuple[int, int]] | None:
        self.seq += 1
        tag = f"m{self.seq}"
        body = f"""var ws = workspace.windowList();
var found = false;
for (var i = 0; i < ws.length; ++i) {{
    var c = ws[i].caption || '';
    if (ws[i].pid === @DOCKPID@ && c.split(' ')[0] === '{view_key}') {{
        var g = ws[i].frameGeometry;
        var bx = Math.round(g.x), by = Math.round(g.y);
        ws[i].frameGeometry = {{x: bx + ({dx}), y: by + ({dy}), width: g.width, height: g.height}};
        var h = ws[i].frameGeometry;
        print('LATTESIM @TAG@ MOVE {view_key} ' + bx + ' ' + by + ' ' + Math.round(h.x) + ' ' + Math.round(h.y));
        found = true;
        break;
    }}
}}
if (!found) {{ print('LATTESIM @TAG@ NOTFOUND'); }}
print('LATTESIM @TAG@ END');
"""
        self.run_kwin_js(body, tag=tag)
        return parse_move(self.kwin_log_text(), tag, view_key)

    def wait_initial_window(self, view_key: str, timeout: float = 40.0) -> RectPos | None:
        """Wait until the window is on-screen and its position is stable across samples.

        Latte stages dock windows off-screen (e.g. -9999, -9303) during startup
        before applying the real edge geometry; moving or measuring there would
        confuse startup placement with position pull-back.
        """
        deadline = time.monotonic() + timeout
        prev_xy: tuple[int, int] | None = None
        while time.monotonic() < deadline:
            if self.processes["latte"].poll() is not None:
                self.record(
                    f"dock-stable-on-screen-{view_key}",
                    False,
                    f"dock exited with code {self.processes['latte'].returncode} before settling {view_key}",
                )
                return None
            pos = self.query_positions() or {}
            rect = pos.get(view_key)
            if rect is not None and on_screen_rect(rect):
                if prev_xy is not None and position_within(rect.xy, prev_xy, POSITION_TOLERANCE_PX):
                    self.record(f"dock-stable-on-screen-{view_key}", True, f"pos={rect.xy}")
                    return rect
                prev_xy = rect.xy
            else:
                prev_xy = None
            time.sleep(1.0)
        raise SetupError(f"main dock window {view_key} did not settle on-screen within {timeout:.0f} s")

    def exercise_dock(self, view_key: str, other_keys: list[str], moves: list[tuple[str, int, int]]) -> bool:
        initial = self.wait_initial_window(view_key)
        if initial is None:
            return False
        if not self.unprivileged:
            klog = self.kwin_log_text()
            denied = denied_wayland_interfaces(klog)
            self.record("plasma-window-management-not-denied", not has_window_management_denial(klog), f"denied={denied}")
            if "org_kde_plasma_window_management" in denied:
                raise SetupError("KWin denied org_kde_plasma_window_management; position tracking could not run")

        for label, dx, dy in moves:
            before_positions = self.query_positions() or {}
            expected_before = before_positions.get(view_key, initial).xy
            sibling_before = {k: before_positions[k].xy for k in other_keys if k in before_positions}
            moved = self.move_window_internal(view_key, dx, dy)
            applied = (
                moved is not None
                and moved[0] == expected_before
                and position_within(moved[1], (moved[0][0] + dx, moved[0][1] + dy), 4)
                and moved[1] != moved[0]
            )
            self.record(f"{view_key}-{label}-compositor-move-applied", applied, f"move={moved} expectedStart={expected_before}")

            def restored():
                pos = self.query_positions()
                if not pos or view_key not in pos:
                    return False
                return position_within(pos[view_key].xy, expected_before, POSITION_TOLERANCE_PX)

            ok_restore = bool(self.wait_for(restored, RESTORE_TIMEOUT_S, interval=0.4))
            after_positions = self.query_positions() or {}
            final_pos = after_positions.get(view_key)
            self.record(
                f"{view_key}-{label}-position-restored",
                ok_restore,
                f"target={expected_before} actual={final_pos.xy if final_pos else None}",
            )

            stable = ok_restore
            sibling_ok = True
            samples: list[tuple[int, int] | None] = []
            for _ in range(STABLE_SAMPLES):
                time.sleep(STABLE_INTERVAL_S)
                pos = self.query_positions() or {}
                cur = pos.get(view_key).xy if view_key in pos else None
                samples.append(cur)
                if cur is None or not position_within(cur, expected_before, POSITION_TOLERANCE_PX):
                    stable = False
                for key, base_xy in sibling_before.items():
                    sib = pos.get(key)
                    if sib is None or not position_within(sib.xy, base_xy, 2):
                        sibling_ok = False
            self.record(f"{view_key}-{label}-stable-no-drift", stable, f"samples={samples}")
            if other_keys:
                final_siblings = self.query_positions() or {}
                observed = {k: (final_siblings[k].xy if k in final_siblings else None) for k in sibling_before}
                self.record(
                    f"{view_key}-{label}-sibling-untouched",
                    sibling_ok and bool(sibling_before),
                    f"siblings={observed}",
                )
        return True

    def run(self) -> None:
        require_private_bus()
        self.seed_home()
        self.start_kwin()
        self.start_latte()
        completed = True
        if self.scenario == "edge-nudge":
            completed = self.exercise_dock("#view#1", [], [("x-only", 140, 0), ("y-only", 0, -90), ("diag", -120, -60)])
        elif self.scenario == "title-prefix-isolation":
            sibling_ready = self.wait_initial_window("#view#12") is not None
            first = self.exercise_dock("#view#1", ["#view#12"], [("prefix-1", 160, 0)]) if sibling_ready else False
            second = self.exercise_dock("#view#12", ["#view#1"], [("prefix-12", 0, -90)]) if first else False
            completed = first and second
        else:
            raise SetupError(f"unknown scenario {self.scenario}")

        latte_proc = self.processes["latte"]
        if latte_proc.poll() is not None:
            if completed:
                self.record("dock-still-running", False, f"exit code {latte_proc.returncode}")
            self.record("dock-still-running", True)
            latte_proc.terminate()
            try:
                rc = latte_proc.wait(timeout=10)
                self.record("dock-clean-exit-on-sigterm", rc == 0, f"rc={rc}")
            except subprocess.TimeoutExpired:
                self.record("dock-clean-exit-on-sigterm", False, "timeout on SIGTERM")


def run_negative_control(args: argparse.Namespace) -> int:
    """With PlasmaWindowManagement unprivileged, position tracking must not restore the move."""
    out: Path = args.out
    out.mkdir(parents=True, exist_ok=True)
    sim = PositionSimulation("edge-nudge", args.home, args.latte, out, unprivileged=True)
    result: dict = {"mode": "unprivileged-control", "checks": [], "error": None}
    try:
        require_private_bus()
        sim.seed_home()
        sim.start_kwin()
        sim.start_latte()
        initial = sim.wait_initial_window("#view#1")
        if initial is None:
            raise SetupError("main dock window exited before negative control could run")
        denied = sim.wait_for(
            lambda: has_window_management_denial(sim.kwin_log_text()), 10, interval=0.5
        )
        moved = sim.move_window_internal("#view#1", 140, 0)
        moved_applied = (
            moved is not None
            and moved[0] == initial.xy
            and position_within(moved[1], (moved[0][0] + 140, moved[0][1]), 4)
        )
        time.sleep(8.0)
        after = (sim.query_positions() or {}).get("#view#1")
        restored = after is not None and position_within(after.xy, initial.xy, POSITION_TOLERANCE_PX)
        # Negative control succeeds iff privilege WAS denied, move applied, and window did NOT pull back.
        ok = bool(denied and moved_applied and not restored and after is not None)
        result["checks"] = [
            {"name": "privilege-denied-as-intended", "ok": bool(denied)},
            {"name": "move-applied", "ok": moved_applied},
            {"name": "untracked-window-not-restored", "ok": after is not None and not restored},
        ]
        print(f"  negative control details: initial={initial} moved={moved} after={after}", flush=True)
        result["ok"] = ok
    except SetupError as error:
        result["error"] = str(error)
        result["ok"] = False
    finally:
        sim.stop_all()
        (out / "result.json").write_text(json.dumps(result, indent=2), encoding="utf-8")
    return 0 if result.get("ok") else 1


def run_scenario(args: argparse.Namespace) -> int:
    out: Path = args.out
    out.mkdir(parents=True, exist_ok=True)
    result: dict = {"scenario": args.run_scenario, "latte": str(args.latte), "checks": [], "error": None}
    simulation: PositionSimulation | None = None
    try:
        require_private_bus()
        simulation = PositionSimulation(args.run_scenario, args.home, args.latte, out, args.unprivileged_control)
        simulation.run()
    except SetupError as error:
        result["error"] = str(error)
        print(f"  ERROR {error}", flush=True)
    finally:
        if simulation is not None:
            result["checks"] = simulation.checks
            simulation.stop_all()
        (out / "result.json").write_text(json.dumps(result, indent=2, ensure_ascii=False), encoding="utf-8")
    if result["error"]:
        return 2
    return 0 if result["checks"] and all(c["ok"] for c in result["checks"]) else 1


def default_work_dir() -> Path:
    cache = os.environ.get("XDG_CACHE_HOME") or str(Path.home() / ".cache")
    return Path(cache) / "latte-lock-position-simulation"


def seed_kdeglobals(home: Path) -> None:
    kdeglobals = home / ".config/kdeglobals"
    if not kdeglobals.exists():
        kdeglobals.parent.mkdir(parents=True, exist_ok=True)
        kdeglobals.write_text("[General]\nColorScheme=BreezeLight\n", encoding="utf-8")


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
    runtime_dir = Path(tempfile.mkdtemp(prefix="lps-"))
    runtime_dir.chmod(0o700)
    (runtime_dir / "tmp").mkdir(mode=0o700)
    return runtime_dir


def parse_args(argv: list[str] | None) -> argparse.Namespace:
    parser = argparse.ArgumentParser(
        description=__doc__.split("\n\n")[0], formatter_class=argparse.RawDescriptionHelpFormatter
    )
    parser.add_argument("--scenario", action="append", choices=SCENARIOS, help="scenario to run; repeat for several (default: all)")
    parser.add_argument("--home", type=Path, help="prefix home for --install / default --latte lookup (default: <work dir>/prefix-home)")
    parser.add_argument("--latte", type=Path, help="dock binary to test (Debug wrapper scripts resolve to their inner binary; default: <prefix home>/.local/bin/latte-dock-ng-dev)")
    parser.add_argument("--install", action="store_true", help="first install this checkout into the prefix home via install.sh --user Debug")
    parser.add_argument("--jobs", type=int, default=8, help="build jobs for --install (default: 8)")
    parser.add_argument("--work-dir", type=Path, default=default_work_dir(), help="build and log root (default: %(default)s)")
    parser.add_argument("--out", type=Path, help="log root directory (default: <work dir>/runs/<timestamp>)")
    parser.add_argument("--timeout", type=int, default=180, help="seconds allowed per scenario (default: %(default)s)")
    parser.add_argument("--negative-control", action="store_true", help="run the unprivileged negative control (proves harness detects missing tracking)")
    parser.add_argument("--run-scenario", choices=SCENARIOS, help=argparse.SUPPRESS)
    parser.add_argument("--unprivileged-control", action="store_true", help=argparse.SUPPRESS)
    args = parser.parse_args(argv)
    if args.negative_control and args.run_scenario:
        parser.error("--negative-control cannot be combined with --run-scenario")
    return args


def orchestrate(args: argparse.Namespace) -> int:
    work = args.work_dir.expanduser().resolve()
    prefix_home = (args.home or work / "prefix-home").expanduser().resolve()
    prefix_home.mkdir(parents=True, exist_ok=True)
    latte = resolve_latte_binary((args.latte or prefix_home / ".local/bin/latte-dock-ng-dev").expanduser())

    if not args.install and not (latte.is_file() and os.access(latte, os.X_OK)):
        raise SetupError(f"no dock binary at {latte}; pass --latte or run with --install")
    if missing_tools():
        raise SetupError("missing tools: " + ", ".join(missing_tools()))
    if args.install:
        install_user_mode(prefix_home, work, args.jobs)
        if not (latte.is_file() and os.access(latte, os.X_OK)):
            raise SetupError(f"install completed without expected binary at {latte}")

    out_root = (args.out or work / "runs" / time.strftime("%Y%m%d-%H%M%S")).expanduser().resolve()
    print(f"Dock: {latte} ({version_of([str(latte), '--version'], simulation_env(prefix_home))})", flush=True)
    print(f"KWin: {version_of(['kwin_wayland', '--version'])}", flush=True)
    print(f"Logs: {out_root}", flush=True)

    if args.negative_control:
        scenarios: list[str] = ["edge-nudge"]
    else:
        scenarios = args.scenario or list(SCENARIOS)

    summary = []
    for scenario in scenarios:
        print(f"[{scenario}{' (negative control)' if args.negative_control else ''}]", flush=True)
        out = out_root / (scenario + ("-negative" if args.negative_control else ""))
        scenario_home = out / "home"
        scenario_home.mkdir(parents=True, exist_ok=True)
        seed_kdeglobals(scenario_home)
        runtime_dir = make_runtime_dir()
        config = out / "session-bus.conf"
        out.mkdir(parents=True, exist_ok=True)
        config.write_text(SESSION_BUS_CONFIG % {"runtime_dir": runtime_dir}, encoding="utf-8")
        run_id = f"{os.getpid()}-{scenario}-{time.time_ns()}"
        extra = ["--unprivileged-control"] if args.negative_control else []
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
            if not (args.home and args.latte and args.out):
                raise SetupError("--run-scenario requires --home, --latte and --out")
            if args.unprivileged_control:
                if args.run_scenario != "edge-nudge":
                    raise SetupError("unprivileged control only supports edge-nudge")
                return run_negative_control(args)
            return run_scenario(args)
        return orchestrate(args)
    except SetupError as error:
        print(f"error: {error}", file=sys.stderr)
        return 2


if __name__ == "__main__":
    sys.exit(main())
