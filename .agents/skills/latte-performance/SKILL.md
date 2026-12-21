---
name: latte-performance
description: Use when measuring Latte Dock NG performance or validating an optimization with comparable A/B runs, functional checks, and reproducible evidence.
---

# Latte performance

Follow the [performance guide](../../../docs/performance-validation-guide.md)
and use the [runtime skill](../latte-runtime-retest/SKILL.md) for desktop work.

- Predeclare the primary metric, scenarios, and acceptance threshold. Compare
  matching Release artifacts, configuration, hardware, and session environment;
  keep each binary with its matching QML, plugins, and helpers.
- Establish A/A repeatability, then collect at least five paired A/B runs with
  alternating order. Include the full process family and preserve per-run data.
  Invalidate windows affected by KSycoca rewrites, load, or cache differences.
- Run the relevant GCC/Clang tests, QML checks, and Plasma interactions. Do not
  sacrifice feature coverage or repeatedly restart the user's dock for samples.
- Report unavailable metrics, skipped checks, spread, and regressions. Do not
  claim a benefit without reproducible evidence or invent a universal target.
