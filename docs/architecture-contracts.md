# Architecture contracts

Durable invariants. Read only the relevant section; gates:
[Required Verification](development-testing-guide.md#required-verification).

## Core ownership and lifetime

- **Ownership** — `Corona` coordinates services, `View` per-view behavior, QML
  presentation; layout coordination and containment item arrangement have separate
  owners. Shared state has one authority with defined invalidation, cancellation and
  teardown. Trace persisted settings, QML names, IPC and install paths before edits.
- **Containment lifetime** — libplasma can cache a containment item so its
  `Interfaces` outlives `View`. `GenericLayout::addView()` calls
  `View::syncContainmentInterfaces()` after `setContainment()`, and `View::~View()`
  clears `_latte_view_object` pointers to itself.
- **Blue edit canvas (`CanvasConfigView`)** — non-panel surface (`panelSurface=false`,
  `Role::ToolTip`, keep-above, `setPanelTakesFocus(false)`) so KWin cannot move it
  away from `positioner.canvasGeometry()`; reasserts position with two distinct
  commits on a bounded visibility-guarded timer. `SettingsOverlay` inputs use
  `canvasRootReference` qualification to avoid alias collisions. Vertical
  `HeaderSettings` centers at `crossCenter` and exposes `topOccupied`/`bottomOccupied`.

## Style presets and glass surfaces

- **Dock Style (`dockStyle`)** — KConfig Enum ints: `Classic` `0` (default), `Modern`
  `1`, `Custom` `2`. Single source: `[DockPresets]` in `Default Dock.view.latte` and
  `dockpresetdefaults.h` (`stylePresetTable` → `PrimaryConfigView::dockStylePresetTable`,
  sharing `restoreDockAppearanceAndBehavior`). Editor QML iterates only
  `values`/`compareKeys`/`trackKeys`; `apply` writes `values`, mismatches on tracked
  keys switch to `Custom` after debounce (never overwriting an explicit `Custom`),
  and selecting `Custom` keeps values. `-1` option values are legacy inherit-preset
  fallbacks resolved by `resolveStyleOption`/`isModernStyleLabel`
  (`View::presetOptionEnabled`); explicit `0`/`1` win. `Indicator::isModernDockStyle`
  resolves `compactIndicators` the same way with live `notify` (not `CONSTANT`).
  - Classic: `panelSize=6`, `screenEdgeMargin=-1` (Dock), `panelSize=100` (Panel).
    Modern: five switches `1`, `panelSize=100`, `zoomLevel=17`, capsule padding
    `max(8, round(0.26*iconSize))` and radius `max(10, round(0.34*thickness))` when
    `backgroundRadius` is `-1` (plain/glass). `panelShadows` explicit (`true` Classic,
    `false` Modern), bound to `plasmoid.configuration.panelShadows`.
- **Glass material (`glassMaterial`)** — one select for Classic/Modern and Dock/Panel:
  `-1` off (default), `0` Liquid Glass, `1` Frosted Glass; presets never change it.
  `Effects` requests glass (`liquidGlassRequested`) for any visible composited
  non-solid/non-transparent background regardless of `dockStyle` or radius settings,
  syncing view ID, rect, corner data and mode to `org.kde.LatteDock.LiquidGlass` when
  optional `latteliquidglass` KWin plugin (`EnabledByDefault=false`) is loaded (min
  `8x8`). Forced solid/transparent disables it.
  - One `glassCornerRadius` and four `enabledBorders` drive QML overlay
    (`exactGeometry: true`), `uCornerRadii` and blur mask (attached corners square,
    detached rounded). Views match by `#view#<id>` caption prefix, never size. Plugin
    renders below surface only with matching `protocolVersion()`, damage-clipped
    with UV clamping.
  - Shadows: Classic glass SVG shadow (`shadowsSvgItem`); Modern glass and user sizes
    use `Kirigami.ShadowedRectangle` (`panelShadows`, `backgroundShadowSize`). Tail
    margins include Modern padding; active glass bypasses `MultiEffect` overlays.
  - Fallback: native blur — Liquid Glass at `0.5` dark / `0.58` light opacity (or
    `panelTransparency` as `tintOpacity`, `<0` default); Frosted Glass native blur
    plus QML acrylic and hairline border.

## Layout, input and positioning

- **Blueprint editor** — external widget reorder uses thresholded passive
  `DragHandler` in normal mode (`editModeDragArea` off outside Edit; clicks/hover
  stay with widget) and Edit mode without pencil (Tasks keeps task sorting).
  Candidates are external widgets with Tasks/Latte boundary as drop reference;
  leaving Edit cancels pending reorder. Pencil gates widget popups and boundary
  handles. Previews save on drop; explorer insertion stays separate from sorting;
  ruler arrows/wheel share one bounded length
  operation. Wayland routing requires compositor pointer evidence (`input-matrix`
  in [input simulation](compositor-simulations.md#input-routing-and-input-mask-simulation)),
  not QTest alone.
- **Dock input mask** — `VisibilityManager.updateInputGeometry` uses `metrics.mask`
  (never `metrics.margins`) and `metrics.mask.screenEdge`. Non-positive/invalid input
  geometry maps to `Qt.rect(-1, -1, 1, 1)` / `QRect(-1, -1, 1, 1)` (also in
  `Effects::setInputMask` before `QWindow::setMask`) so an empty `QRegion` never
  clears the mask. Non-input band and floating-gap screen-edge margin pass clicks
  below while icon centers stay captured (`input-mask-*` scenarios,
  `inputroutingsimulationtest`).
- **Separator order** — `bestOrderForApplet`: non-empty layout order with target →
  saved order with target → layout order → saved order. `sanitizeSeparatorOrder`
  drops leading/trailing/consecutive separators (native and legacy ids) and ids
  absent from applet data and containment applets, keeping applets with temporarily
  unresolved plugins. Insertion registers expectations before `createApplet`, drops
  unconsumed ones after, and applies `setAppletsOrder` once per operation (no timer
  chains). Removal picks nearest non-splitter neighbor (`adjacentSeparatorForRemoval`).
  Cleanup is non-reentrant (`m_cleaningSeparatorApplets`) and re-applies only changed
  orders (`viewpartunittest`, `sourcecontracttest` separator contract).
- **Systray undo, insertion and wheel** — `LayoutManager::hideAppletItem` hides
  without destroying/removing so Undo restores; `showAppletItem` shows and restores
  order. Both skip splitters and unresolved ids (`containmentlayoutunittest`,
  `sourcecontracttest` systray contract). Default insertion index is first boundary
  id else end; `widgetInsertionIndex` preserves separator adjacency (`viewpartunittest`).
  Wheel on external applets sets `wheel.accepted = false` without bypassing
  `org.kde.latte.plasmoid`; viewport scroll and `wheelIsBlocked` win; `ScrollToggleMinimized`
  handles both directions with Ctrl (`qmlsmoketest` wheel contract). Systray blocks
  side colorization and wheel expansion toggling.
- **Wayland popups and edge helpers** — position popups via
  `PlasmaQuick::Dialog::adjustGeometry()` ([adapter](../declarativeimports/core/dialog.cpp)),
  never raw `setPosition()`. `VisibilityManager` owns edge helpers for multi-screen
  bottom docks (Always Visible / Auto Hide); `Positioner` recomputes on target/screen
  changes, temporary output never replaces configured screen, disabling restores it;
  Primary Dock editor keeps `keepAbove`.
- **KWin window position (Wayland)** — `QWindow::position()` misses compositor-internal
  moves and KWin ignores unchanged `PlasmaShellSurface` positions. `Positioner` matches
  `PlasmaWindow` by exact `titlePrefix` or `titlePrefix + ' '` (`#view#1` never `#view#12`),
  corrects only via `canCorrectWindowPosition` (`canCorrectCompositorWindowPosition`:
  never during delete/startup/unload/slide (`slideOffset != 0`)/relocation/show; visible
  on follow screen with intersecting target), compares top-left within +/-1 px on usable
  geometry, and debounces bursts capped at `MaxPositionCorrectionAttempts` (5) with
  backoff. Nudges commit `target + (1, 0)` then `target` (frame-swap or timer fallback
  for occluded windows). `updatePosition` always calls `setPosition` and `m_view->update()`
  (never gated on `positionChanged`); verifies after startup/sync/relocation and stops
  timers/connections on destruction (`positionergeometrytest`, `sourcecontracttest`,
  [lock simulation](compositor-simulations.md#lock-and-compositor-window-position-simulation)).

## Tasks, previews and window state

- **Preview fallback and task drag `grabToImage`** — `Preview.qml` bounds capture with
  2500 ms `captureReadyTimer`: first stall reloads capture once, second sets
  `captureExhausted` showing icon fallback instead of Loading. Minimized windows show
  icon immediately; late `captureReady` hides icon; `uuid` change resets retry state.
  Task drag uses callback-only `grabToImage` (never `grabToImage(Qt.size(...))`) and
  checks `taskItem.isDragged` and `dragRequestToken` so stale callbacks cannot drag;
  release resets drag state (`qmlsmoketest`, `sourcecontracttest` drag/preview contracts).
- **Task model reset delegates** — `tasksModel` recreates delegates on `modelReset`
  bypassing `ListView` removal signals. `beginTaskModelReset` snapshots visible
  non-removing row keys (`w:<WinId>`, `l:<launcherUrl>`) and clears `waitingLaunchers`
  (emitting `waitingLauncherRemoved` to unhide rows; also on 30 s GC timer), clearing
  snapshot on a 0 ms `Timer`. Only matching `TaskItem`s apply settled state via
  `ShowWindowAnimation.applySettledTaskState` without entrance animation (`qmlsmoketest`
  model-reset and settled-state contracts).
