---
name: latte-performance
description: Use when measuring Latte Dock NG performance or validating an optimization with comparable A/B runs, functional checks, and reproducible evidence.
---

# Latte performance

Follow the [performance guide](../../../docs/performance-validation-guide.md)
and [runtime skill](../latte-runtime-retest/SKILL.md).

- Predeclare primary metric, scenarios and threshold. Compare matching Release
  builds with identical config, hardware and session env, keeping each binary
  paired with its own QML, plugins and helpers.
- Establish A/A repeatability, then >=5 paired A/B runs in alternating order,
  measuring the full process family and keeping per-run data. Discard windows
  with KSycoca rewrites, load or cache anomalies (`measure-process-family.py`).
- Run GCC/Clang tests, QML checks and Plasma functional checks; never trade feature
  coverage or repeatedly restart the user's dock just for samples.
- Report spread, unavailable metrics, skipped checks and regressions. Never claim
  benefit without reproducible evidence or invent universal CPU/FPS/MB targets.
