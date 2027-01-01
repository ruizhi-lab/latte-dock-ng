# Architecture contracts

- `Corona` coordinates services, `View` composes per-view behavior, and QML
  owns presentation. Layout coordination and containment applet arrangement
  have separate owners. Give shared state one authority and define ownership,
  invalidation, cancellation, and teardown. Trace persisted settings, QML
  names, IPC, and install paths before changing them.
- Dock/Panel and Custom/Classic/Modern style presets are independent presets in
  one editor with one configuration per view. Explicit Classic/Modern switches
  write shared preset settings; selecting `Custom` keeps current values and only
  records the label. Preset **values** have a single source: `[DockPresets]` groups
  in `Default Dock.view.latte` (shared with `restoreDockAppearanceAndBehavior`),
  and `DockPreset::stylePresetTable()` (`dockpresetdefaults.h`) packages them with
  per-preset `compareKeys` and `switchKeys` via `PrimaryConfigView::dockStylePresetTable`.
  The style editor only loops over that table (`apply` writes `values`, Custom
  matching iterates `compareKeys`, change tracking uses `trackKeys`) with no
  hard-coded preset numbers or keys in QML. `-1` option fallback resolution has a
  single C++ implementation (`DockPreset::resolveStyleOption` /
  `isModernStyleLabel`) exposed to QML as `Latte::View::presetOptionEnabled` and
  used by `Indicator::isModernDockStyle` (live `NOTIFY isModernDockStyleChanged`
  from the containment `QQmlPropertyMap::valueChanged` signal, not `CONSTANT`).
  `dockStyle` is stored as KConfig Enum int (`0` Classic default, `1` Modern,
  `2` Custom). Classic uses the v1.1.15 non-floating slim profile (`panelSize=6`,
  `screenEdgeMargin=-1` for Dock; `panelSize=100` for Panel type so PanelView
  thickness predicates hold). When preset-controlled `compareKeys` values differ
  from both presets, the editor switches `dockStyle` to `Custom` automatically
  after a short debounce;
  `Custom` (`2`) behaves like Classic as the base for `-1` unset options and
  non-Modern material defaults. Default Modern capsule geometry uses thickness and
  length-end padding `max(8, round(0.26 * iconSize))` (`max(8, round(0.26 * maxIconSize))`
  for max) and corner radius `max(10, round(0.34 * thickness))` when
  `backgroundRadius` is unset, shared by default and glass-material Modern modes.
- Appearance → Background **Glass material** (`glassMaterial`) is a single-select
  material shared by Modern and Classic styles and by Dock and Panel modes,
  disabled (`-1`) by default so each style keeps its normal background. Only `0`
  (`Liquid Glass`) or `1` (`Frosted Glass`) opts in; Modern is a macOS-like capsule
  parameter preset, not a separate material code path. For both values, `Effects`
  sets `liquidGlassRequested` for any user-visible background with compositing
  active that is not forced solid or forced transparent (no Modern, floating or
  all-borders requirement) and syncs the containment `viewId`, local background
  rect, corner radius, four per-corner enabled flags and material index to
  `org.kde.LatteDock.LiquidGlass` when the optional bundled KWin effect
  `latteliquidglass` (built when `KWin::kwin` headers are found,
  `EnabledByDefault=false`) is loaded. `Effects` does not require
  `backgroundRadiusEnabled` for plugin activation. One `glassCornerRadius`
  (custom/theme `roundness`) together with the four `enabledBorders`-derived
  corner flags (`m_hasTopLeftCorner` etc., never forced true by glass) is shared
  by the QML overlay (`CustomBackground` with `exactGeometry: true` and matching
  per-corner `topLeftRadius`/`topRightRadius`/`bottomLeftRadius`/`bottomRightRadius`
  so border-compensation offsets never displace the glass rectangle from
  `effects.rect`), the shader's per-corner `uCornerRadii` (`cornerRadii` sets
  attached corners to `0` and inner corners to the clamped radius) and the native
  blur fallback mask, so QML acrylic, shader lens/blur and blur region never draw
  mismatched corners. `computeLiquidGlassActive` accepts regions down to `8x8`
  matching the KWin effect's minimum so slim Classic `panelSize=6` glass bars run
  the real shader instead of falling back to a flat square QML rectangle.
  Default Classic glass keeps the border-aware theme SVG
  shadow (`shadowsSvgItem`, transparent center so blur never covers transparent
  glass), whereas Modern glass and explicit user shadow sizes use a
  `Kirigami.ShadowedRectangle` whose `corners` radii match the glass
  rectangle (respecting `panelShadows`, user shadow size and visibility).
  `panelShadows` defaults to `true` in Classic and `false` in the Modern preset
  (`[DockPresets][Modern]`), and its Edit Dock button binds `checked` directly to
  `plasmoid.configuration.panelShadows` so the button `id` never shadows `checked`. The plugin renders below the window surface, clipped
  to the KWin `deviceRegion` damage region so icons outside a partial repaint are
  not overwritten without being redrawn, and only when its `protocolVersion()`
  D-Bus slot matches the client's expected version (an older cached KWin plugin
  binary is rejected in favor of native blur). The plugin matches each window to
  its region by `viewId` parsed from the Latte `#view#<containmentId>` caption
  prefix rather than by window size, so same-sized views in one process do not
  share a region. While the plugin renders Liquid
  Glass (`0`), window blur/contrast are disabled and the QML overlay is
  transparent. The plugin caches background in an offscreen texture across frames
  and blits only damage rects repainted this frame
  (`mapFromDeviceCoordinatesContained`), avoiding stale composited dock pixels
  left in `renderTarget` outside damage; shaders clamp
  blur/refraction/dispersion UVs to that populated texture rect
  (`uValidUvMin`/`uValidUvMax`) and clip coverage/refraction with a per-corner
  signed-distance box (`uCornerRadii`). Modern `margin.tailThickness` and
  `maxTailThickness` include the Modern thickness padding so `headThickness`
  stays symmetric and icons center inside the capsule. For Liquid Glass (`0`) the
  plugin draws refractive lens bending, dispersion and a specular rim and the
  Opacity slider (`panelTransparency`, sent as `tintOpacity` in `setRegion`, `<0`
  for default) adjusts shader haze and blur strength. For Frosted Glass (`1`) the
  plugin draws heavier frosted blur and QML draws high-coverage
  milky-white/deep-charcoal acrylic with a 1px hairline (`rgba(255,255,255,0.2)`
  dark); while glass material is selected the task/widget icon hover and shadow
  `MultiEffect` overlays are bypassed so parabolic wave scaling keeps native crisp
  icons without brightness/texture glitches. When the plugin is absent,
  incompatible or unloaded, Frosted Glass falls back to native window
  `blurBehind` with the same QML acrylic and hairline, and Liquid Glass falls back
  to native blurred glass using the default glass opacity (`0.5` dark / `0.58`
  light, or user `panelTransparency`). Solid/transparent panel disables the plugin
  path.
