# Architecture contracts

- **Ownership** — `Corona` coordinates services, `View` composes per-view behavior,
  and QML owns presentation. Layout coordination and containment item arrangement
  have separate owners. Give shared state one authority; define ownership,
  invalidation, cancellation and teardown. Trace persisted settings, QML names,
  IPC and install paths before changing them.

- **Dock Style presets (`dockStyle`)** — `Classic` (`0`, default), `Modern` (`1`)
  and `Custom` (`2`) are stored as KConfig Enum ints. Preset values come solely
  from `[DockPresets]` in `Default Dock.view.latte` and `dockpresetdefaults.h`
  (`stylePresetTable` → `PrimaryConfigView::dockStylePresetTable`, sharing
  `restoreDockAppearanceAndBehavior`). Editor QML only iterates `values`,
  `compareKeys` and `trackKeys` (`apply` writes `values`; mismatch on
  `trackKeys`/`compareKeys` switches `dockStyle` to `Custom` after debounce, never
  overwriting an explicit `Custom` label). Selecting `Custom` keeps current values.
  - `-1` option values are legacy "inherit preset" fallbacks resolved by one C++
    helper (`resolveStyleOption`/`isModernStyleLabel`, exposed as `View::presetOptionEnabled`).
    Explicit `0`/`1` option values always win over `dockStyle`, and `Indicator::isModernDockStyle`
    resolves `compactIndicators` the same way (live `notify`, not `CONSTANT`).
  - Classic mirrors the v1.1.15 slim non-floating profile (`panelSize=6`,
    `screenEdgeMargin=-1` for Dock; `panelSize=100` for Panel so thickness
    predicates hold). Modern sets its five switch options to `1`, `panelSize=100`
    and `zoomLevel=17` in the template (that file is the single source). Default
    Modern capsule padding is `max(8, round(0.26*iconSize))`
    and corner radius `max(10, round(0.34*thickness))` when `backgroundRadius` is `-1`,
    shared by plain and glass-material backgrounds. `panelShadows` is explicit in
    both preset groups (`true` Classic, `false` Modern); its Appearance button binds
    `checked` directly to `plasmoid.configuration.panelShadows`.

- **Glass material (`glassMaterial`)** — `Appearance → Background → Glass material`
  is a single select shared by Classic/Modern and Dock/Panel: `-1` disabled
  (default), `0` Liquid Glass (macOS 27 refraction lens), `1` Frosted Glass (macOS 15
  heavy acrylic). Presets never change it silently.
  - Activation: `Effects` requests it (`liquidGlassRequested`) for a visible,
    composited, non-solid/non-transparent background regardless of `dockStyle` or
    `backgroundRadiusEnabled`. It syncs `viewId`, background rect, corner radius,
    per-corner enabled flags and glass mode to `org.kde.LatteDock.LiquidGlass` when
    the optional bundled `latteliquidglass` KWin plugin (`EnabledByDefault=false`)
    is loaded, accepting regions down to `8x8` (matching plugin minimum).
  - Corners: one `glassCornerRadius` plus the four `enabledBorders` flags is shared
    by QML overlay (`exactGeometry: true`), shader `uCornerRadii` and native blur
    mask so corners never mismatch. Attached corners stay square in glass; detached
    corners use radius. View matching uses the `#view#<id>` caption prefix, not
    window size, so same-sized views never share a region. The plugin renders below
    the surface only when `protocolVersion()` matches, clipped to KWin damage rects
    with UV clamping (`uValidUvMin`/`uValidUvMax`) and cached offscreen background.
  - Shadows: Classic glass uses the theme SVG shadow (`shadowsSvgItem`); Modern glass
    and explicit user shadow sizes use `Kirigami.ShadowedRectangle` respecting
    `panelShadows`, user `backgroundShadowSize` and visibility. `margin.tailThickness`
    and `maxTailThickness` include Modern thickness padding so head/tail margins stay
    symmetric. While glass is active, hover/highlight/shadow `MultiEffect` overlays
    are bypassed so parabolic wave scaling keeps crisp native icon colors.
  - Fallback: plugin absent/incompatible falls back to native window blur — Liquid
    Glass uses default glass opacity (`0.5` dark / `0.58` light, or user
    `panelTransparency`, sent as `tintOpacity` with `<0` for default); Frosted Glass
    uses native blur plus the same QML acrylic and hairline border. Forced solid or
    transparent background disables the plugin path.

