#!/usr/bin/env python3
"""Exercise release input boundaries and publication identity checks."""

import importlib.util
import hashlib
import json
import os
from pathlib import Path
import shutil
import subprocess
import sys
import tarfile
import tempfile
import unittest

sys.dont_write_bytecode = True

SCRIPT = Path(__file__).resolve().parents[1] / "scripts/release-version.py"
SPEC = importlib.util.spec_from_file_location("release_version", SCRIPT)
MODULE = importlib.util.module_from_spec(SPEC)
SPEC.loader.exec_module(MODULE)
MANIFEST_SCRIPT = Path(__file__).resolve().parents[1] / "scripts/gentoo_manifest.py"
MANIFEST_SPEC = importlib.util.spec_from_file_location("gentoo_manifest", MANIFEST_SCRIPT)
MANIFEST_MODULE = importlib.util.module_from_spec(MANIFEST_SPEC)
MANIFEST_SPEC.loader.exec_module(MANIFEST_MODULE)


class ReleaseVersionTest(unittest.TestCase):
    def test_gentoo_release_inherits_packaging_and_preserves_existing_revision(self):
        with tempfile.TemporaryDirectory() as directory:
            root = Path(directory)
            overlay = root / "overlay"
            package = overlay / "kde-misc/latte-dock-ng"
            package.mkdir(parents=True)
            subprocess.run(["git", "init", "-q", str(overlay)], check=True)
            previous = package / "latte-dock-ng-1.5.2-r1.ebuild"
            template = (
                'SRC_URI="https://github.com/ruizhi-lab/latte-dock-ng/archive/refs/tags/v${PV}.tar.gz -> ${P}.tar.gz"\n'
                'DEPEND=">=kde-plasma/libplasma-6.5:6="\n'
                'src_configure() {\n\tlocal mycmakeargs=(\n\t\t-DVERSION="${PV}"\n\t)\n\tecm_src_configure\n}\n'
            )
            previous.write_text(template)
            live = package / "latte-dock-ng-9999.ebuild"
            live.write_text("live ebuild\n")
            (package / "metadata.xml").write_text("<pkgmetadata/>\n")
            (package / "Manifest").write_text("EBUILD stale.ebuild 1\n")
            archive = root / "fixture.tar.gz"
            with tarfile.open(archive, "w:gz") as output:
                output.add(package / "metadata.xml", arcname="latte-dock-ng/metadata.xml")
            curl = root / "curl"
            bash = shutil.which("bash")
            self.assertIsNotNone(bash)
            curl.write_text(f'#!{bash}\nwhile [[ "$1" != --output ]]; do shift; done\ncp -- "$ARCHIVE" "$2"\n')
            curl.chmod(0o755)
            command = ["bash", str(SCRIPT.with_name("prepare-gentoo-overlay.sh"))]
            env = dict(os.environ, PATH=f"{root}:{os.environ['PATH']}", ARCHIVE=str(archive),
                       DISTDIR=str(root / "distfiles"))

            subprocess.run([*command, "1.5.2", str(overlay)], env=env, check=True, capture_output=True)
            self.assertEqual(previous.read_text(), template)
            self.assertFalse((package / "latte-dock-ng-1.5.2.ebuild").exists())
            subprocess.run([*command, "1.5.3", str(overlay)], env=env, check=True, capture_output=True)
            self.assertEqual((package / "latte-dock-ng-1.5.3.ebuild").read_text(), template)
            self.assertFalse(previous.exists())
            self.assertEqual(live.read_text(), "live ebuild\n")
            manifest = (package / "Manifest").read_text().splitlines()
            self.assertEqual(len(manifest), 1)
            self.assertTrue(manifest[0].startswith("DIST latte-dock-ng-1.5.3.tar.gz "))
            downgrade = subprocess.run([*command, "1.5.2", str(overlay)], env=env, capture_output=True)
            self.assertNotEqual(downgrade.returncode, 0)
            self.assertEqual((package / "Manifest").read_text().splitlines(), manifest)

    def test_version_rejects_invalid_input(self):
        for version in ("v1.2.56", "01.2.56", "1.2", "1.2.56-rc1", "1.2.56\n", "1.2.56;echo bad"):
            with self.subTest(version=version), self.assertRaises(ValueError):
                MODULE.validate_version(version)
        self.assertEqual(MODULE.validate_version("1.2.56"), "1.2.56")

    def test_about_and_cli_use_the_configured_release_version(self):
        root = SCRIPT.parents[1]
        main = (root / "app/main.cpp").read_text()
        about = main[main.rindex("inline void configureAboutData()") :]
        self.assertIn("QStringLiteral(VERSION)", about)
        self.assertIn("KAboutData::setApplicationData(about)", about)
        self.assertLess(main.index("    configureAboutData();"), main.index("    parser.addVersionOption();"))
        # --version must not need a Wayland session; packaging probes run headless.
        self.assertLess(main.index('earlyArguments.contains(QStringLiteral("--version"))'),
                        main.index("Latte-Dock Wayland-only build requires a Wayland Plasma session."))
        workflow = (root / ".github/workflows/build.yml").read_text()
        self.assertIn("timeout 15s /usr/bin/latte-dock-ng --version", workflow)
        self.assertIn('test "${reported_version##* }" = "$VERSION"', workflow)

    def test_override_does_not_modify_source_defaults(self):
        with tempfile.TemporaryDirectory() as directory:
            root = Path(directory)
            (root / "CMakeLists.txt").write_text("if(NOT DEFINED VERSION)\n set(VERSION 1.2.55)\nendif()\n")
            (root / "default.nix").write_text('version = "1.2.55";\n')
            self.assertEqual(MODULE.resolve_version(root, "1.2.56"), "1.2.56")
            self.assertEqual(MODULE.resolve_version(root, ""), "1.2.55")
            (root / "default.nix").write_text('version = "1.2.54";\n')
            with self.assertRaises(ValueError):
                MODULE.resolve_version(root, "")

    def test_ebuild_injection_is_idempotent_and_protects_live_version(self):
        with tempfile.TemporaryDirectory() as directory:
            path = Path(directory) / "latte-dock-ng-1.2.56.ebuild"
            path.write_text('src_configure() {\n\tlocal mycmakeargs=(\n\t\t-DBUILD_TESTING=OFF\n\t)\n}\n')
            MODULE.configure_ebuild(path)
            first = path.read_bytes()
            MODULE.configure_ebuild(path)
            self.assertEqual(first, path.read_bytes())
            self.assertIn(b'-DVERSION="${PV}"', first)
            live = path.with_name("latte-dock-ng-9999.ebuild")
            live.write_bytes(first)
            with self.assertRaises(ValueError):
                MODULE.configure_ebuild(live)
            self.assertEqual(live.read_bytes(), first)
            path.write_text("src_configure() { cmake_src_configure; }\n")
            with self.assertRaises(ValueError):
                MODULE.configure_ebuild(path)

    def test_notes_extract_only_the_requested_release(self):
        with tempfile.TemporaryDirectory() as directory:
            root = Path(directory)
            changelog = root / "CHANGELOG.md"
            changelog.write_text(
                "## [v1.4.10] - 2026-12-05\n\n- Newer feature.\n\n"
                "## [v1.4.1] - 2026-12-04\n\n### Fixed\n\n- Keep the previews aligned.\n\n"
                "## [v1.4.0] - 2026-12-03\n\n- Earlier feature.\n",
                encoding="utf-8",
            )
            result = subprocess.run(
                [sys.executable, str(SCRIPT), "notes", "--root", str(root), "--version", "1.4.1"],
                capture_output=True, text=True, check=True,
            )
            self.assertEqual(result.stdout, "### Fixed\n\n- Keep the previews aligned.\n")
            with self.assertRaisesRegex(ValueError, "one non-empty section"):
                MODULE.release_notes(root, "1.4.2")
            for invalid in ("## [v1.4.1]\n", "## [v1.4.1]\n- Fix.\n## [v1.4.1]\n- Duplicate.\n"):
                changelog.write_text(invalid, encoding="utf-8")
                with self.assertRaisesRegex(ValueError, "one non-empty section"):
                    MODULE.release_notes(root, "1.4.1")

    def test_metadata_rejects_wrong_version_source_run_and_changed_packages(self):
        with tempfile.TemporaryDirectory() as directory:
            root = Path(directory)
            packages = root / "dist"
            packages.mkdir()
            for name in ("latte-dock-ng-1.2.56-1-x86_64.pkg.tar.zst",
                         "latte-dock-ng-1.2.56-1-x86_64-fedora.rpm",
                         "latte-dock-ng-1.2.56-1-x86_64-opensuse.rpm",
                         "latte-dock-ng_1.2.56-1+deb13u1_amd64.deb",
                         "latte-dock-ng_1.2.56-1_amd64.deb",
                         "latte-dock-ng_1.2.56-1ubuntu1_amd64.deb",
                         "latte-dock-ng-1.2.56-1-x86_64-mageia.rpm"):
                (packages / name).write_bytes(name.encode())
            record = root / "candidate.json"
            args = ["--version", "1.2.56", "--sha", "a" * 40, "--run-id", "123",
                    "--packages", str(packages), "--file", str(record)]
            subprocess.run([sys.executable, str(SCRIPT), "metadata", *args], check=True)
            subprocess.run([sys.executable, str(SCRIPT), "verify", *args], check=True)
            for field, value in (("version", "1.2.55"), ("source_sha", "b" * 40), ("build_run_id", "124")):
                original = record.read_text()
                data = json.loads(original)
                data[field] = value
                record.write_text(json.dumps(data))
                result = subprocess.run([sys.executable, str(SCRIPT), "verify", *args], capture_output=True)
                self.assertNotEqual(result.returncode, 0)
                record.write_text(original)
            (packages / "latte-dock-ng-1.2.56-1-x86_64-fedora.rpm").write_bytes(b"changed")
            result = subprocess.run([sys.executable, str(SCRIPT), "verify", *args], capture_output=True)
            self.assertNotEqual(result.returncode, 0)

    def test_metadata_requires_every_supported_distribution(self):
        """Every supported distribution must contribute its own package."""
        required = {
            "arch": "latte-dock-ng-1.2.56-1-x86_64.pkg.tar.zst",
            "fedora": "latte-dock-ng-1.2.56-1-x86_64-fedora.rpm",
            "opensuse": "latte-dock-ng-1.2.56-1-x86_64-opensuse.rpm",
            "mageia": "latte-dock-ng-1.2.56-1-x86_64-mageia.rpm",
            "debian13": "latte-dock-ng_1.2.56-1+deb13u1_amd64.deb",
            "debian-testing": "latte-dock-ng_1.2.56-1_amd64.deb",
            "ubuntu": "latte-dock-ng_1.2.56-1ubuntu1_amd64.deb",
        }
        with tempfile.TemporaryDirectory() as directory:
            root = Path(directory)
            record = root / "candidate.json"
            packages = root / "dist"
            packages.mkdir()
            for name in required.values():
                (packages / name).write_bytes(name.encode())
            args = ["--version", "1.2.56", "--sha", "a" * 40, "--run-id", "123",
                    "--packages", str(packages), "--file", str(record)]
            subprocess.run([sys.executable, str(SCRIPT), "metadata", *args], check=True)
            data = json.loads(record.read_text())
            self.assertEqual(len(data["packages"]), 7)

            # Every distribution is required, including Mageia now that
            # Cauldron builds it again. A missing one must be named, even when
            # another package of the same format is still present.
            for distro, name in required.items():
                (packages / name).unlink()
                result = subprocess.run([sys.executable, str(SCRIPT), "metadata", *args],
                                        capture_output=True)
                self.assertNotEqual(result.returncode, 0, distro)
                self.assertIn(distro, result.stderr.decode())
                (packages / name).write_bytes(name.encode())

    def test_gentoo_thin_manifest_tracks_only_the_final_archive(self):
        with tempfile.TemporaryDirectory() as directory:
            root = Path(directory)
            package = root / "kde-misc" / "latte-dock-ng"
            package.mkdir(parents=True)
            (package / "Manifest").write_text("DIST stale-latte-dock-ng-1.2.55.tar.gz 1\nEBUILD old.ebuild 1\nMISC metadata.xml 1\nAUX patch.diff 1\n")
            (package / "latte-dock-ng-1.2.56.ebuild").write_bytes(b"new ebuild")
            (package / "latte-dock-ng-9999.ebuild").write_bytes(b"live ebuild")
            (package / "metadata.xml").write_bytes(b"<pkgmetadata/>\n")
            (package / "files").mkdir()
            (package / "files" / "patch.diff").write_bytes(b"patch")
            archive = root / "latte-dock-ng-1.2.56.tar.gz"
            archive.write_bytes(b"tagged source archive")

            record = MANIFEST_MODULE.update_manifest(package, archive)
            lines = (package / "Manifest").read_text().splitlines()
            self.assertEqual(lines, [record])
            self.assertIn("BLAKE2B " + hashlib.blake2b(archive.read_bytes(), digest_size=64).hexdigest(), record)

            first_manifest = (package / "Manifest").read_bytes()
            MANIFEST_MODULE.update_manifest(package, archive)
            self.assertEqual(first_manifest, (package / "Manifest").read_bytes())

            empty_archive = root / "latte-dock-ng-1.2.57.tar.gz"
            empty_archive.touch()
            with self.assertRaises(ValueError):
                MANIFEST_MODULE.archive_record(empty_archive)


if __name__ == "__main__":
    unittest.main()