- The blueprint pencil gates widget reordering and Justify handles in Dock and
  Panel. Turning it off cancels pending reordering.
  The containment layout manager previews drag changes and saves only on drop.
  Widget Explorer insertion and task sorting use independent paths. Ruler arrows
  and wheel input share the same bounded length operation.
- The Edit Dock blue canvas window (`CanvasConfigView`) must not use a `Role::Panel`
  plasma-shell surface: KWin stacks panel-role surfaces like real panels instead
  of honoring `setPosition`, which moves the canvas away from
  `positioner.canvasGeometry()` while QML cutouts/underlay still reference that
  rect. `CanvasConfigView` passes `panelSurface=false` to `SubConfigView` so its
  non-virtual `applyShellSurfaceFlags()` applies `Role::ToolTip` from initial
  surface creation through show with keep-above and `setPanelTakesFocus(false)`.
  Because KWin can still move the window internally on initial placement, the
  canvas also verifies `PlasmaWindow::geometry()` against `canvasGeometry()`
  top-left and reasserts position with two distinct `setPosition()` commits
  separated by a short timer (bounded attempts, visibility-guarded).
  In canvas QML, `SettingsOverlay` inputs must be qualified from the outer
  `canvasRootReference` (never bare `latteViewReference`/`plasmoidReference`,
  which collide with `SettingsOverlay`'s own alias properties and evaluate to
  `undefined`). On vertical docks `HeaderSettings` centers its rotated bar at
  `crossCenter` (the ruler column center in the side band) and exposes
  `topOccupied`/`bottomOccupied` so `BlueprintLengthControls` stays between the
  Stick buttons with non-overlapping vertical spans.
- Position Wayland Plasma popups through `PlasmaQuick::Dialog::adjustGeometry()`.
  The compositor can ignore raw `QWindow::setPosition()`.
  [Dialog adapter](../declarativeimports/core/dialog.cpp)
- `VisibilityManager` owns the per-screen edge helpers used by mouse following.
  It is available only with multiple screens and one bottom dock in Always
  Visible or Auto Hide mode. `Positioner` recomputes geometry on the target
  output immediately and on screen-ownership changes. A temporary output does
  not replace the configured screen; disabling the option or its conditions
  restores that configuration. The primary Dock editor also keeps `keepAbove`
  after its KWin window is registered.
- A containment's `Interfaces` instance can outlive its `View` window because
  libplasma caches the containment graphic item. `GenericLayout::addView()`
  calls `View::syncContainmentInterfaces()` after `setContainment()` to rebind
  the reused `Interfaces`; `View::~View()` clears `_latte_view_object`
  properties that still point to the dying view.
- On Wayland `Positioner` tracks the compositor's window position through
  `PlasmaWindow` geometry because `QWindow::position()` does not reflect moves
  made internally by KWin. KWin ignores a `PlasmaShellSurface` position equal
  to its last committed position, so restoring an unchanged position uses two
  distinct positions in separate surface commits.
