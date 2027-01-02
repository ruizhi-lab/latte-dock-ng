# Architecture Overview

Boundaries of the current implementation. See [architecture contracts](architecture-contracts.md)
for invariants and [AGENTS.md](../AGENTS.md) for repository rules. Document
workarounds beside the code that needs them.

## Components and entry points

| Area | Responsibility | Start here |
| --- | --- | --- |
| Application composition | Startup, Plasma host, services and shutdown | [main.cpp](../app/main.cpp), [lattecorona.cpp](../app/lattecorona.cpp), [session/](../app/session) |
| Dock views | Per-view state, position, visibility, effects, containment bridge | [view.h](../app/view/view.h), [containmentinterface.cpp](../app/view/containmentinterface.cpp) |
| Layout instances | Individual layouts and their views | [genericlayout.cpp](../app/layout/genericlayout.cpp), [centrallayout.cpp](../app/layout/centrallayout.cpp) |
| Layout coordination | Active layouts, sync, storage, import/export, launchers | [manager.cpp](../app/layouts/manager.cpp), [synchronizer.cpp](../app/layouts/synchronizer.cpp), [storage.cpp](../app/layouts/storage.cpp) |
| Containment | Applet presentation and arrangement inside a dock | [layoutmanager.cpp](../containment/plugin/layoutmanager.cpp) |
| Tasks | Task items, actions, KWin integration, preview control | [CMakeLists.txt](../plasmoid/CMakeLists.txt), [previewprocess.cpp](../plasmoid/plugin/previewprocess.cpp) |
| QML integration | Core types, pure-QML components, host adapters | [core/CMakeLists.txt](../declarativeimports/core/CMakeLists.txt), [app plugin CMake](../app/declarativeimports/CMakeLists.txt) |
| Platform integration | Window system, compositor protocols | [app/wm](../app/wm), [compat](../compat), [cmake](../cmake) |
| Settings and verification | Settings models/views, tests, retest procedures | [app/settings](../app/settings), [autotests](../autotests), [testing guide](development-testing-guide.md) |

`Layouts::Manager`/`Synchronizer` coordinate layouts; containment `LayoutManager`
arranges items inside a dock. They are not interchangeable. `Layouts::Storage`
persists layouts; persisted settings and transient view state are distinct.

## Build and runtime boundaries

Most sources compile into `latte-dock-ng` via [app/CMakeLists.txt](../app/CMakeLists.txt);
the app mixes Qt Quick and Qt Widgets. QML plugins link Qt/KDE/Plasma directly and
communicate with the app through properties, signals and adapters.
`org.kde.latte.private.app` deliberately resolves application symbols from the
exporting `latte-dock-ng` host, so preserve host exports and linker visibility. A
standalone QML runner cannot verify that host-dependent module.

Window previews run in separate process `latte-dock-ng-preview`, managed by
`PreviewProcess` (protocol validation, bounded traffic, watchdog). The dock owns
task identity/activation and falls back to title tooltips on helper failure;
repeated failures disable previews per applet until its controller is recreated.
The helper owns capture and its LayerShellQt overlay (positioned via margins for
KWin cross-process moves). `latte-dock-ng-add-launcher` is a separate D-Bus helper.

## QML module map

| Import URI | Build/registration source | Important distinction |
| --- | --- | --- |
| `org.kde.latte.core` | `declarativeimports/core/CMakeLists.txt` | Generated plugin and type metadata |
| `org.kde.latte.private.containment` | `containment/CMakeLists.txt` | Generated containment helper plugin |
| `org.kde.latte.private.tasks` | `plasmoid/CMakeLists.txt` | Generated task backend plugin |
| `org.kde.latte.private.app` | `app/declarativeimports/CMakeLists.txt` | Host symbol dependencies; also has runtime registration |
| `org.kde.latte.abilities`, `org.kde.latte.components` | `declarativeimports/CMakeLists.txt` | Installed loose-file QML modules |

Types are also registered at runtime — inspect `Corona::qmlRegisterTypes` and the
component's registration before moving one. Generated plugins use per-target
`.qmltypes` names. Preserve both configured QML roots when `LATTE_QT6_COMPAT_QMLDIR`
is set, and ensure an installed copy is not masking a missing build artifact.

## Lifecycle and authoritative state

`Corona` creates services (layouts, screens, settings, shortcuts, window-system
adapter), the Wayland interface, and startup coordination. `View` composes helpers
for one dock; `ContainmentInterface` bridges it to Plasma applets. QObject parents
alone do not guarantee safe lifetimes — signal delivery, QML references and teardown
paths matter. Before changing lifecycle code, identify creator, owner, observers,
thread and in-flight callbacks, and follow the [testing guide](development-testing-guide.md#runtime-retest-workflow)
clean-quit and coredump procedure.

Session logout handling (`Session::ShutdownMonitor`) is created in `main()` after
`Corona` (destroyed first). It samples ksmserver only while plasma-shutdown owns
`org.kde.Shutdown`: confirmed logout hides views and suspends helpers (KWin never
closes `panel`-role windows on its own), cancel restores them, and the dock quits
only when plasma-shutdown leaves while ksmserver still reports logout. `~Corona()`
frees services via `Session::deleteNow()`, which tolerates services already freed
during normal `exec()` exit.

Settings windows under [app/view/settings](../app/view/settings) pass `latteView`,
`plasmoid`, `viewConfig` and application services to QML roots as nullable root
properties (not context properties). See [subconfigview.h](../app/view/settings/subconfigview.h)
for publication and dock-switch rules; a new input needs declaration in all three
roots. `SubConfigView` instances keep private QML engines (settings palette and
context stay isolated from the panel) and set non-persistent scene graph/graphics
resources so hiding releases GPU render contexts without unloading QML root state.
Derived geometry, hover state and cached metadata need explicit invalidation;
never create a second authority to work around an unexplained sync failure.

## Compatibility and evolution

The runtime is Wayland-only. Dependency floors and feature probes live in root
`CMakeLists.txt`; compositor API support is checked at runtime (a compiled API does
not prove compositor support). Keep host/plugin boundaries, persistence formats,
D-Bus interfaces and QML names stable when extracting policy, and cover Qt/Plasma
private integration with focused tests. Preserve preview helper isolation and the
`latte-dock-ng` icon name (older themes replace `latte-dock` artwork). Debian Plasma
6.3 lacks filesystem `org.plasma.plasmoid`; register it lazily to preserve Qt 6.8
attached-type lookup.
