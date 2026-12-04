# Restore original Latte Dock panel behavior in NG

Implement the user-visible behavior of historical Latte revision `ad49373cf` on the current NG Wayland runtime. A user can switch an existing view between Dock and Panel, create a panel from a template, and use both types in one layout.

## Reference and design

Read the following files with `git show ad49373cf:<path>`. The pinned revision defines the behavior when older Latte versions differ.

| Historical source | Contract to port |
| --- | --- |
| `shell/package/contents/controls/TypeSelection.qml` | Dock and Panel buttons operate on the edited view. Apply the selected settings once and keep the view, screen, edge, applet instances and their configuration. Switching back applies the historical Dock defaults. |
| `containment/package/contents/ui/main.qml` | The checked type follows effective settings. Panel requires Justify alignment or equal minimum and maximum lengths, a sufficiently thick background and a maximum zoom factor of one. Trace the custom-shadow and forced internal floating-gap exceptions and initialization fallback in both type bindings. |
| `plasmoid/package/contents/ui/AppletAbilities.qml` | The type request also updates launcher bounce, window attention and grouped-window animations on participating Latte Tasks applets. |
| `shell/package/contents/templates/Default Panel.view.latte` and `Empty Panel.view.latte` | Port both creation templates, including edge, visibility, applet order, grouping and nested tray configuration. Resolve historical plugin IDs against supported Plasma 6 equivalents. Seed applets only on creation. |

Panel selection applies Always Visible, Justify, a themed background at panel size 100, panel shadows, zero zoom and disabled applet shadows. It also changes tooltip, empty-area dragging, automatic sizing, popup background and floating-gap settings. Panel size here controls background thickness. The original button does not set a fixed screen-edge length. Port each active assignment on both buttons, including asymmetric assignments. Keep settings editable afterward.

Support the original start, center and end groups for Justify, including editable boundaries, empty groups and cross-group dragging. Reimplement their behavior using NG's containment layout manager. The current splitter path documents Qt 6 alignment regressions. Verify the resulting placement and persistence before enabling it for users.

## Execution sequence

1. Read [repository instructions](../AGENTS.md), the [architecture overview](architecture-overview.md) and the [testing guide](development-testing-guide.md). Record branch and working tree state. Map every historical preset assignment, type predicate, splitter position and template plugin to its NG equivalent. Record intentional compatibility adaptations and missing capabilities.
2. Trace the historical type request from selector through containment to task applets. Trace the effective type back to the editor and configuration writer. Implement one effective-type calculation and expose it through the existing View property. Treat saved historical type values as compatibility data. Establish an opt-in or format discriminator where needed so existing dock-only NG layouts keep their previous behavior on upgrade, including docks whose settings happen to satisfy the Panel predicate.
3. Add in-place selection to the view editor and port both sets of assignments and task animation handling. Keep Classic and Modern Dock style controls distinct from Dock/Panel selection. Exercise manual changes after each selection and verify effective-type updates without reapplying defaults.
4. Port Justify group arrangement and serialization. Trace historical splitter encoding, drag/drop and restore order. Exercise horizontal and vertical layouts, asymmetric side groups, empty groups and fixed-length non-Justify panels. Reuse NG positioning, visibility and Wayland work-area management.
5. Port Default Panel and Empty Panel through the existing template creation, copy and import/export paths. Verify historical files with representative fixtures. Preserve applet identity and configuration on switch and reload. Update the English handbook and affected translations and run handbookdocumenttest.

## Acceptance and handoff

