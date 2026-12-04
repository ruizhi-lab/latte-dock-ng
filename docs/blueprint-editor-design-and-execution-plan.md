# Restore the blueprint editor in Latte Dock NG

This document specifies a Qt 6 and Plasma 6 implementation of the original
Latte Dock blueprint editor. A user should be able to open a Dock or Panel
editor, see the blueprint, toggle the pencil mode, rearrange widgets, invoke
widget actions from a hover popup, and use the original wheel shortcuts where
the target supports them. The implementation must work through the existing
NG editor and keep the saved layout compatible with existing installations.

## Reference behavior

Compare the repository's historical reference `ad49373cf` with the NG baseline
`f3741a58f` and with the current checkout. Read
[the Panel restoration audit](panel-mode-design-and-execution-plan.md#implementation-audit)
before making changes.

| Historical source | Behavior to carry forward |
| --- | --- |
| `ad49373cf` · `shell/package/contents/configuration/CanvasConfiguration.qml` | The editor tiles the layout background, with `blueprint.jpg` as the fallback, and makes it opaque in widget configuration mode. Outside that mode, wheel input on the background adjusts editor opacity in 0.1 increments. The saved default is 0.2. |
| `ad49373cf` · `shell/package/contents/configuration/canvas/HeaderSettings.qml` | The pencil action toggles “Rearrange and configure your widgets” from the editor. The workflow applies to both Docks and Panels. |
| `ad49373cf` · `containment/package/contents/ui/editmode/ConfigOverlay.qml` | Hover identifies the widget, shows a move affordance and displays a popup with the widget name and available actions. The source includes dragging, Justify splitters and wheel length calls for Latte-style items. Widget configuration, removal, coloring and zoom lock use the underlying applet or layout manager. |
| `ad49373cf` · `shell/package/contents/configuration/canvas/maxlength/Ruler.qml` and `RulerMouseArea.qml` | The ruler shows the length and accepts wheel steps of six percentage points, with a 30–100% wheel range. Equal minimum and maximum lengths move together. Offsets are brought back within the relevant alignment bounds. |
| `984319fb1`, `54a652e1c` and `ad8525c8d` | These NG commits record separate changes to the grid, the earlier edit overlay and the later pencil entry point. The tooltip-only NG revision had races and incomplete drag behavior. Use these diffs to identify regressions and compatibility constraints. |

The historical source invokes `increaseLength()` and `decreaseLength()`, but
that establishes the intended interaction only. Current NG ships a fixed-length
Latte Separator and has no in-tree Latte Spacer package. The Plasma margins
separator in Default Panel is a separate plugin. Treat working resize support
as a capability to verify on a real item before claiming compatibility.

## User interaction

| Target | In the regular editor | With the pencil active |
| --- | --- | --- |
| Blueprint background | Tile the shipped blueprint at its native logical scale. Show a compact canvas-opacity control that accepts the wheel in 10-percentage-point steps. | Show the same tile at full opacity. Restore the regular editor's opacity on exit. |
| Pencil | Put the toggle at the center of the blueprint ruler and give it the accessible name “Rearrange and configure your widgets”. | Show its checked state. Clicking again leaves pencil mode. Keep the regular editor open. |
| Widgets | Keep right-click actions and widget explorer drops available. | Drag an existing widget to reorder it. Highlight the hovered widget and show the move affordance and popup. Hide hover UI during a drag or another popup. |
| Justify boundaries | Show widgets in their configured groups. | Show both boundary handles and their hover labels. Preview while dragging and save on release. |
| Length ruler | Draw the configured maximum span with arrows at both ends and the percentage at the center. Accept the wheel across the ruler. | Use the same controls on Dock and Panel. Rotate the ruler on vertical edges. |
| Resizable widget | Preserve current behavior. | Offer wheel length adjustment only for a verified compatible widget under the pointer. Show the shortcut in its popup only when available. |

Use the committed [blueprint tile](../shell/package/contents/images/canvas/blueprint.jpg),
which is byte-identical to the historical tile. Keep the grid uniform along the
screen edge and clipped to the existing editor canvas. It gives a visual
reference while items continue to use the existing one-dimensional layout and
insertion rules. Use theme colors for readable ruler text, focus indications and
the popup. Leave the current dock background opacity control in Appearance.

NG will expose canvas opacity on an explicit wheel target. The original
full-background wheel target would require a much larger input surface on
Wayland. An opacity setting can reuse the historical configuration key if its
schema, range and saved-value behavior are verified. Use a 0–1 range, preserve
valid existing values, default missing values to 0.2 and clamp before applying a
wheel increment. The forced opaque pencil state is temporary and never writes
that setting.

## Ownership and input

| State or interaction | Owner |
| --- | --- |
| Pencil active and bound containment | The active settings session in `PrimaryConfigView`, with one lifetime-bound state exposed to that View and its editor. |
| Canvas and ruler geometry | `Positioner::canvasGeometry` and the View's resolved bounds. QML maps both into the relevant local coordinate space. |
| Hovered widget, action popup and hover timers | The edited containment's QML. Track the live wrapper and applet identity. Clear pending callbacks on target or session changes. |
| Widget order, Justify boundaries and per-widget options | The existing containment layout manager, through the current drag, boundary and applet action paths. |
| Length, offset and canvas opacity settings | The edited containment configuration. Both ruler input and Appearance use the same length normalization and write path. |

[CanvasConfigView](../app/view/settings/canvasconfigview.cpp) applies a Wayland
input region for the ruler and pencil. The rest of the canvas passes events to
the window underneath it. The QML ruler publishes its rectangle in canvas
coordinates and rotates with the screen edge. Keep widget hit testing and
Justify handles in the edited containment. For floating widget action popups,
use `visualParent` and `PlasmaQuick::Dialog::adjustGeometry()` through the
[dialog adapter](../declarativeimports/core/dialog.cpp).

The normal editor continues to own the containment's configuring state. Pencil
mode is session-only and clears on toggle off, editor close, edited view
replacement, immutability changes and view destruction. Edge, output or scale
changes clear transient hover and in-flight gestures before geometry updates.
When the existing settings session survives, the pencil can remain active on
that same View. Ensure callbacks capture the current session and applet
identity, and bail out if either has changed. Keep ownership and registration
consistent with the [architecture overview](architecture-overview.md#lifecycle-and-authoritative-state).

### Hover and actions

- Resolve applets across the existing start, center and end groups. Ignore
  placeholders, scheduled removals and internal edge spacers. Treat a Justify
  handle as a label and boundary control. A nested applet such as a tray item
  must never be accidentally managed as a top-level widget.
- Use a passive highlight and the current drag affordance. Keep left drag,
  right click, widget explorer drops, and Latte Tasks internal reorder on their
  existing paths. Close the hover popup before a drag takes the grab. Restore
  hover tracking after the current operation ends and a valid target is found.
- Build popup content from the current target before showing it. Show the
  widget name, then the available Configure, Remove, Use Icon Theme Colors
  and Lock Widget Zoom actions. Read their current labels, checked state,
  eligibility and execution from the same owner as the context menu. Start in
  [ContextMenuLayerQuickItem](../app/declarativeimports/contextmenulayerquickitem.cpp).
  Extract only the action logic needed by both callers and preserve existing
  menu behavior, including Plasma-provided actions and removal confirmation.
- Keep the popup open while the pointer is on the widget or in the popup.
  Use one bounded grace timer to cross the gap. Cancel pending show/hide
  work when targets change and revalidate the target on activation. Close the
  popup for menu or configuration dialog opening, removal, drag, or session
  teardown. Use Escape to dismiss the active popup first and exit pencil mode
  on a subsequent Escape when the relevant editor surface has focus.

### Wheel behavior

1. Ruler input changes maximum length by six percentage points per logical
   step. Equal limits move together. With unequal limits, maximum length
   cannot cross the minimum. Use the historical 30–100% shortcut range for
   values already in that range. If an NG layout starts below 30%, use the
   current Appearance lower bound for that wheel gesture so the first step
   moves at most six points in the requested direction. Keep the full NG range in
   Appearance. Compute and validate the new maximum, minimum and offset
   before writing. Clamp offsets for Center, Justify, and start/end
   alignments using the current Appearance rules, and ensure any intermediate
   configuration notifications leave valid bounds.
2. A verified resizable widget receives a single bounded length step in pencil
   mode. Prefer its supported length API and existing persisted configuration.
   Inspect real plugin contracts before wiring any action. A fixed Separator,
   the Plasma margins separator, an expanding spacer, and an item without a
   supported method have no resize shortcut unless the installed plugin exposes
   a supported fixed-length operation. Keep their normal configuration actions.
   If no compatible widget can be installed and exercised, record the original
   widget-resize path as unverified or unavailable, with the plugin and version
   needed to close it.
3. The canvas-opacity control changes only canvas opacity in regular editing.
   Pointer targets must be mutually exclusive. Handle vertical mouse wheel
   deltas and accumulate high-resolution touchpad input without large jumps or
   repeating writes for identical values. Reset accumulation when the target
   or session changes, ignore horizontal-only gestures, and verify that one
   gesture cannot affect both a widget and a ruler. Preserve NG's existing
   routing for other wheel events, including the current external-widget
   edit guard and Latte Tasks behavior.

## Implementation sequence

Each milestone should produce a reviewable diff and record the result of its
acceptance checks. Use an isolated layout for runtime work.

1. **Reproduce and trace.** Read `AGENTS.md`, both local skills, the architecture
   overview and the testing guide. Inspect the pinned reference and removal
   diffs. Run the baseline editor on Plasma Wayland with a Dock and a Justify
   Panel. Trace the settings session, canvas stacking, pointer grabs, ruler
   geometry, configuration writes and existing applet actions. Capture the
   behavior to preserve. Check available spacer plugins and their installed
   contracts.
2. **Restore the canvas and toggle.** Reuse the packaged tile with
   [CanvasConfiguration.qml](../shell/package/contents/configuration/CanvasConfiguration.qml).
   Introduce the session flag and its teardown behavior in the current
   settings lifecycle. Connect the interactive toggle and opacity control.
   Verify that the canvas renders in both orientations and that the edited
   applets, context menu and second view remain reachable before adding any
   new pointer target.
3. **Restore hover and editing affordances.** Extend the containment's hover
   and applet action paths. Read
   [main.qml](../containment/package/contents/ui/main.qml) and
   [AppletItem.qml](../containment/package/contents/ui/applet/AppletItem.qml)
   around the edit guard, sort handlers, cancellation and Justify handles.
   Verify popup timing and anchoring on a live Wayland session before adding
   all actions. Connect actions to existing authority and verify drag,
   confirmation and cancellation.
4. **Restore wheel shortcuts.** Trace the length and offset writes in
   [AppearanceConfig.qml](../shell/package/contents/configuration/pages/AppearanceConfig.qml).
   Derive a small shared operation from those rules. Preserve the existing
   Appearance behavior and avoid writes caused by settings-window rebinding.
   Prove the ruler's narrow target on Plasma before wiring session-wide
   support. Reuse the ruler geometry from
   [SettingsOverlay.qml](../shell/package/contents/configuration/canvas/SettingsOverlay.qml).
   Add widget wheel handling only against demonstrated capabilities. Verify
   range boundaries, touchpad accumulation and reload.
5. **Complete integration and documentation.** Update the English handbook
   and affected translations for the pencil action, wheel targets, and
   limitations. Follow the [help workflow](help/README.md). Run the full
   verification matrix, and update the Panel audit with a link and the actual
   behavior shipped. Report any historical interaction that is unavailable,
   with the reproduction and what remains necessary to verify it.

## Acceptance matrix

| Scenario | Evidence required |
| --- | --- |
| Editor render | Horizontal and vertical Dock and Panel show the blueprint, a readable ruler where applicable, and visible focus. Check top, bottom, left and right edges, dark/light themes, secondary screen and mixed scaling. Show the grid opacity before, during and after pencil mode. |
| Pointer isolation | Left drag, right-click menu, direct widget configuration and widget explorer drops still work. The ruler target does not take input over widgets or handles. Another dock, a native Plasma panel and desktop content outside the ruler retain input. |
| Hover and action lifetime | Rapidly move between adjacent widgets, travel from widget to popup, open a menu, then switch or delete the view with a popup pending. Labels, checked states and configuration actions target the current widget. Verify confirmation and cancellation when removing a widget. |
| Arrangement | Drag across each Justify boundary, including empty groups, and move each boundary independently. Test normal Dock reorder and Latte Tasks reorder separately. Cancel a drag or close the editor mid-gesture. Reopen and restart to verify one committed order, preserved boundaries and no residual drag state. |
| Ruler | Exercise equal and unequal limits, lower and upper bounds, an existing panel shorter than 30%, signed offsets, reversed horizontal layout and adjacent panel geometry. Compare stored values and visible Appearance controls. Check both mouse and touchpad. |
| Widget wheel | If available, test a compatible fixed-length widget in both orientations and confirm persistence after restart. Confirm unsupported items receive no length action and that scrolling does not change the ruler or opacity. |
| Session cleanup | Switch directly between a Dock and Panel, leave pencil mode, close/reopen the editor, change output or edge while editing, and quit cleanly. Reopen in normal editing. Check logs for new QML errors and compare coredumps. |

Use [the development testing guide](development-testing-guide.md#required-verification)
for GCC and Clang Debug builds, each with `-j8`, followed by the full CTest
suites. Require zero compiler warnings and errors. Run the QML syntax gate and
build-aware deep lint with the reviewed toolchain fingerprint. Verify new QML,
asset packaging and installed paths using the Debug installation. Run
`handbookdocumenttest` and use the
[Plasma runtime retest workflow](development-testing-guide.md#runtime-retest-workflow).
Extend existing behavioral tests for wheel normalization, stale target
rejection and drag cancellation where current tests do not cover those
regressions. Use the existing containment and QML smoke tests where they can
exercise production code. Reserve compositor routing and pointer-driven
interaction claims for a real graphical session. Follow the repository rule
for two consecutive failed fixes on the same issue.

## Handoff prompt

> Implement the blueprint editor using this document as the acceptance
> contract. Start from the existing NG editor on the current checkout and
> work through milestones 1–5 in order. Preserve the current Dock/Panel
> presets, settings and applet arrangement paths. Use the pinned original
> revision for behavior and document any supported-platform adaptation.
> Confirm pointer routing on Plasma Wayland before treating the ruler and
> hover popup as complete. Report tested scenarios, diagnostics and any
> unavailable widget resize capability with the affected plugin and version.
> Deliver implementation, verification and the required handbook updates.
> Follow the repository's Git authorization rules.

## Initial implementation and verification

The editor toolbar contains the pencil and canvas-opacity controls. The canvas
leaves the edited view visible through the grid even after Wayland restacks its
windows. Pencil hover highlights the widget and opens a popup with its name
and a Widget Actions button. That button opens the existing widget menu, with
its Configure, Remove, color and zoom actions when available. A compact Length
popup next to the view handles wheel input and provides increase/decrease
buttons. The original visual span remains available in the Panel canvas.

On Plasma Wayland, an isolated preview exercised the production edit paths
with a three-widget layout on a mixed-scale dual-monitor setup. The saved Dock
order changed from `2;3;4` to `3;4;2`. Switching to Panel enabled Justify, and
moving the first boundary persisted a splitter position of `2`. A fixed-length
Panel moved from 100% to 94% with both saved length limits equal. The hover
popup resolved the Latte Tasks name, and its action opened the widget menu.
The preview reached the normal teardown markers. This probe invoked the edit
operations in the live application and did not inject physical input events.
A real resizable Latte Spacer was unavailable in the test installation.


## Follow-up verification

The user confirmed the manual retest passed on Debug build `5aff2bcd9`.
The implementation then placed the available Configure, Remove, icon color
and zoom actions directly in the widget hover popup. The context menu and
popup use the same actions and eligibility checks. Hovering a Justify handle
shows its name and pressing it dismisses the popup before dragging. Screen
and edge changes clear the previous hover target. The compact ruler now
accepts wheel input in the regular editor and pencil mode and shares offset
bounds with Appearance.

The live isolated probe confirmed the direct Zoom Lock action changed and
restored its recorded value. Leaving pencil mode made the former widget's
actions unavailable. The production length operation preserved equal minimum
and maximum values when reducing a fixed panel from 100% to 94%. The QML
smoke suite exercises fractional, edge-aligned and full-length offset bounds.
A plug-in must provide the supported length methods for the widget wheel
operation. The bundled fixed Separator has no such action.

A second live probe invoked the QML hover button itself and confirmed that it
changed the selected widget's Zoom Lock state after dismissing the popup.
The ruler was visible in both edit modes. GCC and Clang Debug passed all
68 tests each, including the handbook document test. The QML syntax gate
passed. Build-aware lint generated reports, but the local tool fingerprint
differed from the reviewed KDE Neon baseline.

A visual follow-up verified the blueprint through translucent Dock and Panel
backgrounds on Plasma Wayland. The canvas and the edited view now draw
complementary parts of the same tile in screen coordinates. Screenshots of
both view types showed a continuous grid with widgets and Justify handles
visible on top.

The final ruler is drawn at the blueprint's inward edge with two end arrows,
a centered maximum-length readout and the pencil beneath it. The wheel
resizes the full ruler span in six-percentage-point steps. Only the ruler's
rectangle accepts input on the canvas. The smoke test sends Qt wheel and
mouse events to the production control and checks partial wheel increments,
both arrows, the pencil, fixed and variable bounds, and the centered offset.
Isolated Plasma Wayland screenshots verified the horizontal Panel and the
right-edge Dock with a rotated ruler.

## Latte Spacer closeout

The user reported no drag issues in the manual retest of the ruler build.
The Plasma 6 port of [Latte Spacer](https://github.com/psifidotos/applet-latte-spacer)
uses the original `org.kde.latte.spacer` ID, General group, and length keys so
saved layouts can resolve the widget directly. It supports pixels, percentage,
expanding space and icon size. The pixel and percentage modes retain the
original wheel increments of 10 pixels and 20 percentage points. Expanding
and icon-size modes derive their size from the layout and ignore wheel resizing.

An isolated vertical Dock imported saved pixel and percentage settings of 48
and 150. The production wheel path changed them to 58 and 170 and left the other
two modes unchanged. The changes were written under the original settings keys.
The containment smoke test also sends Qt wheel events and checks that only a
supported target under the pointer is resized in pencil mode.

The fixture was then restarted as a horizontal Panel. It restored a pixel
length of 58 and a percentage of 170, and the expanding spacer filled the
available remainder. A screenshot confirmed the spacer outlines, widgets,
and blueprint ruler were visible together.

The KDE Neon GCC Release and Clang Release Qt 6.12 reports matched. The
[baseline review](qmllint-backlog-plan.md#blueprint-ruler-and-spacer-review)
records the updated inventory and diagnostic delta.

A follow-up replayed the same zoom wave in an isolated copy of the user's Dock.
Before the fix, the fixed spacer changed from 58 to 14.5 logical pixels during
zoom. With the fix, it stayed at 58 while the neighboring widget received the
first scale in the wave. The QML smoke test also verifies that the spacer
stays out of hover ownership and relays that scale without consuming it.

The original pencil gate now applies to the applet reorder handlers and
Justify handles. Leaving pencil mode restores the last committed widget order
when a sort preview is active. The pointer regression test covers the regular
editor, placing a widget with the pencil active, canceling by turning the
pencil off, and leaving the Tasks widget's own handler in control.
