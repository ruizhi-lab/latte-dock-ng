#!/usr/bin/env python3
"""Run Latte preset build/test/QML gates sequentially without pipe exit masking."""

import argparse
import json
from pathlib import Path
import subprocess
import sys
import time
from typing import Any, Dict, List, Optional, Tuple


def repo_root_from_script() -> Path:
    for parent in Path(__file__).resolve().parents:
        if (parent / "CMakePresets.json").is_file():
            return parent
    raise RuntimeError("CMakePresets.json not found above script location")


def load_presets(root: Path) -> Dict[str, Any]:
    return json.loads((root / "CMakePresets.json").read_text(encoding="utf-8"))


def preset_entry(presets: Dict[str, Any], name: str, section: str = "configurePresets") -> Dict[str, Any]:
    by_name = {item["name"]: item for item in presets.get(section, []) if "name" in item}

    def resolve(item_name: str, seen: set) -> Dict[str, Any]:
        if item_name in seen:
            raise ValueError("Preset inherits cycle involving %s" % item_name)
        if item_name not in by_name:
            raise KeyError("Preset not found in %s: %s" % (section, item_name))
        item = by_name[item_name]
        parents = item.get("inherits", [])
        if isinstance(parents, str):
            parents = [parents]
        merged = {}  # type: Dict[str, Any]
        for parent in parents:
            merged.update(resolve(parent, seen | {item_name}))
        for key, value in item.items():
            if key == "inherits":
                continue
            if key in ("cacheVariables", "environment") and isinstance(value, dict) and isinstance(merged.get(key), dict):
                combined = dict(merged[key])
                combined.update(value)
                merged[key] = combined
            else:
                merged[key] = value
        return merged

    return resolve(name, set())


def preset_binary_dir(root: Path, presets: Dict[str, Any], name: str) -> Path:
    entry = preset_entry(presets, name)
    raw = entry.get("binaryDir")
    if not raw:
        raise KeyError("Preset %s has no binaryDir" % name)
    resolved = raw.replace("${sourceDir}", str(root)).replace("${presetName}", name)
    return Path(resolved)


def parse_ctest_summary(text: str) -> Dict[str, Any]:
    import re

    passed_pct = None
    failed = None
    total = None
    m_pct = re.search(r"(\d+(?:\.\d+)?)%\s+tests passed", text)
    if m_pct:
        passed_pct = float(m_pct.group(1))
    m_fail = re.search(r"(\d+)\s+tests failed out of\s+(\d+)", text)
    if m_fail:
        failed = int(m_fail.group(1))
        total = int(m_fail.group(2))
    return {"passed_pct": passed_pct, "failed": failed, "total": total}


def run_logged(cmd: List[str], cwd: Path, log_path: Path, timeout: Optional[float] = None) -> Tuple[int, float]:
    log_path.parent.mkdir(parents=True, exist_ok=True)
    start = time.monotonic()
    with log_path.open("w", encoding="utf-8") as handle:
        proc = subprocess.run(cmd, cwd=str(cwd), stdout=handle, stderr=subprocess.STDOUT, text=True, timeout=timeout)
    return proc.returncode, time.monotonic() - start


def tail_lines(path: Path, count: int = 40) -> str:
    lines = path.read_text(encoding="utf-8", errors="replace").splitlines()
    return "\n".join(lines[-count:])


def check_qml_tree_clean(root: Path) -> List[str]:
    proc = subprocess.run(["git", "status", "--porcelain", "--", "*.qml"], cwd=str(root), stdout=subprocess.PIPE, text=True, check=True)
    return [line for line in proc.stdout.splitlines() if line.strip()]


def main(argv: Optional[List[str]] = None) -> int:
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--root", type=Path, default=None, help="Repository root (default: auto-detect)")
    parser.add_argument("--presets", nargs="+", default=["gcc-debug", "clang-debug"], help="CMake presets (default: gcc-debug clang-debug)")
    parser.add_argument("--logs-dir", type=Path, default=None, help="Directory for full build/ctest logs")
    parser.add_argument("--qml-lint", action="store_true", help="Also run qmllint-local-check.sh after builds")
    parser.add_argument("--qml-lint-preset", default="gcc-debug", help="Preset build dir used for qmllint (default gcc-debug)")
    parser.add_argument("--record-qml", action="store_true", help="Record local qmllint baseline before building (requires clean QML tree)")
    parser.add_argument("--skip-tests", action="store_true", help="Only configure and build (not the default required gate)")
    args = parser.parse_args(argv)

    root = args.root.resolve() if args.root else repo_root_from_script()
    presets = load_presets(root)
    logs_dir = args.logs_dir or (root / "build" / "preset-check-logs")

    try:
        if args.record_qml:
            dirty = check_qml_tree_clean(root)
            if dirty:
                print("QML tree is not clean; record on clean tree first:", file=sys.stderr)
                for line in dirty:
                    print("  " + line, file=sys.stderr)
                return 2
            bin_dir = preset_binary_dir(root, presets, args.qml_lint_preset)
            rc, elapsed = run_logged(
                ["bash", "scripts/qmllint-local-check.sh", str(bin_dir), "--record"],
                root, logs_dir / (args.qml_lint_preset + ".qmllint-record.log"),
            )
            print("qmllint record rc=%d (%.1fs)" % (rc, elapsed))
            if rc != 0:
                print(tail_lines(logs_dir / (args.qml_lint_preset + ".qmllint-record.log")), file=sys.stderr)
                return rc

        for name in args.presets:
            steps = [
                ("configure", ["cmake", "--preset", name]),
                ("build", ["cmake", "--build", "--preset", name]),
            ]
            if not args.skip_tests:
                steps.append(("ctest", ["ctest", "--preset", name]))
            for label, cmd in steps:
                log_path = logs_dir / ("%s.%s.log" % (name, label))
                rc, elapsed = run_logged(cmd, root, log_path)
                print("%s %s rc=%d (%.1fs) log=%s" % (name, label, rc, elapsed, log_path), flush=True)
                if rc != 0:
                    print(tail_lines(log_path), file=sys.stderr)
                    return rc
        if args.qml_lint:
            bin_dir = preset_binary_dir(root, presets, args.qml_lint_preset)
            log_path = logs_dir / (args.qml_lint_preset + ".qmllint.log")
            rc, elapsed = run_logged(["bash", "scripts/qmllint-local-check.sh", str(bin_dir)], root, log_path)
            print("qml-lint (%s) rc=%d (%.1fs)" % (args.qml_lint_preset, rc, elapsed), flush=True)
            if rc != 0:
                print(tail_lines(log_path), file=sys.stderr)
                return rc
    except (OSError, KeyError, ValueError, subprocess.TimeoutExpired) as exc:
        print("run_preset_checks: %s" % exc, file=sys.stderr)
        return 2
    return 0


if __name__ == "__main__":
    sys.exit(main())
