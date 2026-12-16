#!/usr/bin/env python3
"""Verify the committed QML lint baseline covers the tracked QML inventory."""

from __future__ import annotations

from pathlib import Path
import shutil
import subprocess
import sys


ROOT = Path(__file__).resolve().parents[1]


def main() -> int:
    if shutil.which("git") is None:
        print("QML baseline coverage: SKIP (Git is unavailable)")
        return 0

    probe = subprocess.run(
        ["git", "-C", str(ROOT), "rev-parse", "--is-inside-work-tree"],
        capture_output=True, text=True, check=False,
    )
    if probe.returncode != 0 or probe.stdout.strip() != "true":
        print("QML baseline coverage: SKIP (not a Git worktree)")
        return 0

    result = subprocess.run(
        [
            sys.executable, str(ROOT / "scripts" / "qmllint-baseline.py"), "check-coverage",
            "--baseline", str(ROOT / "docs" / "qmllint-baseline.json"),
            "--source-root", str(ROOT),
        ],
        capture_output=True, text=True, check=False,
    )
    if result.stdout:
        print(result.stdout, end="")
    if result.stderr:
        print(result.stderr, end="", file=sys.stderr)
    if result.returncode != 0:
        print(
            "QML baseline coverage: FAIL — refresh docs/qmllint-baseline.json from a CI "
            "toolchain report after changing the tracked QML file set",
            file=sys.stderr,
        )
        return result.returncode

    print("QML baseline coverage: PASS")
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
