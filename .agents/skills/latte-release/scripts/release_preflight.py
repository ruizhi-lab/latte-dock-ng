#!/usr/bin/env python3
"""Read-only local preflight checks for a Latte release candidate."""

import argparse
import importlib.util
import json
from pathlib import Path
import subprocess
import sys
from typing import Any, Callable, Dict, List, Optional

sys.dont_write_bytecode = True


def find_repo_root(start: Path) -> Path:
    for parent in start.resolve().parents:
        if (parent / "scripts" / "release-version.py").is_file() and (parent / "CMakeLists.txt").is_file():
            return parent
    raise RuntimeError("Could not locate repo root containing scripts/release-version.py")


def load_release_version_module(script: Path) -> Any:
    spec = importlib.util.spec_from_file_location("release_version_tool", str(script))
    if spec is None or spec.loader is None:
        raise RuntimeError("Cannot load release-version.py from %s" % script)
    module = importlib.util.module_from_spec(spec)
    spec.loader.exec_module(module)
    return module


def default_git(args: List[str], cwd: Path) -> subprocess.CompletedProcess:
    return subprocess.run(["git"] + args, cwd=str(cwd), stdout=subprocess.PIPE, stderr=subprocess.PIPE, text=True, timeout=20)


def run_preflight(
    root: Path,
    version: Optional[str] = None,
    expected_branch: str = "main",
    check_clean: bool = True,
    release_version_script: Optional[Path] = None,
    git_fn: Callable[[List[str], Path], subprocess.CompletedProcess] = default_git,
) -> Dict[str, Any]:
    root = root.resolve()
    script = release_version_script or (root / "scripts" / "release-version.py")
    rv = load_release_version_module(script)
    errors = []  # type: List[str]
    checks = []  # type: List[str]
    info = {}  # type: Dict[str, Any]

    try:
        default_version = rv.resolve_version(root, None)
        candidate = rv.validate_version(version) if version else default_version
        info["version"] = candidate
        if candidate != default_version:
            errors.append("Candidate version %s differs from CMake/default.nix default %s" % (candidate, default_version))
        else:
            checks.append("CMakeLists.txt and default.nix version match candidate %s" % candidate)
        rv.release_notes(root, candidate)
        checks.append("CHANGELOG.md has one non-empty section for v%s" % candidate)
    except (ValueError, OSError) as exc:
        errors.append(str(exc))
        return {"ok": False, "checks": checks, "errors": errors, "info": info}

    proc = git_fn(["rev-parse", "--is-inside-work-tree"], root)
    if proc.returncode != 0:
        errors.append("Not a git work tree: %s" % str(proc.stderr).strip())
        return {"ok": False, "checks": checks, "errors": errors, "info": info}

    branch = git_fn(["branch", "--show-current"], root).stdout.strip()
    info["branch"] = branch
    if branch != expected_branch:
        errors.append("Current branch is %r, expected %r" % (branch, expected_branch))
    else:
        checks.append("On branch %s" % branch)

    if check_clean:
        status = git_fn(["status", "--porcelain"], root).stdout.strip()
        if status:
            lines = status.splitlines()
            info["dirty_status_sample"] = lines[:20]
            errors.append("Working tree is not clean (%d porcelain entries)" % len(lines))
        else:
            checks.append("Working tree is clean")

    tag = "v" + info["version"]
    tag_out = git_fn(["tag", "--list", tag], root).stdout.strip()
    if tag_out:
        errors.append("Local tag %s already exists" % tag)
    else:
        checks.append("Local tag %s is unused" % tag)

    prev = git_fn(["describe", "--tags", "--abbrev=0"], root)
    if prev.returncode == 0 and prev.stdout.strip():
        info["previous_tag"] = prev.stdout.strip()
        count = git_fn(["rev-list", "--count", "%s..HEAD" % info["previous_tag"]], root)
        if count.returncode == 0:
            info["commits_since_previous_tag"] = int(count.stdout.strip() or "0")

    return {"ok": not errors, "version": info.get("version"), "checks": checks, "errors": errors, "info": info}


def main(argv: Optional[List[str]] = None) -> int:
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("version", nargs="?", help="Candidate X.Y.Z (default: CMake/default.nix default version)")
    parser.add_argument("--root", type=Path, default=None, help="Repository root (default: auto-detect)")
    parser.add_argument("--expected-branch", default="main")
    parser.add_argument("--skip-clean-check", action="store_true")
    parser.add_argument("--release-version-script", type=Path, default=None)
    args = parser.parse_args(argv)

    root = args.root.resolve() if args.root else find_repo_root(Path(__file__).resolve().parent)
    try:
        report = run_preflight(
            root,
            args.version,
            expected_branch=args.expected_branch,
            check_clean=not args.skip_clean_check,
            release_version_script=args.release_version_script,
        )
    except (OSError, RuntimeError, subprocess.TimeoutExpired) as exc:
        print("release_preflight: %s" % exc, file=sys.stderr)
        return 2
    print(json.dumps(report, indent=2, sort_keys=True))
    return 0 if report["ok"] else 1


if __name__ == "__main__":
    sys.exit(main())