- Switch an edited Dock to Panel and back on the same edge and screen. Verify preset values against both historical button handlers. Confirm applet IDs, settings and ordering survive. Test Latte Tasks as well as the default template's Plasma task manager.
- Change zoom, alignment, lengths, background thickness and floating settings individually. Compare effective type and editor selection with the reference predicates. Verify both fixed-length and Justify routes.
- Drag an applet across group boundaries, empty a group and restart. Compare group placement and ordering before and after restart and export/import.
- Create both templates. Check the default template's applets and nested tray, and confirm an empty panel remains empty after restart.
- Load an existing NG Classic and Modern dock and an original Latte panel fixture. Validate upgrade, copy and round trip separately. In a mixed layout verify panel removal releases the work area. Check adjacent native panels, vertical edges, multi-screen moves and mixed scaling.
- Run affected GCC and Clang builds with -j8, tests and QML checks. Follow the testing guide for a session-bound debug launch, clean exit and log review. Report observed results, unavailable scenarios and any deviations from the pinned reference.

## Implementation tasks for the executing model

Complete the tasks in order. Keep each change reviewable and run the affected checks before moving on.

### 1. Capture the historical behavior as implementation inputs

- Make a mapping of every active assignment in the historical Dock and Panel handlers. Record target property, historical value, NG equivalent and any missing capability. Confirm which values affect the type predicate and which only change presentation or interactions.
- Read the historical layout manager's splitter save and restore paths and both panel templates. Record the exact index convention and the behavior of missing, equal and out-of-range boundaries. Use the templates as fixtures for the subsequent tasks.
- Trace the current settings editor, unloaded layout queries and storage paths. Record where the current code forces Dock, and where `viewType` is written or exposed to existing consumers.

### 2. Implement type selection, compatibility and preset application

- Start at `declarativeimports/coretypes.h.in`, `app/view/view.cpp`, `app/layout/genericlayout.cpp` and `app/layout/centrallayout.cpp`. Preserve the Dock numeric value. Define how old NG layouts, historical imports and participating views are recognized before changing restore behavior. A copied or exported participating view must retain participation even if its current effective type is Dock.
- Compute effective type from live resolved settings and publish changes via the existing View property. Validate the two stages of the historical predicate including forced internal floating gaps, custom background and initialization. Keep the persisted type for consumers that cannot inspect the live view and check it against the live result after restore.
- Wire the historical selection actions into the current editor. Inspect `app/view/settings/primaryconfigview.cpp`, `app/view/settings/dockpresetdefaults.h` and the editor pages under `shell/package/contents/configuration`. Trace explicit actions through containment to participating task applets. Apply assignments only on user selection. Keep the editor synchronized when changed settings indirectly change the effective type.
- Verify both selections against the mapping, including an edited view with existing widgets. Verify restart after changing a predicate input and confirm no preset is applied during restore.

### 3. Implement and validate Justify groups

- Start with `containment/plugin/layoutmanager.cpp` and `containment/package/contents/ui/main.qml`. Trace `splitterPosition`, `splitterPosition2`, `usesLegacyJustifySplitters()` and the QML branches that rejoin layouts or destroy splitters. Use the serialized applet order and group boundaries as inputs for restore.
- Make one reorder operation publish the new applet order and boundaries together. Verify that moving a widget across a boundary removes it from its old group, inserts it once in the destination group and persists the result. Check deletion and insertion on either side of both boundaries.
- Verify group placement on top and side edges and under narrow geometry. Exercise two populated side groups with different lengths, empty groups, movement of each boundary and transitions between Justify and other alignments. Check existing Dock ordering and fixed-length Panel geometry independently.

### 4. Wire templates and review integrated behavior

- Trace template enumeration and installation under `shell/package/contents/templates`, import in `app/settings/viewsdialog/viewshandler.cpp` and serialization in `app/layouts/storage.cpp`. Add Default Panel and Empty Panel using the existing discovery and creation flow. Validate containment and nested tray IDs after import and copy.
- Use the normal editor to create both templates, switch type on an existing Dock, export each, and import the exports into a test layout. Verify applet identities across switching and distinct IDs across copies. Confirm an empty panel stays empty.
- Validate a mixed layout through `app/view/positioner.cpp`, `app/view/visibilitymanager.cpp` and the existing Wayland integration. Check that moving or deleting an Always Visible panel updates the correct work area and that popup positioning follows the repository's dialog geometry rule. Sync the handbook with the resulting editor behavior.

