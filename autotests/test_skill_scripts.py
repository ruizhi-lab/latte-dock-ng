#!/usr/bin/env python3
"""Unit tests for the .agents/skills/*/scripts helper scripts."""

import importlib.util
import json
from pathlib import Path
import shutil
import subprocess
import sys
import tempfile
import unittest

sys.dont_write_bytecode = True

ROOT = Path(__file__).resolve().parents[1]
SKILLS = ROOT / ".agents" / "skills"


def load_script(skill, filename):
    path = SKILLS / skill / "scripts" / filename
    spec = importlib.util.spec_from_file_location(filename.replace(".", "_"), str(path))
    module = importlib.util.module_from_spec(spec)
    spec.loader.exec_module(module)
    return module


retest_checks = load_script("latte-runtime-retest", "retest_checks.py")
preset_checks = load_script("latte-code-changes", "run_preset_checks.py")
ab_compare = load_script("latte-performance", "ab_compare.py")
release_preflight = load_script("latte-release", "release_preflight.py")
check_po = load_script("latte-translations", "check_po.py")


class RetestChecksTest(unittest.TestCase):
    def test_coredump_parse_and_diff(self):
        arr = [{"time": 10, "pid": 5, "exe": "/usr/bin/latte-dock-ng"}, {"time": 11, "pid": 6, "exe": "/bin/other"}]
        self.assertEqual(len(retest_checks.parse_coredump_json(json.dumps(arr))), 2)
        doubled = json.dumps(arr) + "\n" + json.dumps(arr[:1])
        self.assertEqual(len(retest_checks.parse_coredump_json(doubled)), 3)
        text_lines = retest_checks.parse_coredump_json("entry-a\nentry-b\n")
        self.assertEqual(len(text_lines), 2)

        base = arr[:1]
        cur = arr + [{"time": 12, "pid": 7, "exe": "/usr/bin/latte-dock-ng"}]
        self.assertEqual(len(retest_checks.diff_cores(base, cur)), 1)
        self.assertEqual(len(retest_checks.diff_cores(base, arr)), 0)
        cur_nonmatch = [base[0], {"time": 13, "pid": 8, "exe": "/bin/other"}]
        self.assertEqual(len(retest_checks.diff_cores(base, cur_nonmatch)), 0)
        self.assertEqual(len(retest_checks.diff_cores(base, cur_nonmatch, match_all=True)), 1)

    def test_log_and_unit_safety(self):
        good = "\n".join(retest_checks.DEFAULT_REQUIRED_MARKERS)
        self.assertTrue(retest_checks.evaluate_log(good, retest_checks.DEFAULT_REQUIRED_MARKERS, retest_checks.DEFAULT_FORBIDDEN_MARKERS)["ok"])
        bad = good + "\nSegmentation fault"
        res = retest_checks.evaluate_log(bad, retest_checks.DEFAULT_REQUIRED_MARKERS, retest_checks.DEFAULT_FORBIDDEN_MARKERS)
        self.assertFalse(res["ok"])
        self.assertIn("Segmentation", res["forbidden_found"])
        missing = retest_checks.evaluate_log("nothing", retest_checks.DEFAULT_REQUIRED_MARKERS, [])
        self.assertEqual(len(missing["missing"]), 4)

        self.assertEqual(retest_checks.validate_unit_name("latte-test_1.service"), "latte-test_1.service")
        for bad_name in ("foo*.service", "../x.service", "a.service;rm", "$(id)", ""):
            with self.assertRaises(ValueError):
                retest_checks.validate_unit_name(bad_name)

        class FakeProc:
            def __init__(self, rc):
                self.returncode = rc

        calls = []

        def fake_runner(args, timeout=30.0):
            calls.append(args)
            return FakeProc(1 if "is-active" in args else 0)

        self.assertTrue(retest_checks.stop_unit_exact("exact.service", runner=fake_runner))
        self.assertEqual(calls[0][-1], "exact.service")


