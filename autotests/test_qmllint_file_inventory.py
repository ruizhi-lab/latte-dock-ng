#!/usr/bin/env python3
"""Check QML lint inventory and syntax-gate option discovery."""

from __future__ import annotations

import os
from pathlib import Path
import shutil
import subprocess
import tempfile


ROOT = Path(__file__).resolve().parents[1]
INVENTORY_SCRIPT = ROOT / "scripts" / "qmllint-files.sh"


def main() -> int:
    with tempfile.TemporaryDirectory(prefix="qmllint-inventory-") as temporary:
        root = Path(temporary)
        subprocess.run(["git", "init", "-q", str(root)], check=True)
        tracked = (
            "containment/AppletItem.qml",
            "autotests/qml/tst_keyboard.qml",
            "autotests/fixtures/qmllint-baseline/negative.qml",
            "docs/help/example.qml",
            "docs/modernization-results/run/diagnostic.qml",
        )
        for relative in tracked:
            path = root / relative
            path.parent.mkdir(parents=True, exist_ok=True)
            path.write_text("not required to parse; this test checks only inventory\n", encoding="utf-8")
        subprocess.run(["git", "-C", str(root), "add", "--", *tracked], check=True)

        # Untracked build output stays out, while production, test, fixture and
        # ordinary documentation QML remain covered. Only archived results go.
        untracked = root / "containment/generated.qml"
        untracked.write_text("Item {}\n", encoding="utf-8")
        expected = sorted(path for path in tracked
                          if not path.startswith("docs/modernization-results/"))
        result = subprocess.run(
            ["bash", str(INVENTORY_SCRIPT), str(root)],
            check=True,
            capture_output=True,
            text=True,
        )
        actual = result.stdout.splitlines()
        if actual != expected:
            raise AssertionError(f"unexpected tracked QML inventory: {actual!r}")

        cli = subprocess.run(
            ["bash", str(INVENTORY_SCRIPT), str(root)],
            check=True,
            capture_output=True,
            text=True,
        )
        if cli.stdout.splitlines() != expected:
            raise AssertionError("qmllint-files.sh output is not deterministic")

        failure = subprocess.run(
            ["bash", str(INVENTORY_SCRIPT), str(root / "missing-checkout")],
            capture_output=True,
            text=True,
        )
        if failure.returncode == 0:
            raise AssertionError("qmllint-files.sh accepted a non-Git root")

        bash = shutil.which("bash")
        if bash is None:
            raise RuntimeError("cannot test missing-Git behavior: Bash is unavailable")

        qmllint = root / "qmllint-qt6"
        qmllint.write_text(
            "#!/bin/bash\n"
            'if [[ "$1" == "--help-all" ]]; then\n'
            '    printf "  --unqualified <%s>  warning\\n" "$QMLLINT_FIXTURE_LABEL"\n'
            '    printf "  --Quick.anchor-combinations <%s>  warning\\n" "$QMLLINT_FIXTURE_LABEL"\n'
            "else\n"
            '    printf "%s\\n" "$@"\n'
            "fi\n",
            encoding="utf-8",
        )
        qmllint.chmod(0o755)
        for label in ("level", "severity"):
            environment = dict(os.environ, PATH=f"{root}:{os.environ['PATH']}", QMLLINT_FIXTURE_LABEL=label)
            syntax = subprocess.run(
                [bash, str(ROOT / "scripts/qmllint.sh"), str(root / tracked[0])],
                check=True, capture_output=True, text=True, env=environment,
            )
            for category in ("--unqualified", "--Quick.anchor-combinations"):
                if f"{category}\ndisable\n" not in syntax.stdout:
                    raise AssertionError(f"syntax gate ignored {category} <{label}>")

        no_git_environment = os.environ.copy()
        no_git_environment["PATH"] = ""
        missing_git = subprocess.run(
            [bash, str(INVENTORY_SCRIPT), str(root)],
            capture_output=True,
            text=True,
            env=no_git_environment,
        )
        if missing_git.returncode == 0:
            raise AssertionError("qmllint-files.sh accepted a missing Git executable")

    print("QML lint inventory: PASS (tracked non-result QML retained; archived result copies excluded)")
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