### 5. Run verification and record evidence

For each compiler, configure with `cmake --preset gcc-debug` or `cmake --preset clang-debug`, build with the corresponding `cmake --build --preset <preset> -j8` and run `ctest --preset <preset> --output-on-failure`. Run `ctest --preset <preset> -R handbookdocumenttest --output-on-failure` for the handbook and use the QML syntax and deep lint commands from the testing guide. Run the Plasma Wayland acceptance scenarios in the isolated debug installation. Record the commands, compiler diagnostics, expected and observed behavior, unsupported historical settings, and scenarios that could not be exercised.

## Edit-mode behavior to audit and restore

Complete this work alongside the type selector and Justify group tasks. Use
the original editor in the pinned revision and the NG removal diffs as
separate evidence for which interactions existed and why they changed.

1. Compare the parent and result of `a877f7cae` for the type selector and
   canvas editor. Inspect `CanvasConfiguration.qml`, `HeaderSettings.qml`,
   `SettingsOverlay.qml` and the ruler under
   `shell/package/contents/configuration/canvas`. Restore Panel-specific
   controls and ruler behavior where the diff confirms a user-visible loss.
   Check that the ruler tracks the current view's effective length and reacts
   to type, edge and screen changes while editing.
2. Restore editable Justify group boundaries through the current applet drag
   and order paths. Use `713ed676f`, `f2cfde99e` and `e6dda4189` to locate
   removed creation, drop and restore behavior. Verify dragging boundaries
   separately from dragging applets. Exiting edit mode during a drag should
   clear temporary state and leave the last committed order and boundaries.
3. Audit the pencil-button Configure Applets workflow separately against
   `ad8525c8d`. NG removed it because its overlay had tooltip races, its drag
   path was incomplete and its ruler text could lose contrast. If the
   historical workflow adds a distinct action to the current editor, specify
   that action and its scope before restoring an entry point. Reuse current
   NG applet reordering and context menus. Verify overlay labels, contrast,
   pointer routing and cleanup when leaving edit mode or closing the view.
4. Test a Panel and a Dock open in the same layout. Switch the edited view,
   move widgets across Panel boundaries, invoke each view's context menu,
   exit and reopen editing, then restart. Confirm that transient edit state
   clears, applet settings and group boundaries persist, and ordinary task
   input resumes. List each historical control audited with the source commit,
   the resulting NG interaction and its verified behavior.

## Implementation audit

The Type selector in Behavior applies the following historical assignments.
The checked button follows the resolved type. Manual settings and restored
layouts do not invoke either preset.

| Historical assignment | Dock | Panel | NG implementation |
| --- | --- | --- | --- |
| Visibility mode | Dodge Active | Always Visible | Existing View visibility mode |
| Alignment | Center | Justify | Same setting |
| `useThemePanel`, `panelSize` | true, 5 | true, 100 | Same settings. Background thickness contributes to effective type. |
| `panelShadows` | Keep current | true | Same setting |
| `appletShadowsEnabled`, `zoomLevel` | true, 16 | false, 0 | Same settings. Effective maximum zoom contributes to type. |
| `titleTooltips` | Keep current | false | Same setting |
| `dragActiveWindowEnabled`, `autoSizeEnabled` | false, true | true, false | Same settings |
| `scrollAction` | None | Keep current | Same setting |
| `solidBackgroundForMaximized` | false | Keep current | Same setting |
| `backgroundOnlyOnMaximized`, `disablePanelShadowForMaximized` | false, false | false, false | Same settings |
| `plasmaBackgroundForPopups` | false | true | Same setting |
| `floatingInternalGapIsForced` | true | false | Same setting. An enabled edge margin and a forced internal gap resolve to Dock. |
| `backgroundRadius`, `backgroundShadowSize` | Keep current | -1, -1 | Same settings. Panel also clears the NG rounded-background preset and enables all corners to use the themed background. |
| `solidPanel`, `colorizeTransparentPanels` | false, false | false, false | These historical switches have no NG configuration entries. |
| Latte Tasks launcher bounce, attention and grouped-window animations | enabled | disabled | Update the existing task applets' configuration. |

