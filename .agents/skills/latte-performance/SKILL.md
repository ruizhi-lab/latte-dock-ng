---
name: latte-performance
description: Use when measuring Latte Dock NG performance or validating an optimization with A/B runs and reproducible evidence.
---

# Latte performance

Follow the [performance guide](../../../docs/performance-validation-guide.md) and
[runtime retest guide](../../../docs/runtime-retest-guide.md).

- Predeclare primary metric, scenarios and threshold. Use matching Release builds
  with identical config, hardware and session env, each binary paired with its own
  QML, plugins and helpers.
- Establish A/A repeatability, then >=5 paired alternating A/B runs on the full
  process family, keeping per-run data and discarding KSycoca/load/cache anomaly
  windows flagged by `measure-process-family.py`.
- Functional gates per unified policy: GCC and Clang debug preset builds and tests,
  QML checks for QML changes, and Plasma functional checks. Never trade feature
  coverage or repeatedly restart the user's dock for samples.
- Report spread, unavailable metrics, skipped checks and regressions. Claim no
  benefit without reproducible evidence or invented universal CPU/FPS/MB targets.