- **Blueprint editor** — external widget drag-to-reorder works in normal mode
  via the thresholded passive `DragHandler` (clicks and hover stay with the
  widget; `editModeDragArea` stays disabled outside Edit mode) and in Edit
  mode without requiring the pencil (the Tasks plasmoid keeps internal task
  sorting). Normal-mode sorting uses external widgets as candidates and the
  Tasks/Latte plasmoid boundary as drop reference. Leaving Edit mode cancels
  pending edit-mode reorder. The pencil gates widget action popups and Dock/Panel
  boundary handles. Layout previews drag changes and saves on drop. Widget
  Explorer insertion and task sorting stay separate. Ruler arrows and wheel
  input share one bounded length operation. Mode-specific left-click, right-click
  and drag routing between launcher icons, external widgets, separators and the
  Tasks plasmoid is verified at compositor pointer level by
  `scripts/test-input-routing-simulation.py` (`input-matrix` scenario; QTest alone
  is not sufficient evidence for Wayland input routing).

- **Dock input mask** — `VisibilityManager.updateInputGeometry` guards on
  `metrics.mask` (never `metrics.margins`), computes the floating-gap input
  thickness and `subtractedScreenEdge` from `metrics.mask.screenEdge`, and
  replaces any non-positive input geometry with `Qt.rect(-1, -1, 1, 1)`;
  `Effects::setInputMask` likewise maps an empty/invalid `QRect` to
  `QRect(-1, -1, 1, 1)` before `QWindow::setMask` so an empty `QRegion` never
  clears the mask and exposes full window thickness to input. On Wayland the
  non-input thickness band and the floating-gap screen-edge margin must pass
  clicks to windows stacked below the dock while icon centers stay captured
  (`input-mask-always-visible` and `input-mask-floating-gap` scenarios of
  `scripts/test-input-routing-simulation.py`; parsers, popup classifiers and
  guards covered by `inputroutingsimulationtest`).

- **Separator order and insertion timing** — `bestOrderForApplet` prefers a
  non-empty layout order containing the target applet, then the saved order
  containing it, then layout order, then saved order. `sanitizeSeparatorOrder`
  drops leading/trailing/consecutive separators (native and legacy separator
  ids) and stale ids absent from both applet data and containment applets, but
  keeps existing applets whose plugin name is temporarily unresolved. Adding a
  boundary separator registers `expectAppletInsertionAt(targetIndex)` and
  `expectSkipSpacerReorderOnce()` before `createApplet`, drops an unconsumed
  expectation with `expectAppletInsertionAt(-1)` afterwards, deduplicates via
  `insertedSeparatorOrder` and applies `setAppletsOrder` once per operation
  (never a multi-timer re-apply chain). Boundary removal uses
  `adjacentSeparatorForRemoval` (first non-splitter neighbor only, never
  jumping over another content item). `m_cleaningSeparatorApplets` is armed
  before applying order/removing applets and reset on completion; cleanup
  early-returns while set and only re-applies changed orders. Covered by
  `viewpartunittest` (pure production helpers) and `sourcecontracttest`
  (`separatorOrderSingleApplyAndCleanupGuardContract`).

