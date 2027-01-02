#!/usr/bin/env python3
"""Validate PO catalogs: msgfmt checks, numbered % placeholders, optional English copies."""

import argparse
import ast
import json
from pathlib import Path
import re
import shutil
import subprocess
import sys
from typing import Any, Dict, List, Optional, Tuple

PLACEHOLDER_RE = re.compile(r"%(?:L)?\d+")
ENGLISH_ALLOWLIST = {"Classic", "Modern", "Custom"}


def parse_po(text: str) -> List[Dict[str, Any]]:
    entries = []  # type: List[Dict[str, Any]]
    cur = None  # type: Optional[Dict[str, Any]]
    active = None
    index = None

    def ensure() -> Dict[str, Any]:
        nonlocal cur
        if cur is None:
            cur = {"msgctxt": None, "msgid": None, "msgid_plural": None, "msgstr": {}, "flags": [], "obsolete": False}
        return cur

    def flush() -> None:
        nonlocal cur, active, index
        if cur is not None and (cur["msgid"] is not None or cur["msgstr"]):
            msgstr = cur["msgstr"]
            cur["msgstr_value"] = msgstr.get(0, "") if isinstance(msgstr, dict) else str(msgstr)
            cur["fuzzy"] = "fuzzy" in cur["flags"]
            entries.append(cur)
        cur = None
        active = None
        index = None

    for lineno, raw in enumerate(text.splitlines(), start=1):
        line = raw.strip()
        if not line:
            if cur is not None and cur["msgid"] is not None and cur["msgstr"]:
                flush()
            continue
        if line.startswith("#~"):
            continue  # Obsolete entries are skipped.
        if line.startswith("#"):
            if line.startswith("#,"):
                flags = [f.strip() for f in line[2:].split(",") if f.strip()]
                entry = ensure()
                entry["flags"].extend(flags)
                entry.setdefault("flags_lines", []).append(lineno)
            continue

        entry = ensure()
        entry["lineno"] = entry.get("lineno", lineno)

        def decode_q(s: str) -> str:
            val = ast.literal_eval(s.strip())
            if not isinstance(val, str):
                raise ValueError("Expected quoted string at line %d" % lineno)
            return val

        try:
            if line.startswith("msgctxt "):
                entry["msgctxt"] = decode_q(line[7:])
                active, index = "msgctxt", None
            elif line.startswith("msgid_plural "):
                entry["msgid_plural"] = decode_q(line[12:])
                active, index = "msgid_plural", None
            elif line.startswith("msgid "):
                entry["msgid"] = decode_q(line[6:])
                active, index = "msgid", None
            elif line.startswith("msgstr["):
                idx_end = line.index("]")
                idx = int(line[7:idx_end])
                entry["msgstr"][idx] = decode_q(line[idx_end + 2:])
                active, index = "msgstr", idx
            elif line.startswith("msgstr "):
                entry["msgstr"][0] = decode_q(line[7:])
                active, index = "msgstr", 0
            elif line.startswith('"'):
                part = decode_q(line)
                if active == "msgstr" and index is not None:
                    entry["msgstr"][index] = entry["msgstr"].get(index, "") + part
                elif active is not None:
                    entry[active] = (entry[active] or "") + part
        except (ValueError, SyntaxError) as exc:
            raise ValueError("Invalid PO syntax in line %d: %s" % (lineno, exc))

    flush()
    return entries


def placeholders(text: str) -> set:
    cleaned = (text or "").replace("%%", "")
    return set(PLACEHOLDER_RE.findall(cleaned))


def entry_strings(entry: Dict[str, Any]) -> List[Tuple[str, str]]:
    msgid = entry.get("msgid") or ""
    plural = entry.get("msgid_plural")
    items = []
    for idx, val in sorted((entry.get("msgstr") or {}).items()):
        if not val:
            continue
        source = msgid if (idx == 0 or not plural) else plural
        items.append((source, val))
    return items


def check_entries(entries: List[Dict[str, Any]], include_fuzzy: bool = False, check_english: bool = False) -> Dict[str, Any]:
    errors = []  # type: List[Dict[str, Any]]
    warnings = []  # type: List[Dict[str, Any]]
    checked = 0
    for entry in entries:
        msgid = entry.get("msgid") or ""
        if not msgid or (entry.get("fuzzy") and not include_fuzzy):
            continue
        pairs = entry_strings(entry)
        if not pairs:
            continue
        checked += 1
        base_line = entry.get("lineno", 0)
        plural = entry.get("msgid_plural")
        plural_ph = placeholders(plural or msgid)
        allowed_ph = placeholders(msgid) | plural_ph
        for source, target in pairs:
            dst_ph = placeholders(target)
            missing = plural_ph - dst_ph
            extra = dst_ph - allowed_ph
            if missing or extra:
                errors.append({
                    "kind": "placeholders",
                    "line": base_line,
                    "msgid": msgid,
                    "missing": sorted(missing),
                    "extra": sorted(extra),
                })
            if check_english and target.strip() == source.strip():
                stripped = source.strip()
                if len(stripped) >= 4 and re.search(r"[A-Za-z]", stripped) and stripped not in ENGLISH_ALLOWLIST:
                    warnings.append({"kind": "english_copy", "line": base_line, "msgid": msgid})
    return {"ok": not errors, "checked_entries": checked, "errors": errors, "warnings": warnings}


def run_msgfmt(path: Path, msgfmt_bin: str = "msgfmt") -> Tuple[bool, str]:
    proc = subprocess.run(
        [msgfmt_bin, "--check", "--check-format", "-o", "/dev/null", str(path)],
        stdout=subprocess.PIPE,
        stderr=subprocess.STDOUT,
        text=True,
        timeout=30,
    )
    return proc.returncode == 0, proc.stdout or ""


def main(argv: Optional[List[str]] = None) -> int:
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("files", nargs="+", type=Path, help="PO files to validate")
    parser.add_argument("--no-msgfmt", action="store_true", help="Skip external msgfmt invocation")
    parser.add_argument("--include-fuzzy", action="store_true", help="Also check fuzzy entries")
    parser.add_argument("--check-english", action="store_true", help="Warn on non-allowlisted msgstr equal to English msgid")
    parser.add_argument("--strict", action="store_true", help="Treat warnings as failures")
    args = parser.parse_args(argv)

    if not args.no_msgfmt and not shutil.which("msgfmt"):
        print("check_po: msgfmt not found; install gettext or pass --no-msgfmt", file=sys.stderr)
        return 2

    all_ok = True
    for path in args.files:
        try:
            entries = parse_po(path.read_text(encoding="utf-8"))
            result = check_entries(entries, args.include_fuzzy, args.check_english)
            msgfmt_ok, msgfmt_out = (True, "") if args.no_msgfmt else run_msgfmt(path)
        except (OSError, ValueError) as exc:
            print("check_po %s: %s" % (path, exc), file=sys.stderr)
            return 2

        file_ok = result["ok"] and msgfmt_ok and (not args.strict or not result["warnings"])
        all_ok = all_ok and file_ok
        summary = {
            "file": str(path),
            "ok": file_ok,
            "checked_entries": result["checked_entries"],
            "errors": result["errors"],
            "warnings": result["warnings"],
            "msgfmt_ok": msgfmt_ok,
        }
        if not msgfmt_ok:
            summary["msgfmt_output"] = msgfmt_out.strip()
        print(json.dumps(summary, ensure_ascii=False, sort_keys=True))
    return 0 if all_ok else 1


if __name__ == "__main__":
    sys.exit(main())
