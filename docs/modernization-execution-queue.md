# Modernization execution queue

Reopen these candidates when new evidence meets the conditions below.

## Remaining candidates

| Candidate | State | Evidence required before reopening |
| --- | --- | --- |
| A5 policy extraction | Deferred | A concrete ownership defect, duplicated policy or measured maintenance/build benefit. |
| P1b title-only fast path | Deferred | A bounded event-correlated latency seam. The Release measurement found no CPU or PSS savings. |
| P3a edge-layout refresh | Deferred | A production-owned latest-generation geometry publication acknowledgement. |
| P4 shared task query | Deferred as unjustified | A materially different workload showing meaningful duplicate-model cost. Five model-cost pairs found zero CPU delta and −15 KiB median PSS. |
| P5 background shadow | Deferred as unjustified | Evidence of removable allocation or frame cost. Five RHI pairs found zero texture-operation and median frame-time deltas. |
| P6 QML module caching | Deferred as unjustified | Material, repeatable cold/warm module benefit and an override-safe prototype. Existing component-specific results are mixed-direction noise. |
| Legacy borderless maximization | Deferred | A KWin integration with explicit teardown and reliable ownership tracking. On KWin 6.7.6, unloading the probe did not restore its owned `Window.noBorder` changes, and no `noBorderChanged` notification is available. |
| Window-derived palette controls | Deferred | A verified Plasma 6 provider for both active and touching windows, including fallback when the provider disappears. |

## Legacy borderless maximization evidence

The original implementation had a global `canDisableBorders` gate and a
per-layout `disableBordersForMaximizedWindows` preference, both defaulting to
false. Single-layout mode used the sole central layout. Multiple-layout mode
enabled the policy when any central layout assigned to the current Activity
opted in. It wrote KWin's global `BorderlessMaximizedWindows` configuration and
requested a compositor reconfiguration; a Wayland replacement must not resume
writing that global preference.

An isolated headless KWin 6.7.6 probe with ordinary Qt Wayland windows confirmed
that `Window.noBorder` is writable. The probe restored borders it owned on
unmaximize, left pre-existing undecorated windows untouched, and did not force a
window borderless again after a manual border restoration. These limited
successes do not satisfy the lifecycle gate:

- `Window.noBorderChanged` is unavailable, so external rule and manual changes
  cannot be tracked directly while the policy is active.
- `org.kde.kwin.Scripting.unloadScript` returned success while a maximized
  window still owned by the probe remained borderless. Defining a script-global
  `shutdown()` function did not provide an unload callback.
- Consequently there is no verified cleanup path for disable, Latte quit or
  crash, and script unload. Later lifecycle scenarios were not run after this
  required gate failed.

No Layout Details control or legacy preference migration was added, and current
layout behavior remains unchanged. Reopen only after demonstrating explicit
cleanup for disable, unload, quit, crash, and session restart, together with
safe coexistence with pre-existing decorations, manual changes, and KWin rules.
