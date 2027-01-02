#!/usr/bin/env python3
"""Safe teardown checks for Latte Plasma runtime retests (stdlib only).

Checks coredump deltas, clean-quit log markers, and stops only an exact
systemd user unit (never uses pkill patterns).
"""

import argparse
import json
import re
import subprocess
import sys
import time
from typing import Any, Callable, Dict, List, Optional

DEFAULT_REQUIRED_MARKERS = [
    "KSignalHandler received signal 15",
    "calling quit()",
    "Latte Corona - deleted",
    "QuickWindowSystem destructed",
]
DEFAULT_FORBIDDEN_MARKERS = ["Fatal", "ASSERT", "Segmentation", "KCrash"]
UNIT_NAME_RE = re.compile(r"^[A-Za-z0-9_.@-]+\.(service|scope)$")


def parse_coredump_json(text: str) -> List[Dict[str, Any]]:
    """Parse JSON arrays from one or more coredumpctl --json outputs, or text lines."""
    stripped = text.strip()
    if not stripped:
        return []
    decoder = json.JSONDecoder()
    records = []  # type: List[Dict[str, Any]]
    if stripped.startswith("["):
        pos = 0
        length = len(stripped)
        while pos < length:
            while pos < length and stripped[pos].isspace():
                pos += 1
            if pos >= length:
                break
            try:
                chunk, end = decoder.raw_decode(stripped, pos)
            except ValueError:
                break
            if isinstance(chunk, list):
                records.extend(item for item in chunk if isinstance(item, dict))
            pos = end
        if records:
            return records
    return [{"line": line.strip()} for line in stripped.splitlines() if line.strip()]


def core_key(record: Dict[str, Any]) -> Any:
    if "line" in record:
        return ("line", record["line"])
    return ("json", record.get("time"), record.get("pid"), record.get("exe"))


def diff_cores(
    baseline: List[Dict[str, Any]],
    current: List[Dict[str, Any]],
    exe_match: str = "latte-dock-ng",
    match_all: bool = False,
) -> List[Dict[str, Any]]:
    base_keys = {core_key(record) for record in baseline}
    added = []
    seen = set()
    for record in current:
        key = core_key(record)
        if key in base_keys or key in seen:
            continue
        seen.add(key)
        if match_all or exe_match in str(record.get("exe", record.get("line", ""))):
            added.append(record)
    return added


def evaluate_log(text: str, required: List[str], forbidden: List[str]) -> Dict[str, Any]:
    missing = [marker for marker in required if marker not in text]
    found_forbidden = [marker for marker in forbidden if marker in text]
    return {"ok": not missing and not found_forbidden, "missing": missing, "forbidden_found": found_forbidden}


def run_command(args: List[str], timeout: float = 30.0) -> subprocess.CompletedProcess:
    return subprocess.run(args, stdout=subprocess.PIPE, stderr=subprocess.STDOUT, text=True, timeout=timeout)


def list_coredumps() -> List[Dict[str, Any]]:
    proc = run_command(["coredumpctl", "list", "--json=short", "--no-pager"], timeout=30)
    return parse_coredump_json(proc.stdout or "")


def validate_unit_name(unit: str) -> str:
    if not UNIT_NAME_RE.match(unit):
        raise ValueError("Refusing non-exact unit name: %r (expected e.g. latte-test.service)" % unit)
    return unit


def stop_unit_exact(
    unit: str,
    timeout: float = 15.0,
    runner: Callable[..., subprocess.CompletedProcess] = run_command,
) -> bool:
    validate_unit_name(unit)
    runner(["systemctl", "--user", "stop", unit], timeout=timeout + 10)
    deadline = time.monotonic() + timeout
    while True:
        check = runner(["systemctl", "--user", "is-active", "--quiet", unit], timeout=10)
        if check.returncode != 0:
            return True
        if time.monotonic() >= deadline:
            return False
        time.sleep(0.3)


def main(argv: Optional[List[str]] = None) -> int:
    parser = argparse.ArgumentParser(description=__doc__)
    sub = parser.add_subparsers(dest="command", required=True)

    p_base = sub.add_parser("coredump-baseline", help="Save current coredump entries as a baseline JSON file")
    p_base.add_argument("--out", required=True)

    p_diff = sub.add_parser("coredump-diff", help="Fail if new coredump entries appeared relative to baseline")
    p_diff.add_argument("--baseline", required=True)
    p_diff.add_argument("--exe-match", default="latte-dock-ng", help="Substring of exe path to match (default latte-dock-ng)")
    p_diff.add_argument("--all", action="store_true", help="Match all new coredump entries, not just exe-match")

    p_log = sub.add_parser("check-log", help="Check clean-quit and forbidden crash markers in a dock log")
    p_log.add_argument("log")
    p_log.add_argument("--require", action="append", default=[], help="Extra required marker (repeatable)")
    p_log.add_argument("--forbid", action="append", default=[], help="Extra forbidden marker (repeatable)")
    p_log.add_argument("--no-defaults", action="store_true", help="Use only custom markers, skipping defaults")

    p_stop = sub.add_parser("stop-unit", help="Stop and verify an exact systemd user unit (never uses pkill)")
    p_stop.add_argument("unit")
    p_stop.add_argument("--timeout", type=float, default=15.0)

    args = parser.parse_args(argv)

    try:
        if args.command == "coredump-baseline":
            records = list_coredumps()
            with open(args.out, "w", encoding="utf-8") as handle:
                json.dump(records, handle, indent=2)
            print(json.dumps({"baseline": args.out, "records": len(records)}))
            return 0

        if args.command == "coredump-diff":
            with open(args.baseline, encoding="utf-8") as handle:
                baseline = json.load(handle)
            current = list_coredumps()
            added = diff_cores(baseline, current, args.exe_match, args.all)
            print(json.dumps({"ok": not added, "new_matching_cores": len(added), "records": added[:20]}, ensure_ascii=False))
            return 0 if not added else 1

        if args.command == "check-log":
            with open(args.log, encoding="utf-8", errors="replace") as handle:
                text = handle.read()
            required = ([] if args.no_defaults else list(DEFAULT_REQUIRED_MARKERS)) + list(args.require)
            forbidden = ([] if args.no_defaults else list(DEFAULT_FORBIDDEN_MARKERS)) + list(args.forbid)
            result = evaluate_log(text, required, forbidden)
            print(json.dumps(result, ensure_ascii=False, sort_keys=True))
            return 0 if result["ok"] else 1

        if args.command == "stop-unit":
            ok = stop_unit_exact(args.unit, args.timeout)
            print(json.dumps({"ok": ok, "unit": args.unit, "active": not ok}))
            return 0 if ok else 1
    except (OSError, ValueError, subprocess.TimeoutExpired) as exc:
        print("retest_checks: %s" % exc, file=sys.stderr)
        return 2
    return 2


if __name__ == "__main__":
    sys.exit(main())