class PresetChecksTest(unittest.TestCase):
    def test_preset_inheritance_and_summary(self):
        doc = {
            "configurePresets": [
                {"name": "base", "binaryDir": "${sourceDir}/out/base", "cacheVariables": {"A": "1", "B": "1"}},
                {"name": "child", "inherits": "base", "cacheVariables": {"B": "2"}},
            ]
        }
        entry = preset_checks.preset_entry(doc, "child")
        self.assertNotIn("inherits", entry)
        self.assertEqual(entry["cacheVariables"], {"A": "1", "B": "2"})
        self.assertEqual(preset_checks.preset_binary_dir(Path("/repo"), doc, "child"), Path("/repo/out/base"))

        cyc = {"configurePresets": [{"name": "a", "inherits": "b"}, {"name": "b", "inherits": "a"}]}
        with self.assertRaises(ValueError):
            preset_checks.preset_entry(cyc, "a")
        with self.assertRaises(KeyError):
            preset_checks.preset_entry(doc, "missing")

        s = preset_checks.parse_ctest_summary("98% tests passed, 1 tests failed out of 74\n")
        self.assertEqual(s["passed_pct"], 98.0)
        self.assertEqual(s["failed"], 1)
        self.assertEqual(s["total"], 74)


class AbCompareTest(unittest.TestCase):
    def test_load_and_compare(self):
        self.assertEqual(ab_compare.extract_metric({"memory_mean_kib": {"Pss": 100}}, "memory:Pss"), 100.0)
        self.assertIsNone(ab_compare.extract_metric({"memory_mean_kib": {"Pss": True}}, "memory:Pss"))

        with tempfile.TemporaryDirectory() as td:
            log = Path(td) / "run.jsonl"
            rows = [
                {"event": "warmup_complete"},
                {"event": "window", "valid": True, "cpu_percent_one_core": 10.0, "memory_mean_kib": {"Pss": 100}},
                {"event": "window", "valid": True, "cpu_percent_one_core": 14.0, "memory_mean_kib": {"Pss": 120}},
                {"event": "window", "valid": False, "cpu_percent_one_core": 999.0},
            ]
            log.write_text("\n".join(json.dumps(r) for r in rows), encoding="utf-8")
            vals, dropped = ab_compare.load_run_values(log, "cpu_percent_one_core")
            self.assertEqual(vals, [12.0])
            self.assertEqual(dropped, 1)
            vals_pss, _ = ab_compare.load_run_values(log, "memory:Pss")
            self.assertEqual(vals_pss, [110.0])

            plain = Path(td) / "vals.json"
            plain.write_text(json.dumps([1, 2, 3]), encoding="utf-8")
            self.assertEqual(ab_compare.load_run_values(plain, "x")[0], [1.0, 2.0, 3.0])

        ok = ab_compare.compare([10, 11, 12, 10, 11], [11, 11, 12, 11, 11], max_regression_pct=10.0)
        self.assertTrue(ok["ok"])
        reg = ab_compare.compare([10] * 5, [12] * 5, max_regression_pct=10.0)
        self.assertFalse(reg["ok"])
        self.assertTrue(reg["regression_exceeded"])
        faster = ab_compare.compare([100] * 5, [90] * 5, direction="higher", max_regression_pct=10.0)
        self.assertTrue(faster["ok"])
        few = ab_compare.compare([10], [10], min_runs=5)
        self.assertFalse(few["ok"])
        self.assertTrue(ab_compare.compare([10], [10], min_runs=5, enforce_min_runs=False)["ok"])


