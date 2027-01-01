# Performance Measurement and Regression Acceptance

Use with the [Runtime Retest Workflow](development-testing-guide.md#runtime-retest-workflow).
Profile the workload before choosing a fix and compare comparable builds.

## Comparable artifacts

1. **A** is the validated pre-change revision; **B** adds only the change measured.
2. Record revisions/diff, compiler/flags, Qt/Plasma/compositor, kernel/GPU driver,
   geometry/scales/refresh rates, power profile and config fingerprint (no personal
   config contents).
3. Use matching Release or RelWithDebInfo modes (Debug runs do not predict Release
   cost); keep correctness retesting in canonical user Debug install.
4. Pair each executable with its own QML, project plugins and helpers (prefer separate
   prefixes and explicit roots from install manifest). Without isolation, do not
   report A/B numbers as comparable.
5. Do not switch or reset `main` to get isolated sources; keep artifacts needed for
   coredump reproduction until verification finishes.
6. Keep instrumentation output separate from uninstrumented samples; test seams must
   be bounded and inactive in normal use.
7. Launch with full Plasma session environment (e.g. `systemd-run --user` on VM).
   `XDG_CONFIG_DIRS` mismatches cause KSycoca rewrites that inflate idle CPU.
   `scripts/measure-process-family.py` flags windows overlapping a rewrite as
   `"valid": false` (`KSycoca rewritten at second N`); only valid windows compare.
   Enforced by `measurefamilyrulestest` (`autotests/test_measure_process_family.py`).

## Scenario matrix

Run the scenarios relevant to the change and the common interaction checks.
Keep window, task and applet counts fixed across A/B and record the operations.

| Scenario | Reproducible operation | What to observe |
| --- | --- | --- |
| Idle visible | Same screen/layout/windows; pointer outside dock; no pending animation; sample after warmup | CPU time, memory plateau, scheduling/timer activity |
| Idle hidden | Auto-hide settles; pointer stays away; wait for helper idle lease if applicable | Ongoing bindings/polls, helper lifetime, unexpected activation |
| Title-only updates | A controlled window changes title while its geometry/focus/desktop stay fixed | Metadata freshness, hint schedules/executions, CPU work |
| Hover/zoom | Repeat the same pointer sweep over the same tasks at fixed zoom/theme | Pixmap/texture work, frame duration/tail latency, visual fidelity |
| Edge relocation | Repeat bottom/right/top/left transitions, including rapid superseding changes | Layout passes, final geometry/readiness, task icon publication |
| Edit and drag | Enter/leave edit, reorder applets/tasks, close/cancel menus, then idle | Notification correctness, fallback polls, stale callbacks |
| Window state | Move/resize, activate, maximize, minimize, restore, desktop/activity changes | Hide/dodge behavior, task flags, latency, unrelated-view work |
| Resource cycles | Repeat affected open/close, create/remove or attach/detach operation at least 20 times | Live object/resource counts and retained-memory trend |
| Startup | Separate cold application-QML-cache and warm-cache runs with identical packages | Launch-to-usable latency and allocations; no global OS cache dropping |

Use synthetic windows in an isolated VM when automation would disturb the live
session. Never repeatedly restart the user's dock without an authorized task.

## Metrics and limitations

| Metric | Suggested method | Required interpretation |
| --- | --- | --- |
| Process CPU | pidstat or deltas of /proc/<pid>/stat user/system ticks over elapsed time | State whether 100% means one core; do not compare lifetime ps %CPU values. |
| Memory | /proc/<pid>/smaps_rollup, RSS and private-memory fields | Prefer PSS/private memory for ownership; report RSS separately and note allocator/driver retention. |
| Scheduling | pidstat -w, process context-switch counters and a supported wakeup trace | Context switches and timer triggers are proxies, not exact CPU wakeups. Mark exact wakeups unavailable if not measured. |
| QML work | QML profiler, bounded counters or trace markers for selected production callbacks | Count binding/layout/pixmap work, not just elapsed time; separate profiler overhead. |
| Frames | QML/scene-graph profiling supported by the selected Qt version | Report median, p95/p99 and dropped/over-budget frames where available; refresh-rate budget varies. |
| GPU | Supported per-process/driver allocation counters and graphics profiling | Report method and compositor ownership; RSS/PSS do not measure all GPU allocations. |
| Startup | A repeatable usable-state marker with monotonic timestamps | Process creation time alone is not dock readiness; cold/warm application caches are distinct. |

Measure the process family (dock, add-launcher when active, preview helper when
enabled) with summed PSS/private memory; omitting a helper is not a saving. Verify
exactly one PID and check `/proc/<pid>/exe` (and start time per interval to detect
restart/PID reuse); collectors handle exit without killing processes, ptrace or
privileged tracing. Missing tools are reported unavailable, never zero. Example
read-only capture:

```bash
latte_measurement_pid="$(pgrep -x latte-dock-ng)"
# Require exactly one PID and verify /proc/<pid>/exe before using these samples.
ps -p "$latte_measurement_pid" -o pid,comm,etime,rss
cat "/proc/$latte_measurement_pid/smaps_rollup"
pidstat -u -r -w -p "$latte_measurement_pid" 1 60
```

## Paired runs and decision rules

1. Predeclare the primary metric, relevant scenarios and expected work reduction
   before implementing. Examples: no new hint schedule for title-only events;
   no raster/texture recreation for an identical effective icon request.
2. Establish A/A repeatability with the same environment. Use a documented
   warmup (initially 30 seconds after startup/interaction settles) and a fixed
   sampling interval (initially 60 seconds for steady-state scenarios).
3. Perform at least five paired A/B runs. Alternate ordering or use ABBA to
   reduce warmup/load bias. Interactive scenarios use identical operation
   sequences; record deviations and retry invalid pairs. Never select only the
   best B or worst A result.
4. Preserve per-run data and show paired deltas, median, spread and outliers.
   For frames retain distribution/tail results, not merely average FPS.
   Thermal throttling, background loads and differing caches invalidate a pair
   if they materially differ; record exclusions with their reason.
5. Accept an optimization only when its intended production work decreases and
   representative measurements support the benefit without a regression beyond
   the established noise range in response/frame latency or retained resources.
   If work counts improve but CPU is below resolution, state that precisely;
   do not advertise a measured CPU saving. A material tradeoff needs an explicit
   user decision on the concrete results before accepting the batch.
6. Do not impose an invented universal CPU percentage, MB target or 60-FPS goal
   across hardware. Freeze any project-specific threshold in the batch record
   before results are collected; do not loosen it retrospectively.
7. After resource cycles, allow documented caches/helper leases to settle.
   Require no unexplained persistent growth in live objects/resources or memory
   slope. RSS need not return byte-for-byte because allocators can retain pages.
   Investigate a growth trend with object/allocation evidence, not RSS alone.

## Functional acceptance

Run the affected GCC/Clang tests and QML checks before desktop retest. Preserve
and exercise all applicable features; this matrix narrows measurement, not
feature support. Include the relevant combinations of:

- Four edges, horizontal/vertical orientation, center/justify alignment,
  multiple screens, hotplug and integer/fractional scale.
- Task title tooltips, hover highlight, grouped-window actions, middle-click
  close, scroll minimize, drag auto-pin and edit-mode interaction.
- Digital clock, systray, volume, appmenu, clipboard and separator/spacer
  sizing, popup positioning and interaction where the touched path affects them.
- Automatic hiding/dodge decisions, menus/submenus, overlapping hiding blockers,
  startup/reconfiguration, component removal and restart/clean quit.
- Preview enabled/disabled choices, helper failure fallback, stale messages,
  hover changes and idle exit when the preview path is touched. Do not enable
  the legacy preview Loader or change user feature choices for convenience.

Run functional checks under the Runtime Retest Workflow's Debug install and
inspect logs for new warnings. Teardown changes need coredump baselines and quit
markers; crash fixes need pre/post reproduction separately from performance data.
Coordinate real logout/shutdown with the user.

## Evidence and failure handling

Record environment, per-run data, unavailable counters, operation sequences,
functional/log/clean-quit results and tradeoffs; scrub personal titles/paths before
publishing.

If a regression appears, stop dependent work, keep the failing scenario and add a
focused regression test where practical. Unreproduced benefit or missing desktop
checks means Pending validation — never delete fallbacks to claim savings.

[Qt performance guidance](https://doc.qt.io/qt-6.8/qtquick-performance.html) supports
profiling real bindings/work and bounded lifetimes within project visibility and
ownership constraints (not blanket unloading).
