# QML lint baseline review

The reviewed [machine baseline](qmllint-baseline.json) records the tracked
QML inventory, tool and environment fingerprint, process exit codes, and
normalized diagnostic identities with multiplicities. Read its `tool`,
`environment` and `manifest` fields for the current versions and coverage.
See the [testing guide](development-testing-guide.md#deep-qml-lint-and-baseline-review)
for the commands to reproduce and compare a report.

## Dynamic interface exceptions

The following patterns explain why some warnings need a host-aware decision;
they do not waive every diagnostic in a listed file or category:

- `unqualified`: Plasma applet context properties, QML delegate roles and
  aliases supplied by a containing component. Add explicit IDs or typed inputs
  when they preserve the owning component's contract.
- `missing-property`: properties on objects exposed as `QObject` or
  `QQuickItem`, including Plasma's runtime applet/context interfaces. Confirm
  the owning runtime type before converting these accesses; do not add fake
  declarations solely to silence lint.
- `unresolved-type`: `org.kde.latte.private.app` types are exposed through the
  application host and are not independently loadable by standalone qmllint.
  The module's qmldir, referenced plugin library and typeinfo metadata are
  checked from the build tree. A real host smoke test remains a separate
  requirement; a loose-file or standalone import is not evidence of it.

All other identities remain visible and count toward the same baseline. No
whole-file `missing-property` suppression is permitted.

## Promotion and refresh rules

1. A category can be promoted to an error only after two consecutive runs with
   the same tool/environment/import fingerprint, zero warnings in that
   category, and green CI for both runs.
2. Baseline refresh is a reviewed change. Capture the proposed report, compare
   it against the current baseline, inspect both `added` and `removed` identity
   lists, explain intentional additions, and run the full validation matrix.
   Never generate or accept a baseline automatically in CI.
3. An environment, qmllint format/revision, or QML file inventory change is
   incomparable. Establish a fresh candidate and review its full delta rather
   than suppressing the mismatch.
4. Syntax errors, failed qmllint processes, incomplete coverage and failed
   imports of build-owned modules remain unconditional failures.
5. Raw JSON chunks, stderr, manifest, normalized current report, comparator
   output and tool version are retained under each build directory and uploaded
   as CI evidence.

## Blueprint ruler and Spacer review

The GCC Release and Clang Release reports from
[build 47355699219](https://github.com/ruizhi-lab/latte-dock-ng/actions/runs/47355699219)
produced identical diagnostics and complete file coverage with qmllint 6.12.0.
The inventory grew from 245 to 249 files, adding the ruler controls and the
three Spacer QML files.

The full delta adds 61 diagnostic occurrences and removes 11. The added
unqualified references cover host-provided applet and editor context,
including translations. The added missing-property diagnostics cover guarded
widget capabilities, the Latte bridge, and the Spacer's declared KConfig
keys. The Wayland fixture verified the bridge, wheel capability, exact
settings writes and reload. The common length-bounds operation removed
hoisted declarations from Appearance. Both reports compared cleanly with the
reviewed inventory and diagnostic counts.
