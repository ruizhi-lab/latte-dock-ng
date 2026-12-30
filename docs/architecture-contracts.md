# Architecture contracts

- `Corona` coordinates services, `View` composes per-view behavior, and QML
  owns presentation. Layout coordination and containment applet arrangement
  have separate owners. Give shared state one authority and define ownership,
  invalidation, cancellation, and teardown. Trace persisted settings, QML
  names, IPC, and install paths before changing them.
- Dock/Panel and Modern/Classic are independent presets in one editor with
  one configuration per view. Explicit switches write shared settings.
  Dock/Panel keeps screen, edge, widgets, and order. Reload applies no preset.
  Panel behavior follows the effective type. Modern/Classic share controls.
  Use the saved style for older layouts with unset options and verify parity
  for equivalent settings. Default Modern capsule geometry uses thickness and
  length-end padding `max(8, round(0.26 * iconSize))` (`max(8, round(0.26 * maxIconSize))`
  for max) and corner radius `max(10, round(0.34 * thickness))` when
  `backgroundRadius` is unset, shared by default and glass-material Modern modes.
- Appearance → Background **Glass material** (`glassMaterial`) is a single-select
  dropdown, disabled (`-1`) by default so Modern glass keeps its existing look.
  Only `0` (`Liquid Glass`) or `1` (`Frosted Glass`) opts in. For both values,
  `Effects` sets `liquidGlassRequested` for floating Modern backgrounds and
  syncs the local capsule rect plus material index to `org.kde.LatteDock.LiquidGlass`
  when the optional bundled KWin effect `latteliquidglass` (built when `KWin::kwin`
  headers are found, `EnabledByDefault=false`) is loaded; `Effects` then disables
  window blur/contrast while the plugin renders below the window surface,
  clipped to the KWin `deviceRegion` damage region so icons outside a partial
  repaint are not overwritten without being redrawn, and only when its
  `protocolVersion()` D-Bus slot matches the client's expected version (an
  older cached KWin plugin binary is rejected in favor of native blur).
  The plugin caches background in an offscreen texture across frames and blits
  only damage rects repainted this frame (`mapFromDeviceCoordinatesContained`),
  avoiding stale composited dock pixels left in `renderTarget` outside damage;
  shaders clamp blur/refraction/dispersion UVs to that populated texture rect
  (`uValidUvMin`/`uValidUvMax`). Modern `margin.tailThickness` and
  `maxTailThickness` include the Modern
  thickness padding so `headThickness` stays symmetric and icons center inside
  the capsule. For Liquid Glass (`0`) the plugin draws refractive lens bending,
  dispersion and a specular rim; the QML overlay stays transparent and the
  Opacity slider
  (`panelTransparency`, sent as `tintOpacity` in `setRegion`, `<0` for default)
  adjusts shader haze and blur strength. For Frosted Glass (`1`) the plugin
  draws heavier frosted blur and QML draws high-coverage milky-white/deep-charcoal
  acrylic with a 1px hairline (`rgba(255,255,255,0.2)` dark); while glass material
  is selected the task/widget icon hover and shadow `MultiEffect` overlays are
  bypassed so parabolic wave scaling keeps native crisp icons without
  brightness/texture glitches. When the plugin is absent, incompatible or unloaded,
  Frosted Glass falls back to native window `blurBehind` with
  the same QML acrylic and hairline, and Liquid Glass falls back to Modern glass.
  Solid/transparent panel disables the plugin path.
- The blueprint pencil gates widget reordering and Justify handles in Dock and
  Panel. Turning it off cancels pending reordering.
  The containment layout manager previews drag changes and saves only on drop.
  Widget Explorer insertion and task sorting use independent paths. Ruler arrows
  and wheel input share the same bounded length operation.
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