class ReleasePreflightTest(unittest.TestCase):
    def make_repo(self, tmp):
        root = Path(tmp)
        (root / "CMakeLists.txt").write_text("set(VERSION 2.3.4)\n", encoding="utf-8")
        (root / "default.nix").write_text('version = "2.3.4";\n', encoding="utf-8")
        (root / "CHANGELOG.md").write_text("## [v2.3.4]\n\n- Fix.\n\n## [v2.3.3]\n\n- Old.\n", encoding="utf-8")
        subprocess.run(["git", "init"], cwd=str(root), check=True, stdout=subprocess.PIPE, stderr=subprocess.PIPE)
        subprocess.run(["git", "checkout", "-B", "main"], cwd=str(root), check=True, stdout=subprocess.PIPE, stderr=subprocess.PIPE)
        subprocess.run(["git", "config", "user.email", "test@example.com"], cwd=str(root), check=True)
        subprocess.run(["git", "config", "user.name", "Test"], cwd=str(root), check=True)
        subprocess.run(["git", "add", "."], cwd=str(root), check=True)
        subprocess.run(["git", "commit", "-m", "base"], cwd=str(root), check=True, stdout=subprocess.PIPE, stderr=subprocess.PIPE)
        return root

    def run_pf(self, root, version=None):
        return release_preflight.run_preflight(
            root, version, release_version_script=ROOT / "scripts" / "release-version.py"
        )

    def test_preflight_cases(self):
        with tempfile.TemporaryDirectory() as tmp:
            root = self.make_repo(tmp)
            good = self.run_pf(root, "2.3.4")
            self.assertTrue(good["ok"], good)
            self.assertFalse(self.run_pf(root, "9.9.9")["ok"])

            (root / "untracked.txt").write_text("x", encoding="utf-8")
            self.assertFalse(self.run_pf(root)["ok"])
            (root / "untracked.txt").unlink()

            subprocess.run(["git", "tag", "v2.3.4"], cwd=str(root), check=True)
            tagged = self.run_pf(root, "2.3.4")
            self.assertFalse(tagged["ok"])
            self.assertTrue(any("already exists" in e for e in tagged["errors"]))

            subprocess.run(["git", "checkout", "-B", "feature"], cwd=str(root), check=True, stdout=subprocess.PIPE, stderr=subprocess.PIPE)
            self.assertFalse(self.run_pf(root, "2.3.4")["ok"])


class CheckPoTest(unittest.TestCase):
    def test_parse_and_checks(self):
        sample = '''
msgid ""
msgstr "Project-Id-Version: x\\n"

msgid "Volume %1 of %L2"
msgstr "音量 %1"

#, fuzzy, kde-format
msgid "Open %1"
msgstr "打开"

#~ msgid "Obsolete %9"
#~ msgstr "废弃 %1"

msgctxt "Menu"
msgid "Classic"
msgstr "Classic"

msgid "Window title"
msgstr "Window title"

msgid "%s items"
msgstr "%s 项"
'''
        entries = check_po.parse_po(sample)
        self.assertEqual(check_po.placeholders("100%% and %L1 %2"), {"%L1", "%2"})
        res = check_po.check_entries(entries, check_english=True)
        kinds = sorted(e["kind"] for e in res["errors"])
        self.assertEqual(kinds, ["placeholders"])
        self.assertEqual(len(res["errors"]), 1)
        self.assertIn("volume", res["errors"][0]["msgid"].lower())
        # Classic is allowlisted; Window title is an english_copy warning.
        warn_ids = [w["msgid"] for w in res["warnings"]]
        self.assertEqual(warn_ids, ["Window title"])
        # Without include_fuzzy fuzzy entry Open %1 is skipped (no extra placeholder error).
        self.assertTrue(res["ok"] is False and len(res["errors"]) == 1)

        res_strict = check_po.check_entries(entries, include_fuzzy=True, check_english=False)
        self.assertEqual(len(res_strict["errors"]), 2)

    @unittest.skipUnless(shutil.which("msgfmt"), "gettext msgfmt unavailable")
    def test_real_msgfmt(self):
        header = (
            'msgid ""\n'
            'msgstr "Content-Type: text/plain; charset=UTF-8\\n"\n'
            '"Project-Id-Version: test\\n"\n\n'
        )
        with tempfile.TemporaryDirectory() as td:
            good = Path(td) / "good.po"
            good.write_text(header + '#, c-format\nmsgid "Count %d"\nmsgstr "数量 %d"\n', encoding="utf-8")
            ok, out = check_po.run_msgfmt(good)
            self.assertTrue(ok, out)

            bad = Path(td) / "bad.po"
            bad.write_text(header + '#, c-format\nmsgid "Count %d"\nmsgstr "数量 %s"\n', encoding="utf-8")
            ok_bad, _ = check_po.run_msgfmt(bad)
            self.assertFalse(ok_bad)


if __name__ == "__main__":
    unittest.main()
