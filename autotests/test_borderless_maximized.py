#!/usr/bin/env python3
import argparse
from datetime import datetime
import os
from pathlib import Path
import re
import subprocess
import tempfile
import time

parser = argparse.ArgumentParser()
parser.add_argument("--kwin", required=True)
parser.add_argument("--qdbus", required=True)
parser.add_argument("--receiver", required=True)
parser.add_argument("--window", required=True)
parser.add_argument("--provider", required=True)
args = parser.parse_args()
run_started = datetime.now().isoformat()

processes = []
script_counter = 0
provider_name = "latte-borderless-autotest-provider"


def start_process(command, env, stdout=subprocess.DEVNULL):
    process = subprocess.Popen(command, env=env, stdout=stdout, stderr=subprocess.STDOUT)
    processes.append(process)
    return process


def stop_process(process):
    if process is None:
        return
    if process in processes:
        processes.remove(process)
    if process.poll() is None:
        process.terminate()
        try:
            process.wait(timeout=3)
        except subprocess.TimeoutExpired:
            process.kill()
            process.wait(timeout=3)


with tempfile.TemporaryDirectory(prefix="latte-borderless-autotest-") as temporary:
    root = Path(temporary)
    config = root / "config"
    data = root / "data"
    runtime = root / "runtime"
    policy_file = root / "policy-enabled"
    kwin_log_path = root / "kwin.log"
    for directory in (config, data, runtime):
        directory.mkdir()
    runtime.chmod(0o700)
    env = os.environ.copy()
    env.update({
        "XDG_CONFIG_HOME": str(config),
        "XDG_DATA_HOME": str(data),
        "XDG_RUNTIME_DIR": str(runtime),
        "QT_LOGGING_RULES": "js.debug=true;kwin_scripting=true",
        "QT_FORCE_STDERR_LOGGING": "1",
        "QT_QPA_PLATFORM": "wayland",
    })
    kwin_log = kwin_log_path.open("w")
    kwin = start_process([
        args.kwin, "--virtual", "--width", "1280", "--height", "800", "--socket", "latte-borderless-autotest"
    ], env, kwin_log)
    receiver = None
    try:
        socket_path = runtime / "latte-borderless-autotest"
        deadline = time.monotonic() + 25
        while not socket_path.exists():
            if kwin.poll() is not None:
                raise RuntimeError(f"KWin exited during startup: {kwin.returncode}")
            if time.monotonic() >= deadline:
                raise TimeoutError("KWin did not create its Wayland socket within 25 seconds")
            time.sleep(0.2)
        env["WAYLAND_DISPLAY"] = "latte-borderless-autotest"
        for caption in ("First", "Second", "Third"):
            start_process([args.window, caption], env)
        time.sleep(3)
        policy_file.touch()

        def qdbus(*arguments):
            return subprocess.check_output([args.qdbus, *arguments], env=env, text=True).strip()

        def run_js(name, body):
            global script_counter
            script_counter += 1
            path = root / f"{script_counter}-{name}.js"
            path.write_text(body)
            qdbus("org.kde.KWin", "/Scripting", "org.kde.kwin.Scripting.loadScript", str(path), f"borderless-autotest-{script_counter}")
            qdbus("org.kde.KWin", "/Scripting", "org.kde.kwin.Scripting.start")
            time.sleep(0.4)

        def start_receiver():
            nonlocal_receiver = start_process([args.receiver, str(policy_file)], env)
            time.sleep(0.3)
            return nonlocal_receiver

        def load_provider():
            # KWin reconciles installed script IDs against its config on start().
            qdbus("org.kde.KWin", "/Scripting", "org.kde.kwin.Scripting.unloadScript", provider_name)
            qdbus("org.kde.KWin", "/Scripting", "org.kde.kwin.Scripting.loadDeclarativeScript", args.provider, provider_name)
            qdbus("org.kde.KWin", "/Scripting", "org.kde.kwin.Scripting.start")
            time.sleep(0.8)

        def window_operation(caption, statement):
            run_js("window-operation", f'''var windows = workspace.windowList();
for (var index = 0; index < windows.length; ++index) {{
    if (String(windows[index].caption).indexOf("{caption}") >= 0) {{
        {statement}
    }}
}}''')

        def report():
            run_js("report", '''var windows = workspace.windowList();
for (var index = 0; index < windows.length; ++index) {
    var window = windows[index];
    if (window.normalWindow) {
        print("BORDERLESS_STATE " + window.caption + " id=" + window.internalId + " noBorder=" + window.noBorder + " maximizeMode=" + window.maximizeMode + " fullScreen=" + window.fullScreen + " normal=" + window.normalWindow);
    }
}''')
            states = {}
            log_text = kwin_log_path.read_text()
            try:
                log_text += subprocess.check_output(["journalctl", "--user", "--since", run_started, "-n", "200", "--no-pager"], text=True)
            except (FileNotFoundError, subprocess.CalledProcessError):
                pass
            pattern = re.compile(r"BORDERLESS_STATE (.*) id=(\{[^}]+\}) noBorder=(true|false) maximizeMode=(\d+) fullScreen=(true|false) normal=(true|false)")
            for line in log_text.splitlines():
                match = pattern.search(line)
                if match:
                    states[match.group(1)] = {
                        "noBorder": match.group(3) == "true",
                        "maximizeMode": int(match.group(4)),
                        "fullScreen": match.group(5) == "true",
                    }
            return states

        def expect(caption, no_border, maximize_mode=None, full_screen=None):
            state = report()[caption]
            assert state["noBorder"] == no_border, (caption, state)
            if maximize_mode is not None:
                assert state["maximizeMode"] == maximize_mode, (caption, state)
            if full_screen is not None:
                assert state["fullScreen"] == full_screen, (caption, state)

        expected_windows = {"First", "Second", "Third"}
        deadline = time.monotonic() + 25
        while True:
            try:
                if expected_windows.issubset(report().keys()):
                    break
            except (subprocess.CalledProcessError, KeyError):
                pass
            if time.monotonic() >= deadline:
                raise TimeoutError(f"Windows did not map within 25 seconds: {kwin_log_path.read_text()}")
            time.sleep(0.2)

        receiver = start_receiver()
        window_operation("Third", "windows[index].noBorder = true;")
        load_provider()
        window_operation("First", "windows[index].setMaximize(true, true);")
        window_operation("Second", "windows[index].setMaximize(true, true);")
        expect("First", True, 3)
        expect("Second", True, 3)
        expect("Third", True, 0)

        window_operation("First", "windows[index].noBorder = false;")
        window_operation("First", "windows[index].setMaximize(true, true);")
        expect("First", False, 3)
        expect("Second", True, 3)

        window_operation("Second", "windows[index].setMaximize(false, false);")
        window_operation("Third", "windows[index].setMaximize(false, false);")
        window_operation("Second", "windows[index].setMaximize(true, true);")
        expect("Second", True, 3)
        qdbus("org.kde.KWin", "/Scripting", "org.kde.kwin.Scripting.unloadScript", provider_name)
        expect("First", False, 3)
        expect("Second", False, 3)
        expect("Third", True, 0)

        load_provider()
        stop_process(receiver)
        receiver = None
        time.sleep(2)
        expect("First", False, 3)
        expect("Second", False, 3)
        expect("Third", True, 0)

        policy_file.unlink()
        receiver = start_receiver()
        load_provider()
        expect("Second", False, 3)
        policy_file.touch()
        time.sleep(1)
        expect("Second", True, 3)
        policy_file.unlink()
        time.sleep(1)
        expect("Second", False, 3)

        policy_file.touch()
        time.sleep(1)
        window_operation("Second", "windows[index].fullScreen = true;")
        expect("Second", False, 3, True)
        window_operation("Second", "windows[index].fullScreen = false;")
        expect("Second", True, 3, False)
        window_operation("Second", "windows[index].setMaximize(true, false);")
        expect("Second", False, 1)
        window_operation("Second", "windows[index].setMaximize(true, true);")
        expect("Second", True, 3)
        delay = policy_file.with_suffix(".delay")
        pending = policy_file.with_suffix(".pending")
        delay.touch()
        deadline = time.monotonic() + 3
        while not pending.exists():
            if time.monotonic() >= deadline:
                raise TimeoutError("Policy receiver did not delay its reply")
            time.sleep(0.02)
        policy_file.unlink()
        time.sleep(2.4)
        expect("Second", False, 3)
        delay.unlink()
        print("borderlessmaximizedtest: OK")
    except Exception:
        print(kwin_log_path.read_text())
        raise
    finally:
        stop_process(receiver)
        for process in list(processes):
            stop_process(process)
        stop_process(kwin)
        kwin_log.close()
