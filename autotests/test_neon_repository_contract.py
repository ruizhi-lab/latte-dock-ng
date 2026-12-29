#!/usr/bin/env python3
"""Check the Build workflow's Qt repository and APT retry contracts."""

import json
import re
import unittest
from pathlib import Path


ROOT = Path(__file__).resolve().parents[1]
WORKFLOW = ROOT / ".github/workflows/build.yml"
MIRRORS = ("archive.neon.kde.org", "origin.archive.neon.kde.org")


def job_body(workflow, job_name):
    return re.search(
        rf"^  {job_name}:\n(?P<body>.*?)(?=^  [\w-]+:\s*$|\Z)", workflow, re.M | re.S
    )["body"]


class QtRepositoryContracts(unittest.TestCase):
    def setUp(self):
        workflow = WORKFLOW.read_text(encoding="utf-8")
        self.build = job_body(workflow, "build")
        self.syntax = job_body(workflow, "qml-lint")

    def test_neon_bootstrap_retries_both_mirrors_then_falls_back(self):
        self.assertEqual(self.build.count("neon_try()"), 1)
        for mirror in MIRRORS:
            self.assertIn(mirror, self.build)
        self.assertIn("for attempt in 1 2 3; do", self.build)
        self.assertIn("apt-get update --error-on=any", self.build)
        fallback = re.search(
            r'if \[ -z "\$neon_host" \]; then\n(?P<body>.*?)\n\s+else\n',
            self.build, re.S,
        )
        self.assertIsNotNone(fallback)
        body = fallback["body"]
        self.assertIn("::warning::", body)
        self.assertNotIn("exit 1", body)
        self.assertIn("rm -f /etc/apt/trusted.gpg.d/neon.asc /etc/apt/sources.list.d/neon.list", body)
        self.assertIn('echo "LATTE_NEON_FALLBACK=1" >> "$GITHUB_ENV"', body)

    def test_fallback_installs_ubuntu_packages_without_cross_toolchain_baseline(self):
        fallback_step = re.search(
            r"- name: Install build dependencies \(Ubuntu native fallback\)\n(?P<body>.*?)(?=\n\s+- )",
            self.build, re.S,
        )
        self.assertIsNotNone(fallback_step)
        body = fallback_step["body"]
        self.assertIn("if: env.LATTE_NEON_FALLBACK == '1'", body)
        self.assertIn("apt-install-retry", body)
        for package in ("libkf6svg-dev", "kwayland-dev", "libplasmaactivities-dev", "libplasmaactivitiesstats-dev"):
            self.assertIn(package, body)
        for neon_name in ("kf6-ksvg-dev", "libkf6wayland-dev", "plasma-activities-dev"):
            self.assertNotIn(neon_name, body)
        self.assertIn("if: env.LATTE_NEON_FALLBACK != '1'\n        run: ./scripts/qmllint-deep.sh", self.build)
        self.assertIn('if: env.LATTE_NEON_FALLBACK == \'1\'\n        run: ./scripts/qmllint-deep.sh "build/modernization/${{ matrix.preset }}" --no-baseline', self.build)

    def test_deep_gate_matches_reviewed_baseline_host(self):
        baseline = json.loads((ROOT / "docs/qmllint-baseline.json").read_text(encoding="utf-8"))
        host = baseline["environment"]["attributes"]["host"]
        self.assertEqual(host, "ubuntu-26.04")
        self.assertIn(f"runs-on: {host}", self.build)
        self.assertIn("image: ubuntu:26.04", self.build)
        self.assertIn('deb https://$1/release resolute main', self.build)
        self.assertIn("./scripts/qmllint-deep.sh", self.build)

    def test_syntax_gate_uses_ubuntu_packages(self):
        self.assertIn("runs-on: ubuntu-26.04", self.syntax)
        self.assertIn("image: ubuntu:26.04", self.syntax)
        self.assertNotIn("neon_try()", self.syntax)
        checkout = self.syntax.index("uses: actions/checkout@")
        packages = re.search(r"^\s*apt-get install -y --no-install-recommends ([^\n]+)$", self.syntax[:checkout], re.M)
        self.assertIsNotNone(packages)
        self.assertTrue({"ca-certificates", "git", "qt6-declarative-dev-tools"} <= set(packages[1].split()))

    def test_apt_retry_policy_precedes_the_first_update(self):
        for body in (self.build, self.syntax):
            with self.subTest(job=body.splitlines()[0]):
                commands = "\n".join(line for line in body.splitlines() if not line.lstrip().startswith("#"))
                self.assertLess(commands.index("Acquire::Retries"), commands.index("apt-get update"))


if __name__ == "__main__":
    unittest.main(verbosity=2)
