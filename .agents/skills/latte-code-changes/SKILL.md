---
name: latte-code-changes
description: Use when implementing or changing Latte Dock NG C++, QML, build scripts or packaging (not po/ or handbook-only text edits).
---

# Latte code changes

- One owner per mutable state; typed context-bound connections; guard queued work/
  teardown; C++20 initialized members, const correctness, KDE `i18n`/`i18nc`; nearby
  style. `formatter.sh` on touched C++ only without whole-file churn.
- Read only relevant sections of [contracts](../../../docs/architecture-contracts.md)
  (e.g. Core ownership, Style presets), never the whole file.
- QML: typed inputs, reactive bindings. `org.kde.latte.private.app` resolves only in
  host/smoke tests, not standalone QML runners. Review CI/packaging on dependency changes.
- QML gate (QML changes only): before editing on clean QML tree run
  `bash scripts/qmllint-local-check.sh build/modernization/gcc-debug --record`,
  then `bash scripts/qmllint-local-check.sh build/modernization/gcc-debug` after
  changes; require `"added": []` (exits non-zero on added). `docs/qmllint-baseline.json`
  is CI-only, never edit locally.

## Required gates

- Code/build (presets: 8 jobs, `all` + `latte-autotests`, fail on zero tests):
  ```bash
  cmake --preset gcc-debug && cmake --build --preset gcc-debug && ctest --preset gcc-debug
  cmake --preset clang-debug && cmake --build --preset clang-debug && ctest --preset clang-debug
  ```
- Shell/packaging: `python3 autotests/installscriptbehavior.py` and
  `shellcheck --shell=bash --severity=warning install.sh uninstall.sh scripts/install-common.sh scripts/check-system-package.sh scripts/publish-shared-install.sh docker/verify-install.sh`.
- Build/install: `./install.sh --user` (auto memory/cgroup job cap).
- Handbook text only: `ctest --preset gcc-debug -R '^handbookdocumenttest$'`
  (after configure); no QML/runtime retest needed.
- Plasma runtime changes only: [runtime skill](../latte-runtime-retest/SKILL.md).
- Read [Required Verification](../../../docs/development-testing-guide.md#required-verification)
  (lines 16–93) only for build/test/static-analysis setup changes or non-preset commands.
- Tool economy: read line ranges, batch independent calls, skip rereads after edits.

## Helper script

`scripts/run_preset_checks.py` (Python stdlib, path relative to this skill dir):
runs preset gates sequentially via subprocess exit codes (no shell pipe masking),
logging to files and printing tails on failure. Default runs both `gcc-debug` and
`clang-debug` (`--presets ...`, `--qml-lint` for `qmllint-local-check.sh`,
`--record-qml` refuses to record when QML files are modified).