- **Systray removal undo, insertion index and wheel routing** —
  `LayoutManager::hideAppletItem` (called when Remove is triggered, before Plasma
  finishes sub-containment cleanup) remembers the removal index and hides the
  item **without** destroying or removing it so layout space is reclaimed and
  Plasma Undo can restore it; `showAppletItem` makes it visible again, calls
  `restoreAppletOrderForApplet` and saves. Both skip internal view splitters and
  return safely on null/unresolved ids or missing layouts. Context-menu Remove
  never destroys the applet container prematurely (`sourcecontracttest`
  `systrayAndWheelBehaviorContracts`, `containmentlayoutunittest` hide/show
  undo tests). `LayoutManager::defaultInsertionIndex` delegates to pure
  `defaultInsertionIndexForOrder` (index of first boundary id in `order`, else
  `order.count()`); `widgetInsertionIndex` protects separator adjacency to
  widget boundaries for both automatic and explicit positive insertion indices
  (`viewpartunittest`). Containment wheel over external applets sets
  `wheel.accepted = false` and returns, but **never** bypasses
  `org.kde.latte.plasmoid` (tasks keep containment wheel actions); viewport
  scrolling and `wheelIsBlocked` throttling take precedence as coded;
  `ScrollToggleMinimized` is handled in both wheel directions with Ctrl
  override (`qmlsmoketest` `containmentWheelRoutesExternalVersusTasks` runs the
  production `onWheel` block). Systray items block side colorization
  (`appletBlocksColorizing` includes `isSystray`) and skip view expansion
  toggling on `onWheelScrolled` so internal volume/brightness wheel handlers
  work.

- **Preview capture fallback and task drag `grabToImage`** — `Preview.qml`
  bounds capture readiness with `captureReadyTimer` (2500 ms): a first stall
  sets `captureRetrying` and drops `captureLoaderActive` (which flips
  `Loader.active` and restarts the `running` timer binding when restored), the
  100 ms `captureRetryTimer` restores `captureLoaderActive`, and a second stall
  sets `captureExhausted` (stopping `captureReadyTimer.running`). On exhaustion
  the Loading label hides and the icon fallback shows; minimized windows show
  the icon fallback immediately and never the Loading label; a late frame
  (`captureReady`) still hides the icon; changing `uuid` resets
  `captureExhausted`, `captureRetrying` and `captureLoaderActive`. Task drag
  `onIsDraggedChanged` calls `grabToImage` with the **callback-only overload**
  (never `grabToImage(Qt.size(...))` targetSize per `8def158e7` revert) and
  guards its async callback on both `taskItem.isDragged` and matching
  `dragRequestToken`, so callbacks after release or from older drags cannot
  activate a new drag. Release resets `dragRequestToken`, `Drag.active`,
  `imageSource` and `pressX`/`pressY`. Covered by `qmlsmoketest` behavioral
  state-machine tests and `sourcecontracttest`
  `taskDragGrabToImageAndPreviewFallbackContracts`.

- **Blue edit canvas (`CanvasConfigView`)** — must use non-panel plasma surface
  (`SubConfigView` `panelSurface=false`, `Role::ToolTip`, keep-above,
  `setPanelTakesFocus(false)`): `Role::Panel` lets KWin stack/move it away from
  `positioner.canvasGeometry()`. Because KWin may still move it internally,
  canvas reasserts geometry with two distinct `setPosition` commits on a timer
  (bounded, visibility-guarded). QML inputs inside `SettingsOverlay` must be
  qualified via `canvasRootReference` (avoid names colliding with overlay aliases).
  Vertical `HeaderSettings` centers at `crossCenter` and exposes
  `topOccupied`/`bottomOccupied` for non-overlapping `BlueprintLengthControls`.

- **Wayland popups** — position Plasma popups through `PlasmaQuick::Dialog::adjustGeometry()`
  ([adapter](../declarativeimports/core/dialog.cpp)); compositors can ignore raw `QWindow::setPosition()`.

- **Mouse-following edge helpers** — `VisibilityManager` owns them for multi-screen
  bottom docks in Always Visible or Auto Hide. `Positioner` recomputes on target
  output immediately and on screen changes; temporary output never replaces
  configured screen, and disabling restores configured screen. Primary Dock editor
  keeps `keepAbove` after KWin registers its window.