Views participate through `panelBehaviorEnabled`. A receiving layout uses that
flag independently of the saved numeric type, so a participating view can
reload as Dock and become Panel when its settings qualify again. Effective
type additionally checks equal minimum and maximum lengths as the alternative
to Justify, and follows the custom-background and startup checks in the
containment.

Explicit layout and view-template imports enable participation on the copy
when an original Latte containment has a saved Panel type and no NG flag.
This runs before the copied configuration is opened by the layout or imported
into Plasma. An existing flag is preserved, including an explicit false value.

Justify stores the first boundary as start count plus one and the second as
start-plus-center count plus two. An absent first boundary defaults to zero
start items. An absent second boundary defaults to the total item count.
Restoration clamps both counts and permits equal counts for an empty center.
The Default Panel template uses the Plasma 6 application launcher, pager,
Icons-only Task Manager, margins separator, system tray with its private
containment, digital clock and Show Desktop. Empty Panel starts with no applet
order and with both group boundaries before the first item. Panel views host
the native Plasma Pager on all edges. Its previews follow the panel axis
when the installed Pager exposes its grid sizing properties. This does not
change the global KWin desktop grid.

| Historical control audited | Current interaction |
| --- | --- |
| Type selector removed in `a877f7cae` | Behavior → Type edits the selected view. Appearance retains its separate Classic and Modern Dock Style presets. |
| Canvas edge controls and ruler in `a877f7cae`; ruler removal in `41c9375d3` | The vertical edge controls remain in the canvas. The Panel ruler follows the resolved view bounds in canvas coordinates. The canvas passes pointer input to the containment, so length continues to be adjustable in Appearance. The historical ruler's wheel adjustment is omitted. |
| Splitter creation, drop and restore removed in `713ed676f`, `f2cfde99e` and `e6dda4189` | Panel Justify handles preview a boundary move while pressed and commit it on release. They are removed when editing ends. Widget reordering uses the current applet drag path. |
| Configure Applets pencil and overlay removed in `ad8525c8d` | The current applet context menu handles Configure, Remove and Use Icon Theme Colors. While editing, it also exposes Lock Widget Zoom for applets in the edited containment. The action reads the layout manager's saved lock state and writes only the clicked applet's setting. The existing editor handles applet drag. These actions cover the old overlay's controls through the existing menu and drag paths. |

The [blueprint editor follow-up](blueprint-editor-design-and-execution-plan.md)
records the restored grid, pencil hover actions, and wheel length control
for both Dock and Panel.

## Verification evidence

- GCC and Clang Debug presets built with `-j8` and produced no compiler
  diagnostics. Both full suites passed all 68 tests with local Unix sockets
  available, including the handbook document test.
- The QML syntax gate passed. Deep lint resolved the build modules and
  generated diagnostics with local Qt 6.11.3. The comparison could not use the
  reviewed Ubuntu/KDE Neon baseline because the tool fingerprints differed.
  The Ubuntu/KDE Neon Qt 6.12 reports for GCC Debug, GCC Release, and Clang
  Release from CI run 47150640267 agreed on all 246 files and diagnostics.
  Review added the warning-free vertical desktop switcher to the inventory
  and accounted for 58 additional warnings and three removed warnings,
  including dynamic View properties, configuration keys, and applet
  component context. All three captured reports compare cleanly with
  the reviewed baseline. The same run's Clang Debug job found a Qt
  container detach in imported-panel handling, addressed by keeping the
  group list const for iteration.
