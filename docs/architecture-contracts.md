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
  for equivalent settings.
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