- **Containment lifetime** — libplasma can cache a containment graphic item so its
  `Interfaces` outlives `View`. `GenericLayout::addView()` calls `View::syncContainmentInterfaces()`
  after `setContainment()`; `View::~View()` clears `_latte_view_object` pointers to itself.

- **KWin window position (#68)** — on Wayland `QWindow::position()` misses
  positions KWin applies internally (lock screen, display power cycles), and KWin
  ignores a `PlasmaShellSurface` position equal to its last commit. `Positioner`
  must therefore:
  - Track the window's `PlasmaWindow` via `plasmaWindowForTitle`, which matches
    either `title == titlePrefix` or `title.startsWith(titlePrefix + ' ')` so
    `#view#1` never binds to `#view#12`. Reconnect in `updateWaylandId`, connect
    `geometryChanged` to `checkCompositorWindowPosition`, and on `destroyed`
    clear `m_compositorWindow` and schedule verification.
  - Correct only through `canCorrectWindowPosition` (pure predicate
    `canCorrectCompositorWindowPosition`): never during delete, startup, layout
    unload, slide animation (`slideOffset != 0`) or relocation animation/showing
    (member and method flags), only while visible on its follow screen, and only
    when the target rect intersects the screen. Compare `PlasmaWindow` top-left
    within +/-1 px (`compositorPositionMatchesTarget`), ignore size-only changes
    and unusable geometry (`isUsableCompositorGeometry`), and debounce through
    `m_positionCorrectionTimer` while skipping `m_positionNudgeInProgress`.
  - Nudge in two distinct commits: step one `positionNudgeStepOne` (`target +
    (1, 0)`) plus `m_view->update()`, step two `positionNudgeStepTwo` (`target`)
    on single-shot `frameSwapped` **or** the `m_positionStepTimer` fallback
    (an occluded window must still finish step two), resetting
    `m_positionNudgeInProgress` and scheduling `m_positionVerifyTimer` outside
    `m_inDelete`. Cap bursts at `MaxPositionCorrectionAttempts` (5) with a verify
    timer backoff.
  - Always commit `updatePosition` (`m_targetPosition`, `setPosition` and
    unconditional `m_view->update()`, never gated on `positionChanged` or
    `QWindow::position()`). Verify after `onStartupFinished`, non-startup
    `immediateSyncGeometry` (resetting attempts) and leaving relocation
    animation. Destructor stops all three position timers and disconnects
    `m_frameSwappedConnection`.
  - Covered by `positionergeometrytest`, `sourcecontracttest`
    (`positionerReassertsCompositorWindowPosition`,
    `positionerCompositorTrackingAndCommitLifecycle`) and the nested-KWin
    simulation `scripts/test-lock-position-simulation.py` (`lockpositionsimulationtest`
    covers its parsers and safety guards.

- **Task model reset delegate recreation (#45)** — `tasksModel` recreates all
  delegates on `modelReset` (bypassing `ListView` removal signals and animations).
  `tasksModel.onModelAboutToBeReset` calls
  `tasksExtendedManager.beginTaskModelReset(icList.contentItem.children)`, which
  snapshots keys of currently visible, non-removing rows (`w:<WinId>` for
  windows/startups, `l:<launcherUrl>` for pure launchers), clears
  `waitingLaunchers` via `clearWaitingLaunchers()` (emitting
  `waitingLauncherRemoved` per entry so already-hidden delegates become visible
  again, also used by the 30 s GC timer), and clears the snapshot on a 0 ms
  `Timer`. A recreated `TaskItem` matching the snapshot sets settled geometry via
  `ShowWindowAnimation.applySettledTaskState` instead of running entrance or
  row-replacement animations; non-matching delegates (new windows, hidden rows,
  later ordinary inserts) keep their normal behavior. Covered by `qmlsmoketest`
  (`tasksModelResetSurvivorSnapshotCoversSurvivorsOnly`,
  `showWindowAnimationSettledStateAppliesWithoutAnimation`).