- An offscreen Qt Quick check instantiated the canvas overlay and exercised
  horizontal and vertical ruler geometry, clipping on the canvas, changes in
  screen-relative origin and visibility after changing back to Dock.
- The Plasma Wayland Debug smoke run used a graphical session-bound user unit
  with a temporary install, configuration and D-Bus session. A mixed layout
  assembled from Default Dock, Default Panel and Empty Panel initialized all
  three top-level views. The Default Panel restored seven top-level applets
  and its nested tray. Plasma migrated the tray's saved subcontainment into
  the tray applet's own configuration. After restart, the Default Panel kept
  its applet order and Empty Panel still contained zero applets. Both runs reached the
  clean teardown markers and produced no new coredump entry. The private bus and
  temporary executable could not exercise the full KWin and Plasma services.
  The logs showed unavailable KWin D-Bus and shortcut services, portal
  registration warnings and missing Plasma window management activation.
- The user reported that the remaining interactive checks passed, including
  moving both vertical views to the secondary output. Single-panel removal
  needed a separate work-area measurement because the user did not see a
  maximized window move.
- The widget zoom action passed both 68-test Debug suites and the mixed-layout
  startup and clean-quit smoke run. To verify its interaction, open a widget's
  context menu while editing a Dock with hover zoom enabled, toggle Lock Widget
  Zoom, close the editor and compare the widget with its neighbours on hover.
  Reopen the editor after restarting to check the saved checkbox, and use a
  neighbouring Panel to confirm that the action targets only the clicked widget.
- A user Debug retest on the real Plasma Wayland session used horizontal and
  vertical Dock, Justify, fixed-length and empty views. The user reported no
  visible issues in their manual pass. The screenshot check and saved layout
  exposed a separate startup issue: an older binding in
  `BindingsExternal.qml` wrote Dock to the same View type as the effective-type
  binding. With the older writer removed, both empty views kept Panel type
  after startup, had empty applet orders, and rendered at the top and right
  edges. The manual fixtures also rendered 55% fixed-length panels in both
  orientations. The QML syntax gate and the QML smoke, source-contract and
  containment-layout tests passed after the fix. No new coredump was recorded.
- A layout assembled from the original Default Panel template and the
  original Empty Panel view from `ad49373cf` were imported through the
  running Debug application's layout and view entry points. Both restored
  as Panel and the empty view had zero applets.
  Duplicating Default Panel gave the copy distinct top-level applet IDs and
  preserved the nested tray configuration. Two control imports confirmed
  that an explicit false flag and an unmarked saved Dock both remain Dock.
  The source files' checksums were unchanged. GCC and Clang Debug each
  passed all 68 tests after the import change.
- The backup serializer used by the Views dialog exported Default Panel and
  Empty Panel from a saved layout. Reimporting both files into the running Debug
  application preserved the populated panel's seven applets, their order, both
  Justify boundaries and the nested tray plugins. The imported Empty Panel had
  no applets. The export file dialog itself was outside this check.
- The running Debug application also created Default Panel and Empty
  Panel by name through the same template lookup and creation path used
  by the editor. Switching away and back retained distinct containment
  IDs and edges, the Default Dock's original applet, the Default Panel's
  seven applets, both Justify boundaries and the nested tray, and the
  Empty Panel's empty order. The export-as-template serializer and
  reimport produced the same result. A view that currently resolved to
  Dock also retained its Panel participation flag, manually configured
  zoom 12 and background size 87 through template export and reimport.
  These checks did not add a coredump.
- KWin reported a maximization area of approximately 2258.82 logical pixels
  wide on DP-1 before the right-edge Always Visible Panel loaded, then 2209
  while it was present. Switching back to the empty layout recovered the
  original area exactly. This verifies release on layout unload.
- For single-panel removal, the Plasma layout reported a larger area on
  DP-3 as soon as the panel disappeared. The original KWin exclusive zone
  stayed in place until the undo window expired and the view was destroyed.
  In the A/B test, the old build still reported a KWin maximize width of
  1221 logical pixels two seconds after removal. The fixed build expanded
  from 1221 to about 1270.59 within the same interval. Invoking the Plasma
  notification's Undo action restored the panel and the 1221-pixel width.
  The revised Debug instance exited cleanly without a new coredump.
- A screen relocation probe used the same Positioner entry point as the
  editor and moved a right-edge Panel eight times between DP-1 and DP-3.
  The old build published a rectangle with a negative width on each move
  from DP-1 to DP-3. The fixed build waits for geometry located on the
  Positioner's selected output before using it to compute either work-area
  shape. All eight moves finished without invalid rectangles. Both build
  variants exited cleanly and the fixed build passed both 68-test suites.
- The containment now follows the View's edit-state notification instead
  of polling the plasmoid wrapper and overwriting its binding on exit.
  A live editor probe opened and closed a vertical Justify Panel three
  times through the normal actions. After bindings settled, the two
  handles were present on every entry and absent on every exit. The
  Debug instance exited cleanly without a new coredump.
- A live Wayland editor probe drove a widget from the start group to
  the end group through the production placement and drop methods.
  The saved order and both boundaries matched the resulting groups.
  The probe then staged a move back through the edit-mode MouseArea
  state and closed the real editor. The widget returned to its last
  committed group, drag state and opacity reset, and the saved order
  and boundaries were unchanged. The probe did not synthesize pointer
  events. Both 68-test Debug suites and the QML syntax gate passed.
  The containment-layout autotest now covers the same save and rollback
  sequence, including the on-disk-format applet order and both boundaries.
- The upgrade probe loaded unmarked Classic and Modern Dock fixtures
  whose alignment, themed background, thickness and zoom satisfied the
  Panel predicate. Both retained Dock type. A third view with the same
  predicate inputs and explicit participation resolved to Panel.
- A live editor probe invoked the same preset handlers as the Behavior
  buttons on a view containing Latte Tasks. Dock to Panel set zoom 0 and
  size 100, disabled automatic sizing and disabled all three high-thickness
  task animations. Returning to Dock restored zoom 16, size 5, automatic
  sizing, and the three animations. A second switch to Panel repeated
  the result and the view kept its original applet ID throughout.
- A live predicate probe confirmed both the Justify and equal-length Panel
  paths. Nonzero zoom, unequal lengths under Center, a thin background,
  a custom radius, and a forced internal gap with a configured edge gap
  each resolved to Dock. An external edge gap retained Panel type. After
  the final manual settings were saved, an uninstrumented restart kept
  Dock type, zoom 12, background size 87, and the original applet order.
- One later switch back to the mixed layout produced a SIGSEGV in the Qt
  6.11.3 QML garbage collector. The stack identifies the collection path but
  does not identify what triggered the invalid reference. Twelve subsequent
  layout switches with the regular Debug environment did not reproduce it,
  and that run quit cleanly. The aggressive Qt GC diagnostic did not reach
  a responsive startup and could not exercise layout switching. The regular
  Debug instance was restored without that environment override.

## Acceptance closeout

The user confirmed that the remaining manual retest passed after the
automated template creation, export, and reimport checks. The manual retest
covered the editor interactions that the probes did not synthesize,
including the export dialog and pointer-driven edit interactions. The
coredump list was unchanged after this retest and the user Debug instance
was still running the mixed layout.

The Panel implementation and feature acceptance are complete. The remaining
items are the branch's full CI result and the unreproduced QML garbage
collection crash recorded above. The QML syntax job passed in CI run
47150640267 and again for the branch at `118b6f497` (run 47246502091).
The full CI matrix for the latter was still running at closeout. The
historical deviations and the distinction between manual and automated
checks are recorded in the audit and verification evidence above.
