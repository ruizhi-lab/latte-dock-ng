## [Unreleased]

### Added

- Add compositor-displacement contracts and an isolated nested-KWin simulation
  (`scripts/test-lock-position-simulation.py`) guarding #68 dock position
  restoration and `#view#` title-prefix isolation after lock screen or display
  power cycles.
- Add real-pointer compositor input routing and dock input-mask contracts
  (`scripts/test-input-routing-simulation.py`) guarding mode-specific click,
  right-click and drag routing plus input click-through of non-input dock
  thickness bands and floating-gap screen-edge margins.
- Add behavioral and source contracts for separator insertion order, single-pass
  order application and cleanup reentry guards (`viewpartunittest`,
  `sourcecontracttest`).
- Add systray early-hide undo safety, widget insertion index and containment wheel
  routing (external pass-through, task cycling, `ScrollToggleMinimized` and
  throttling) contracts in `containmentlayoutunittest`, `viewpartunittest`,
  `qmlsmoketest` and `sourcecontracttest`.
- Add behavioral state-machine and source contracts for bounded preview capture
  retry and icon fallback (including minimized windows, late frames and `uuid`
  reset) and task drag `grabToImage` callback-only overload and stale-callback
  token guards.

### Fixed

- Keep unpinned task icons from visibly disappearing and replaying their
  entrance animation when Plasma's `TasksModel` resets (`modelReset`); also
  release stale `waitingLaunchers` records on model reset and during the array
  GC so recreated delegates do not stay hidden (#45).
- Restore rearranging external widgets by dragging them directly in normal
  mode (after a deliberate drag threshold, so clicks still activate widgets)
  or in Edit Dock mode without toggling pencil mode first, including moving
  widgets past the task launcher area while internal task sorting stays in
  the Tasks widget (#81).
- Reduce VRAM and GPU context memory retained after opening and closing dock
  settings: settings windows release their scene graph and GPU render
  context on hide while keeping their private QML engine (preserving the
  light application palette and QML context isolation) and QML root state
  for fast reopen.

## [v1.6.3]

### Fixed

- Restrict dock input masks to non-empty regions so an empty or invalid input
  geometry can never clear the window mask and make the whole dock thickness
  capture mouse events from other windows.
- Fix input mask updates being skipped by an invalid `metrics.margins` guard
  and correct the screen-edge margin reference used for animated floating-gap
  input thickness.

## [v1.6.2]

### Fixed

- Fix excessive RAM and VRAM usage from recreating per-dock strut and
  edge/floating-gap helper `QQuickView` windows; strut and helper windows now
  use plain `QWindow` surfaces and strut updates apply in place.
- Debounce single-mode layout switches so rapid consecutive switches perform
  one layout reload for the latest layout instead of queuing multiple reloads.
- Reload changed custom indicators in place instead of recreating the whole
  dock window and clearing the shared QML component cache.
- Skip unchanged preset keys and refresh theme SVG margins without toggling
  saved `panelShadows` to reduce preset-switch overhead.
- Retry stalled hover preview captures once and then fall back to the
  application icon instead of staying on "Loading preview…" forever.
- Keep warnings and errors visible in default logs and stop transient QML
  TypeError warnings during view teardown and layout switches.

## [v1.6.1]

### Changed

- Modern style preset defaults background shadow to off, matching the macOS dock
  look; Classic keeps background shadow enabled by default.

### Fixed

- Fixed the Edit Dock **Shadows** toggle needing extra clicks to turn off.

## [v1.6.0]

### Added

- Add **Custom** to the **Dock Style** selector alongside **Classic** and
  **Modern** (default remains `Classic`). Classic and Modern apply preset
  configurations to the same shared options; choosing Custom keeps current
  values. When preset-controlled values no longer match either Classic or Modern,
  Dock Style switches to `Custom` automatically (debounced and one-way, so an
  explicit Custom choice is never snapped back). `dockStyle` stores KConfig Enum
  integer indexes so Modern and Custom selections persist across config syncs.
- Add `install.sh --install-kwin-glass` to install or update the bundled
  `latteliquidglass.so` into the KWin system plugin directory atomically from a
  user source install (unloads the running effect first, never overwrites a
  package-owned file). Default user installs now also warn when an existing
  system copy differs from the freshly built plugin.
- Add `uninstall.sh --remove-kwin-glass` to explicitly remove an unmanaged
  system-wide glass plugin copy after unloading the effect and checking package
  ownership; dry runs only print the planned removal.

### Changed

- Make **Glass material** (Liquid Glass and Frosted Glass) a general background
  effect for Modern and Classic styles and for both Dock and Panel modes instead
  of a Modern floating-capsule feature. Material requests, QML acrylic/rim layers
  and native blur fallback follow the view's background, radius and enabled
  borders; Modern remains the macOS-like parameter preset.
- Restore Classic's original v1.1.15 profile: slim non-floating background that
  does not cover icons and sits flush at the screen edge (`panelSize=6` and
  `screenEdgeMargin=-1` for Dock, `panelSize=100` for Panel type so PanelView
  thickness predicates hold, `proportionIconSize=-1`, `zoomLevel=10` and default
  indicator `activeStyle=0`). Modern keeps `panelSize=100` and ignores
  `panelSize`/`screenEdgeMargin` in its thickness preset and Custom matching.
- Centralize style preset values in `Default Dock.view.latte` `[DockPresets]`
  groups shared by `stylePresetTable()` (preset switch, Restore Preset and Custom
  comparison) and unify `-1` option fallback resolution in one C++ helper shared
  by QML and `Indicator::isModernDockStyle`. `Indicator::isModernDockStyle` now
  emits `isModernDockStyleChanged` from the live configuration map instead of
  being a stale `CONSTANT` property.
- User-local source uninstalls (`uninstall.sh --user`) now also best-effort
  unload a running `latteliquidglass` KWin effect before removing plugin files.

### Fixed

- Keep **Edit Dock** blue canvas position exact on Wayland edges by using a
  non-stacked `Role::ToolTip` surface (`panelSurface=false`) plus a bounded
  `PlasmaWindow` compositor-geometry position verifier that reasserts position
  in two distinct surface commits when KWin places the window internally.
- Fix **Edit Dock** blue canvas `Stick On Top` / `Stick On Bottom` buttons on
  vertical docks/panels appearing stacked at `(0,0)`, clipped with the wrong
  label on top, or overlapping the length ruler: `SettingsOverlay` inputs are
  explicitly qualified by `canvasRootReference` (eliminating self-shadowed
  alias cycles), buttons use direct positions without stale dual anchors, and
  Stick buttons and the length ruler share the side band in disjoint vertical
  ranges with screen-edge margins.
- Fix glass materials losing rounded corners and real shader rendering on
  Classic slim non-floating bars: glass no longer zeroes all corners on
  partial-border backgrounds and `computeLiquidGlassActive` now accepts thin
  regions down to the KWin `8px` minimum instead of `16px`. Corners use
  per-corner radii derived from `enabledBorders` (attached corners square, inner
  corners theme/custom radius) across shader `uCornerRadii`, QML acrylic and
  native blur fallback.
- Fix Classic glass shadows appearing as a broad black horizontal band over or
  next to thin transparent bars: default Classic glass now uses the
  `enabledBorders`-aware theme SVG shadow with a transparent center; Modern
  glass and explicit user shadow sizes keep their existing shadow handling.
- Match KWin liquid/frosted glass regions to their exact Latte view via the
  `#view#` containment id instead of the first matching window size, so multiple
  same-sized docks or panels never render another view's material or rect.

### Verification

- Clean GCC and Clang Release builds with candidate version `1.6.0` and full CTest
  suites (including `handbookdocumenttest`, `installscriptbehaviortest`,
  `releaseversiontest` and `logoutsimulationtest`), local `qmllint` checks
  (`added: []` / `removed: []` against the recorded local reference) and
  `clang-tidy` checks.
- Plasma Wayland runtime checks on an Arch Linux VM: Classic/Custom/Modern presets
  and Custom persistence, glass corners and shadows on Dock and Panel modes,
  wave zoom scaling with glass materials, Edit Dock blue canvas on all four edges,
  and lock screen + DPMS screen off/on + unlock position retention (issue #68).
- Local ShellCheck skipped (`shellcheck` not installed on build host; CI Build
  runs ShellCheck on shell scripts). Local clazy skipped (`clazy-standalone` not
  installed). Gentoo overlay runtime install is verified after publication.

## [v1.5.16]

### Fixed

- Keep icons vertically centered inside the Modern capsule for default and glass
  materials by matching `tailThickness` to the Modern thickness padding so
  `headThickness` stays symmetric.
- Eliminate the dark band at the bottom of Liquid Glass and Frosted Glass
  capsules near screen edges: the KWin glass effect now caches background in an
  offscreen texture across frames and blits only the damage rects repainted in
  the current frame (like KWin's Blur effect), instead of copying the full
  expanded source rect and pulling stale composited dock pixels from previous
  frames into the sampled texture. Blur/refraction UVs are clamped to the
  texture region populated by those blits.

### Changed

- Tune Modern default capsule geometry to macOS 27 proportions: shared
  `max(8, round(0.26 * iconSize))` thickness and length-end padding and an
  uncapped `max(10, round(0.34 * thickness))` corner radius across Modern
  default and glass-material modes. Update offline handbook `Radius / Shadow`
  `Def.` wording for Modern in all 41 locales.
- In `install.sh`, user-prefix source installs that print the manual
  `sudo install -Dm755` command for `latteliquidglass.so` now also remind the
  user to restart the Plasma session afterwards so KWin loads the new binary.
  Update `README.md` and `INSTALLATION.md` with package-manager ownership
  recovery for manual `/usr` overwrites, user vs system source install paths
  and KWin glass effect plugin location/cache behavior.

### Verification

- Clean GCC and Clang Release builds with `-DVERSION=1.5.16` and full CTest suites
  (including `handbookdocumenttest`, `installscriptbehaviortest` and
  `releaseversiontest`) plus local `qmllint` checks on Gentoo/Arch test hosts.
  Local ShellCheck skipped (not installed on build hosts); CI Build's Shell
  script checks job runs ShellCheck on all shell scripts. Gentoo runtime install
  from the published overlay is verified after release publication.

## [v1.5.15]

### Added

- Add a **Glass material** dropdown in **Appearance → Background** (available in
  basic and advanced editor modes, enabled when **Background** is on) for
  floating Modern backgrounds. It is a single-select control whose default
  **Disabled** keeps the existing Modern glass look unchanged. The two opt-in
  materials are:
  - **Liquid Glass** (macOS 27 style): refractive lens magnification, edge
    refraction bend and subtle color dispersion, a fine specular rim and a
    center-clear to edge-smoked haze transition. The **Opacity** slider adjusts
    shader haze density and blur strength; `Def.` uses the tuned default.
  - **Frosted Glass** (macOS 15 style): heavy milky-white (light theme) or smoky
    charcoal (dark theme) frosted acrylic with a crisp 1px hairline border
    (`rgba(255,255,255,0.2)` in dark mode) and high-contrast colorful icons. The
    **Opacity** slider adjusts the frosted backing opacity.
- Add the bundled optional KWin effect `latteliquidglass` (built when KWin
  development headers are found, `EnabledByDefault=false`) for the glass
  materials. Material light/dark mode follows the Plasma panel color. While a
  glass material is selected, task/widget hover brightness and shadow overlays
  are bypassed so parabolic wave-scaled icons keep native colors and crisp detail.

### Fixed

- Fix dock failing to return to its screen edge after lock screen or display
  power cycles by tracking the compositor-side Wayland window position and
  reasserting displaced positions across separate surface commits.
- Fall back to native window blur and QML Modern/Frosted acrylic when the
  `latteliquidglass` KWin effect is missing, unloaded or has a mismatched
  `protocolVersion`, rather than disabling native blur without drawing the
  shader background.
- Clip the KWin glass background draw to the frame's damage region
  (`deviceRegion`) so partial KWin repaints never overwrite window icons that
  are not redrawn in that frame (previously icons could vanish until hovered on
  KWin 6.7 partial-damage frames).

### Changed

- Source install/uninstall scripts now handle the bundled KWin glass effect:
  user-prefix installs print the exact command to copy `latteliquidglass.so`
  into KWin's system plugin directory (where KWin searches for C++ effects);
  system uninstalls unload a running `latteliquidglass` effect best-effort after
  package-ownership checks pass and remove `latteliquidglass.so` on both
  manifest and manifestless cleanup paths; dry runs never touch KWin. Also
  locate `qtpaths6` in non-`PATH` Qt6 locations such as `/usr/lib64/qt6/bin` and
  remove the empty Debug `dev-env.sh` directory on Debug uninstall.
- Keep GitHub Build resilient to KDE Neon archive outages: the compiler jobs
  still try both Neon mirrors first, then fall back to Ubuntu 26.04 native
  packages when Neon is unreachable. In fallback mode deep QML lint runs module
  and import checks with `--no-baseline` rather than comparing a different Qt
  version against the reviewed Qt 6.12.0 baseline. Clean clazy gated-check
  findings (`QObjectList` invokable return spelling, function-local static
  shader strings and non-detaching stacking order iteration).

### Documentation and translations

- Update all 41 offline user guides with the `Glass material` behavior, opacity
  interaction, icon wave behavior and KWin plugin fallback requirements, and
  update all 40 interface `latte-dock` catalogs. Simplified Chinese translates
  the labels as `玻璃材质` / `液态玻璃` / `毛玻璃` and Traditional Chinese as `玻璃材質` /
  `液態玻璃` / `毛玻璃`; other locales use US-English key-term fallbacks for the
  glass material terms.

### Verification

- Local GCC and Clang Release builds with `-DVERSION=1.5.15` pass all 72 CTest
  suites, and `qmllint-local-check.sh` reports `added: []` and `removed: []`.
  ShellCheck 0.12.0 passes on `install.sh`, `uninstall.sh`,
  `scripts/install-common.sh`, `scripts/check-system-package.sh` and
  `docker/verify-install.sh`. `clang-tidy` passes its 56 negative fixtures and
  reports no findings from 56 gated checks across 162 production sources. All 40
  `.po` files pass `msgfmt --check --check-format` and `handbookdocumenttest`
  passes. Plasma runtime retesting on Plasma 6.7 (Gentoo) and Plasma 6.8 (Arch VM)
  covered Liquid Glass and Frosted Glass, Opacity haze/blur adjustment, icon wave
  zoom with hover, partial-repaint icon visibility and protocol fallback.
- Local `clazy-standalone` (versions 1.17 and 1.18, built against LLVM 23.1.6)
  passes all 49 negative fixtures and reports no findings from 49 gated clazy
  checks across 162 production sources. The GitHub Build and Release workflows
  are the publication gate.

## [v1.5.14]

### Added

- Add a **Soft glass edge** switch in **Appearance → Background** (available in
  both basic and advanced editor modes, enabled by default) for floating Modern
  backgrounds. Turning it off restores the previous Modern border and compact
  shadow.
- Adapt floating Modern glass defaults to dark and light Plasma color schemes:
  dark mode uses a panel-colored outer fade with clearer glass, while light mode
  keeps a thin specular highlight rim and milkier glass. Explicit user opacity
  settings still take priority.
- Add a `latte-translations` project skill documenting UI catalog and offline
  handbook terminology, US-English key-term fallback and local LLM review rules.

### Fixed

- Smooth rounded Modern dock blur edges and eliminate bright inner rim lines on
  high-contrast wallpapers at fractional display scales. Custom background
  opacity now applies only to the fill (so border alpha is not double-scaled),
  and blur regions use symmetric rounded geometry with a small inset beneath
  the glass edge instead of the legacy corner-cutout mask.
- Replace the dark Modern compact shadow band with a wider, softer outer shadow
  gradient and synchronize blur-region updates with surface frames so blur
  follows dock resizing without trailing or tiny stale regions. Frame-synchronized
  blur needs Plasma 6.7.0 and KDE Frameworks 6.24.0 or newer at runtime; source
  build dependency floors are unchanged.
- Rebind containment interfaces and restore view state when libplasma reuses a
  containment after a screen disconnect and reconnect.

### Documentation and translations

- Document `Soft glass edge` and Modern glass defaults in all 41 offline user
  guides and complete the 40 interface `latte-dock` translation catalogs with
  curated local text or US-English key-term fallbacks.

### Verification

- Local GCC and Clang Release builds with `-DVERSION=1.5.14` pass all 72 CTest
  suites, and `qmllint-local-check` passes with no added diagnostics. Plasma
  runtime retesting on Plasma 6.7.6 at 1.7 scale covered dark and light color
  schemes, edge falloff, clean shutdown and the editor switch.
- Local Clazy was skipped because `clazy-standalone` is not installed locally.
  The GitHub Build and Release workflows are the publication gate.

## [v1.5.13]

### Added

- Add an optional macOS-style mouse-following mode for a single bottom dock on
  multi-screen setups. Touching the bottom edge on another screen moves the
  dock there in both Always Visible and Auto Hide modes, with the configured
  screen restored when the option or its required conditions are disabled.
- Document the new option and its requirements in the offline handbook and all
  41 translated guides.

### Fixed

- Recompute dock width and position immediately on the target screen and recover
  from compositor screen-ownership changes, so the first cross-screen display is
  centered correctly.
- Keep the Dock editor above other windows while it is open, including when the
  initial KWin window registration races with the first keep-above request.
- Clarify the mouse-following option name, availability text, primary-screen
  behavior and delay tooltips. Align the affected controls and complete the
  translation catalogs.

### Verification

- GCC and Clang builds pass all 72 tests. Plasma retesting covers both visibility
  modes, first and repeated cross-screen moves, editor stacking and clean logs.
- Local Clazy was unavailable because `clazy-standalone` is not installed. The
  release Build workflow remains the publication gate.

## [v1.5.12]

### Fixed

- Use the namespaced `org.kde.latte-dock-ng` icon name for the application and
  its metadata. KIconLoader resolves a missing name by stripping `-<suffix>`,
  so the old `latte-dock-ng` name resolved to an icon theme's stale
  `latte-dock` artwork in the start menu, the task manager and the window title
  bar before the bundled hicolor entry was considered. The legacy
  `latte-dock` and `latte-dock-ng` files are still installed for compatibility.
- Resolve the window and About-logo application icon by exact theme name
  instead of `QIcon::fromTheme`, because KIconLoader's similar-name fallback
  strips the `-ng` suffix and repaints a theme's stale `latte-dock` artwork in
  the dock window title bar. The scalable SVG is preferred so the icon stays
  crisp at every title-bar size instead of being upscaled from one raster size.
- Make the window icon fully opaque or fully transparent before handing it to
  the window manager, so the Breeze title bar no longer shows a coloured fringe
  around the icon's rounded corners in light and dark colour schemes.

## [v1.5.11]

### Fixed

- Point the notification and indicator icons at the `latte-dock-ng` icon name
  so icon themes that ship a legacy `latte-dock` icon stop overriding the new
  application icon.

## [v1.5.10]

### Fixed

- Open the offline user guide through KIO so a cancelled desktop-portal request
  no longer leaves the Help action silent.

### Changed

- Refresh the application, widget, and Configure/Edit Dock icons with a new
  vector icon set that scales cleanly and keeps transparent backgrounds.

### Verification

- GCC and Clang Release builds pass all 72 tests. Runtime retesting on Plasma
  confirmed the user guide opens from the Debug installation and the updated
  icons appear in the application menu and Configure/Edit Dock windows.

## [v1.5.9]

### Fixed

- Preserve the Behavior mouse-wheel action when switching a dock between Dock
  and Panel types.
- Apply the Tasks applet Wheel setting over task icons instead of ignoring it
  in the containment wheel bridge.

### Verification

- GCC and Clang Release builds pass all 71 tests. Runtime retesting on Plasma
  confirmed task cycling and Cycle And Minimize Tasks on primary and secondary
  docks.

## [v1.5.8]

### Fixed

- Accumulate small wheel deltas so high-resolution wheels can scroll
  overflowing widgets.
- Restore Space and accessible button activation for minimized window icons.
- Respect CPU and memory limits on the source installer's cgroup and its
  ancestors when choosing the build job count.

## [v1.5.7]

### Fixed

- Stop the dock from drifting when the pointer hovers at an end or moves
  between icons with parabolic zoom enabled.
- Calculate widget scroll travel from the space overflowing widgets need.
  Task icons use their own scrolling viewport.
- Fix builds against KDE Frameworks 6.33 while preserving synchronous saves
  for settings dialogs.

### Verification

- Hover retesting passed on the local Plasma session and on Arch Plasma.
  Debian stable verified startup and shutdown. Its isolated Plasma session
  did not expose pointer input for the hover retest.
- The local Qt tools could not compare deep QML diagnostics against the
  KDE Neon baseline. The Build workflow checks that baseline.

## [v1.5.6]

### Added

- Add optional manual and edge-hover scrolling for overflowing widget icons.
  Left, center, and right widget groups scroll independently while tasks and
  widgets share the available length according to their content needs.
- Preserve task-manager and system-tray wheel behavior, and run pointer polling
  only while automatic widget scrolling is enabled.

### Changed

- Minimized window icons in the minimized window section now follow the
  parabolic zoom effect.

### Verification

- GCC and Clang Release builds pass all 71 tests, including
  `handbookdocumenttest` after adding the widget-scrolling option and the
  minimized-section zoom note to the English guide and all 41 translated
  guides. The installed user build reports `1.5.6`.
- Arch Plasma validation with a length-constrained dock and oversized icons
  confirms widget overflow is detected and the viewport reports the required
  and available lengths. That session could not drive the pointer: KWin
  withheld remote-control permission from the injected input device, so wheel
  and edge-hover travel are covered by the autotests and the Build workflow
  rather than by manual validation.
- The deep QML lint baseline was refreshed from the KDE Neon toolchain report
  collected by the Build workflow, as required for the new QML files.

## [v1.5.5]

### Fixed

- Suppress task title tooltips in Dock edit mode and while task context menus
  are open.
- Remove the bundled KWin scripts during legacy source uninstall, and remove
  stale Debug registration files during upgrades. Reject unsupported build
  types before configuring.
- Correct direct and runtime dependency declarations for Arch, Fedora,
  openSUSE, and Gentoo.

### Changed

- Harden source installation with staged artifact checks, rollback coverage,
  manifestless KWin cleanup, cgroup v2 memory/CPU limits, and ShellCheck CI.
- Streamline contributor guidance and install, uninstall, and runtime retest
  procedures.

### Verification

- The local deep QML lint baseline could not be compared because the Qt tool
  version differs. The Build workflow compares diagnostics using KDE Neon.
- Arch and Debian 13 source install/uninstall scenarios pass, including
  manifest and manifestless cleanup. Dock position after locking is verified
  on Arch at 100% and 125% scaling.

## [v1.5.4]

### Fixed

- Remove the obsolete preview popup setting from the Dock editor and offline
  handbook. The Hover action still controls window previews.
- Recover source uninstall manifests from older build directories.
- Reject invalid build-directory arguments and stop source uninstall when an
  explicitly selected manifest cannot be read.
- Include the manifest itself reliably so uninstall preserves unlisted files
  from neighboring installations and user data.

### Changed

- Set the release version in the candidate commit so a single main push
  validates the release and supplies the packages for publication.

### Verification

- The local Qt tool differs from the reviewed deep QML lint baseline.
  The Build workflow compares diagnostics with its KDE Neon toolchain.

## [v1.5.3]

### Added

- Preview minimized windows from ordinary tasks, groups, and the separate
  minimized window section. Select a thumbnail to restore and activate its
  window. The preview can also close the window.

### Fixed

- Show the application icon when a minimized window cannot be captured.
- Keep the Trash applet indicator independent of ordinary Dolphin windows
  on all screens.
- Route notification popups according to whether a Plasma panel is present.
- Make source installation and rollback more consistent, and preserve the
  existing Gentoo revision when republishing the same upstream version.

### Verification

- The local Qt tool differs from the reviewed deep QML lint baseline. The
  release workflow compares diagnostics using its KDE Neon environment.

## [v1.5.2]

### Added

- Add Plasma Panel, Unity Panel, and Extended Panel as standalone templates
  for Plasma 6. Preserve their original widget order and alignment groups.

### Fixed

- Calculate vertical Dock length using panels on the Dock’s own screen.
  A Plasma panel on another monitor no longer shortens the Dock.

### Verification

- The local deep QML lint baseline could not be compared because the Qt tool
  version differs from the reviewed baseline.

## [v1.5.1]

### Fixed

- Prevent a Wayland crash when a Plasma window becomes ineligible for dock
  tracking. Resume tracking when it becomes eligible again, and restore
  Dodge Active docks when the adjoining Activities sidebar closes.
- Keep the borderless maximization integration test active on systems with the
  Latte KWin script already installed.

### Verification

- On Debian 13 with Qt 6.8.2, the settings accessibility test could not
  activate the offscreen accessibility backend. The borderless maximization
  test and both Wayland window tracking scenarios passed.
- Local deep QML lint could not compare diagnostics with the reviewed
  baseline because the Qt tool versions differed.

## [v1.5.0]

### Added

- Restore the blueprint editor for docks and panels, with a pencil mode for
  reordering widgets and a ruler for adjusting length. Add Latte Spacer with
  fixed, percentage, expanding, and icon-size modes.
- Restore Plasma, Unity, and Extended layout templates, along with On Demand
  Sidebar and Auto Hide Sidebar visibility modes.
- Filter tasks by the current Activity and optionally assign a global shortcut
  to open the Latte application launcher.
- Color docks and panels from the active or touching window and optionally
  hide borders on fully maximized windows per layout.

### Fixed

- Keep Wayland docks aligned with the screen edge when output geometry
  changes without resizing the dock (#68).
- Preserve launcher shortcut and badge state and give clearer feedback when
  importing layouts.
- Restore default panel colors when a window color scheme is unavailable and
  keep border handling tied to the active layout.
- Keep task and audio indicators compatible with newer Plasma and KConfig.

## [v1.4.0] - 2026-12-04

### Added

- Restore Panel mode alongside Dock mode. Apply either preset in the same
  editor while retaining the view's screen, edge, and widgets.
- Add Default Panel and Empty Panel templates, a length ruler in edit mode,
  and draggable boundaries for the start, center, and end groups of
  justified panels.

### Changed

- Panel uses Plasma's native virtual desktop previews. Previews run across
  horizontal panels and stack in vertical panels independently of the
  global virtual desktop grid.
- The offline handbook describes the Panel editor and templates in every
  supported guide language.
- User-mode Debug installations use a separate prefix and launcher. Source
  installation and removal protect files owned by a distribution package.

### Fixed

- Restore eligible panels when importing original Latte layouts and view
  templates, including their saved justification groups.
- Keep reserved Wayland work areas on the correct display when moving
  panels across screens. Removing an always-visible panel releases its
  space immediately, and Undo restores it.
- Keep native task managers and applets within their allocated panel slots.
- Keep Pager previews in the correct grid when moving between horizontal
  and vertical edges. Fix QML binding loops when switching layouts and
  closing a panel.

## [v1.3.7] - 2026-11-27

### Fixed

- Task icons stay centered and their hover highlight remains sharp throughout
  parabolic zoom, including when badges are visible.
- Scrollable task lists can use the remaining dock space without resizing
  surrounding tasks, and edge fades follow the actual remaining scroll distance.

### Changed

- Remove obsolete comments and resolved release incident history, and correct
  duplicate and misplaced changelog entries.

## [v1.3.6] - 2026-11-27

### Added

- Tasks can optionally show minimized windows in a separate section. The
  section follows task filters and overflow scrolling, shows window titles and
  sequence badges, and restores a window when its icon is activated.

### Changed

- The offline handbook is now available in every interface language, with a
  language selector on every page and right-to-left layout for Arabic and
  Hebrew.
- The dock editor keeps its window position when switching tabs.
- Launcher synchronization, separator placement and containment startup reuse
  committed ordering and indexing to reduce transient movement and redundant
  restoration work.
- Code quality: the reviewed deep QML lint baseline covers 245 files and 707
  diagnostic identities, including the minimized-window section.

### Fixed

- New tasks and grouped windows retain their layout slots during entrance,
  replacement and minimized-section transitions, preventing surrounding tasks
  from shifting unexpectedly.

## [v1.3.5] - 2026-11-21

### Fixed

- Task lists scroll when they exceed the available space in the single-row
  layout. The dock keeps its length within the screen while other widgets
  occupy space and the task list changes size.
- Dock contents stay in place during slide animations. Adding a separator
  at a task-list boundary also keeps the position synchronized across
  cloned docks on different screens.

### Changed

- Modern applies a macOS-style preset to the same settings available in
  Classic. Both styles expose controls for item arrangement, background,
  spacing, the floating gap and compact indicators.
- Restore Preset restores the five style options for the selected preset
  and applies the shared defaults to the remaining editor settings.
- The handbook documents the new controls in English, Simplified Chinese
  and Traditional Chinese. Other interface languages open the English guide.

## [v1.3.4] - 2026-11-19

This release fixes dock geometry on multi-monitor Wayland setups and keeps the
dock length stable while tasks are replaced.

### Fixed
- A dock on a secondary screen keeps its Wayland strut and layer-shell
  binding on the screen it is assigned to. A transient window screen change no
  longer stacks reserved space onto another monitor, which had pushed other
  windows away from the primary screen edge.
- The dock keeps its length while a launcher or window row is replaced. The
  incoming row takes over the outgoing row's layout slot and separator spacing
  instead of collapsing the dock and letting it grow back, so launchers no
  longer jump or flicker when a window opens or closes.
- A hidden spacer keeps its separator gap while the indexer publishes the
  neighbouring indexes in stages, and a row that hands off to a replacement row
  keeps that gap until the handoff completes.

### Changed
- Code quality: the deep QML lint baseline accepted one reviewed count in
  `RealRemovalAnimation.qml` and the spacer bindings now resolve the
  component's own properties through its id. Unreachable legacy splitter
  insertion, reorder, restoration and save branches were removed, and the
  containment layout manager interface is typed.
- Mageia is not covered by this release's package validation. Mageia Cauldron
  currently ships `qttools6` compiled against LLVM 22.1 sonames while offering
  only LLVM 23.1, so its own Qt tooling cannot install and the distro cannot
  build the package. Fedora, openSUSE, Arch, Ubuntu, Debian 13 and Debian
  testing were all built, installed and verified. Mageia validation returns as
  soon as Cauldron rebuilds its Qt tooling.

## [v1.3.3] - 2026-11-14

This release corrects which applications receive the audio badge and when a
paused application stops showing it, and hardens the startup screen fallback.

### Fixed
- Audio badges are matched to the application that actually owns the stream.
  Matching prefers explicit desktop/application identifiers, so a generic
  browser process no longer claims the audio of a PWA or of another profile;
  ambiguous streams are left unassigned instead of exposing unrelated
  applications' audio controls. Independent Electron applications still match
  their own audio process.
- A paused application stops counting as playing even while it keeps its audio
  connection open. Playback status and output activity hide paused streams;
  without player status, brief silence is tolerated for about one second. The
  "Audio playing from tasks" guide text in English, Simplified Chinese and
  Traditional Chinese describes the new matching and pause rules.
- A dock that falls back to another screen at startup keeps its configured
  preferred screen, so it returns there instead of staying on the fallback.
- A popup whose size is odd is centered on its parent without the one-pixel
  offset that the corrected integer-division step used to produce, including
  at negative global coordinates.

### Changed
- Importing a layout whose name is already in use now resolves the collision
  through one shared naming helper, so an import cannot silently overwrite or
  duplicate an existing layout name. The check is covered by an autotest.
- Code quality: the deep QML lint baseline was refreshed for the audio rewrite
  (244 files, 7,014 visible occurrences); no category was promoted and no
  warning was suppressed.

## [v1.3.2] - 2026-11-13

This release adds the dock appearance options requested in
[#70](https://github.com/ruizhi-lab/latte-dock-ng/issues/70). Modern docks
still show macOS-style dots by default; the indicator shape is now a choice
instead of a fixed part of the Modern style.

### Added
- Indicators, Effects → Indicators: "Use Modern dot indicators" keeps the
  macOS-style dots of Modern docks by default and can be disabled to choose Line
  or Dots independently of the dock style. The option is shown but disabled in
  Classic docks, which always use the saved Line/Dots choice. Existing docks
  keep the previous behavior, so nothing changes until the option is switched
  off. The choice is stored in the indicator configuration
  (`modernDotPreset`).
- Indicators, Effects → Indicators: "Use application icon colors" colors a
  task's indicator with the dominant color of its application icon, adjusted for
  background contrast. Select Line to get a colored underline. Disabled by
  default; applets keep palette colors because they have no task icon.
- Appearance → Colors: per-dock custom background color with an optional day and
  night color switched by local time (defaults 07:00 and 19:00). Intervals can
  cross midnight; disabling the schedule keeps the day color. Text contrast
  follows the chosen color. Window-derived palettes and the Plasma palette of
  expanded applets keep priority, and opacity remains a separate setting.
- Appearance → Margins: "Gap from maximized windows (px)", 0–128 pixels,
  reserve a gap between maximized windows and an always-visible dock. It adds to
  any mirrored floating gap and does not apply to auto-hide modes.
- Appearance: custom background opacity is no longer clamped.

### Fixed
- Modern docks on a vertical screen edge no longer lose their floating gap and
  touch the screen; the metrics-owned floating gap is used on every edge.
- Edit Dock → Restore Preset restores Behavior, Appearance, Effects and Tasks
  from the shipped Default Dock template and the configuration schemas while
  keeping the selected style, screen, edge, launchers and widgets, including the
  task and indicator defaults. Previously a restored dock could keep edited
  values.
- Indicator option pages show the current dock style after a live Dock Style
  change instead of a cached value.

### Changed
- Color buttons in the dock editor are sized from their content with the native
  style padding.
- The dock appearance, preset, window-gap and indicator strings are translated
  for the shipped interface locales, and the English, Simplified Chinese and
  Traditional Chinese guides describe the new options.
- Code quality: clang-tidy Band A checks and further source-contract gates are
  enforced in CI; no behavior change is intended.

## [v1.3.0] - 2026-11-05

This release fixes the logout and quit paths, the Layouts editor's Apply and
the edit-mode menus, and adds a large lifetime and code-quality pass that is
not meant to change behavior.

### Added
- Preferences → Behavior: the option "Press and Hold ⌘ to show shortcuts
  badges" works on Wayland. Holding the Meta key for about a second shows the
  hidden docks and the shortcut badges of their tasks and widgets. It is off by
  default because Plasma's own launcher also opens when Meta is released with
  its default shortcut. The choice is stored under a new key; the old key
  recorded no choice and is dropped.

### Fixed
- Logout, shutdown and reboot no longer hold KWin's window-close step ("The
  following applications did not close: Latte Dock NG"). KWin waits for every
  toplevel but never asks a panel-role window to close, and the screen-edge and
  floating-gap helper windows of a hidden dock stayed mapped. A confirmed logout
  now removes them together with the views. The dock stays until the logout
  completes, so "Cancel Logout" leaves a working dock; a cancel restores the
  views and their helper windows. The end of the logout is taken from ksmserver
  and plasma-shutdown instead of from other applications' windows. Based on
  PR #66 by VerrPower.
- Fix a crash on quit when no color scheme can be found, as for a new account
  without `kdeglobals` and the default Plasma theme. The dock now falls back to
  the BreezeLight scheme.
- Quitting from the dock menu, the settings window or D-Bus could leave an
  invisible `latte-dock-ng` process behind.
- Layouts editor, Apply: renaming several layouts at once (chains and swaps) no
  longer gives two rows the same file, and a renamed locked layout stays locked.
  Every file move is checked and the temporary directory now lives next to the
  layouts instead of in `/tmp`, so a full `/tmp` cannot leave the editor and the
  files disagreeing. A layout that cannot be saved, renamed or moved back keeps
  its name and file, and the message says where the file is.
- Layout locks follow the owner write permission of the layout file, so locking
  and unlocking also work with Qt 6.11 and when the dock runs as root.
- Edit mode: right-clicking a task or a dock opens the dock menu again (Move
  Dock To Layout, Export Dock as Template, Remove Dock and Show Alternatives).
- Show Alternatives… works on Plasma 6.5 to 6.7, where the shared dialog could
  not load. Removing a dock while its dialog is open no longer touches a
  destroyed view.
- Indicators: the options of the selected indicator are shown after switching
  styles and back, the built-in indicators stay registered when a user-local
  override is removed, and indicators downloaded with "Get New Indicators"
  survive install, upgrade and uninstall.
- Icon smoothing changes now reach the QML bindings that depend on them.
- Callbacks whose owner is destroyed first no longer run on freed memory: every
  connection and timer callback names the object that bounds its lifetime.
  A temporary string builder in the Plasma config path code dangled on Qt 6.4.

### Changed
- The dock no longer polls ksmserver and KWin for the whole session, and
  original-color icons refresh on the applet's icon signal instead of a timer.
  On an idle desktop the main thread woke 16 times and the D-Bus thread 8 times
  per second before; now about 0.15 and 0.
- Builds against Plasma 6.8 and Qt 6.11 without warnings on GCC and Clang, and
  still on the Debian 13 floor (Qt 6.8, KDE Frameworks 6.13, Plasma 6.3).
  Plasma 6.8 raised the `libPlasma` soname from 7 to 8 (issue #67): packages
  linked against the old soname block the Plasma upgrade, so Plasma 6.8 systems
  need packages built from this release.
- Code quality: 49 clazy checks are enforced in CI and their findings are fixed
  (container copies, range-loop detaches, signal and slot signatures, includes).
  No behavior change is intended.

### Build
- Fedora verification and packaging use Fedora 45; the Fedora image also works
  with the dnf5 repository layout of Fedora 45.
- CI installs the KDE Neon packages through a retry that refreshes the package
  indexes, falls back to the Neon origin host, and retries the Mageia Cauldron
  mirror failures.

### Tests
- Add `scripts/test-logout-simulation.py`, which runs a logout in a nested
  headless KWin with a fake ksmserver and plasma-shutdown: it checks that
  a confirmed logout hides every dock window, that KWin's close step does not
  wait for the dock, that a cancel restores the windows and that a completed
  logout and SIGTERM quit cleanly.
- Add shutdown monitor, color scheme, layout lock, Apply file move, indicator
  registry, source-contract and CI retry tests.

### Notes
- Help review: the only user-visible setting added since v1.2.62 is the Meta
  hold option, which the English, Simplified Chinese and Traditional Chinese
  guides describe. No other setting label, default or dialog changed. UI
  languages without a translated guide continue to show the English guide.
- The logout change was verified with the simulation on KWin 6.3.6, 6.7.5 and
  6.8.2 and with the unit and contract tests, not with a real desktop logout.

## [v1.2.62] - 2026-10-21

### Added
- Add an offline user guide under Configure Latte → Help, with a left-hand
  table of contents, a dropdown language selector, and complete English,
  Simplified Chinese and Traditional Chinese pages. Other UI languages fall
  back to the English guide.
- Document dock settings, layout and screen dialogs, copy/clone behavior and
  Advanced-mode visibility, and add handbook, help-menu and language coverage
  tests.
- Add a release gate requiring help documentation review before publication.

### Fixed
- Preserve applet configuration, locked-zoom and icon-color preferences when
  docks and clones are restored. Changes that arrive before a clone's applet
  configuration map is ready are now replayed instead of being lost.

### Tests
- Add handbook lookup, document structure, language fallback and help-menu QML
  tests.
- Cover clone applet-preference restoration and partial-discovery behavior.

## [v1.2.61] - 2026-10-18

### Fixed
- Keep task hover previews on the correct display before their first show.
- Restore visible task hover effects and wheel/edge scrolling when the task list
  overflows, including in modern docks.

### Tests
- Add regression coverage for preview output selection, overflowing task view
  sizing, hover-edge scrolling, and wheel routing through the containment.

## [v1.2.59] - 2026-10-12

### Fixed
- Match Plasma Panel behavior by hiding the Global Menu applet when its native
  menu model is hidden, and release its dock slot when no menu is available.
- Reserve native menu sizes and reflow neighbouring applets immediately when
  the active window changes, avoiding delayed overlap during menu transitions.

### Tests
- Cover native Global Menu sizing, hidden-state handling, and synchronous
  neighbour reflow in the QML smoke and source-contract tests.

## [v1.2.55] - 2026-10-04

### Fixed
- Restore original icon-theme colors for compact widgets such as Kicker and
  Application Dashboard, whose icon can remain unchanged in the applet's
  native representation after the context-menu option is enabled.

### Tests
- Add regression guards for configuration-bound widget icons, live backend icon
  updates, and returning to native rendering when the option is disabled.

## [v1.2.54] - 2026-10-02

### Changed
- Modernize Qt 6 signal parameter syntax and C++20 usage while preserving the
  existing interaction behavior.

### Fixed
- Prevent task preview callbacks from using a task delegate after it has been
  removed or destroyed.

### Tests
- Add runtime QML coverage for ComboBox and ScrollArea wheel behavior.
- Validate GCC and Clang builds and autotests, plus Fedora and Debian 13 desktop
  retests.

## [v1.2.53] - 2026-10-01

### Fixed
- Run qmllint baseline test helpers with the active Python interpreter so tests work in isolated Nix build environments.

## [v1.2.52] - 2026-10-01

### Added
- Add reproducible CMake build/test presets and stricter compiler, QML, static-analysis, and sanitizer checks for contributors.
- Add explicit Nix test and development-shell outputs.

### Changed
- Avoid redundant task-hint work for title-only window updates, icon raster reloads when the effective raster size is unchanged, and task edit-state polling.

### Fixed
- Reap the isolated preview helper during dock shutdown and normalize Plasma resource icon URLs for QML consumers.

### Tests
- Expand production-behavior and lifecycle coverage across GCC/Clang and Debian 13.7, with Fedora and Debian desktop retests.
- Validate the CMake 3.20 floor and the Debian 13.7 CMake 3.31.6 toolchain.

## [v1.2.51] - 2026-09-22

### Fixed
- Keep full-length Latte backgrounds across Plasma panels while placing the
  overlapping Plasma panel above Latte and moving aligned Latte content clear
  of the panel. Panel geometry and stacking follow KWin's live per-output
  state, including multi-monitor layouts.
- Defer task removal animations until geometry bindings have finished,
  preventing ParabolicItem and TaskItem binding loops while preserving the
  established background thickness, zoom, and removal effects.
- Guard touching-state bindings while a view's screen geometry or visibility
  state is being cleared during teardown.

### Tests
- Add geometry, live KWin tracker, and executable QML removal regression tests,
  covering both orientations, immediate and animated removal, separators,
  repeated requests, and destruction before a scheduled removal starts.
- Protect the task background thickness contract and view teardown bindings
  with focused source-contract checks.
- GCC and Clang autotest suites pass all 43 registered tests.

## [v1.2.50] - 2026-09-21

### Fixed
- Preserve the theme default panel shadow when changing the custom background radius.
- Prevent incomplete theme shadow assets from causing invalid image scans or crashes.
- Keep Debian testing package builds and Ubuntu-derived `.deb` installation checks aligned.

### Tests
- Add GCC and Clang coverage for the panel shadow selection matrix and incomplete theme assets.

## [v1.2.49] - 2026-09-18

### Added
- Add Wayland task window highlighting through KWin's HighlightWindow effect.
- Restore Present Windows for grouped tasks through KWin WindowView.
- Add isolated Wayland window previews that follow the hovered task icon.

### Fixed
- Restore the original Latte Dock application icon artwork.
- Make task hover preview and highlight actions follow the visual hover state.
- Declare the Plasma core QML dependency required by LatteCore dialog metadata.
- Remove the preview helper's obsolete X11 positioning fallback.

### Tests
- Add GCC and Clang coverage for Wayland window effects and QML source contracts.

## [v1.2.48] - 2026-09-15

### Fixed
- Restore task title tooltips after the anchoring and theme-following changes,
  keeping them aligned with the hovered icon during parabolic zoom (issue #57).
- Make the title-tooltip setting consistent across primary and secondary docks;
  disabling it now closes every task tooltip, including the last one shown.

### Changed
- Task tooltips now use per-task Qt Quick Controls objects. This avoids the
  attached tooltip singleton retaining a stale popup on another task.
- Consolidate the repository's AI coding rules, architecture constraints and
  release workflow in `AGENTS.md`.

### Tests
- Add source-contract coverage for tooltip ownership, setting synchronization
  and hovered visual state.
- GCC and Clang autotest suites pass all 40 registered tests.

## [v1.2.47] - 2026-09-04

### Added
- Add a generic per-widget `Use Icon Theme Colors` context-menu option for
  displaying the icon theme's original colors instead of Latte's colorization.
- Add a safe image fallback for widgets without a discoverable compact icon,
  including dynamic state refresh for volume and brightness widgets.

### Fixed
- Restore widget hover highlighting and parabolic zoom alignment when the
  original-color fallback is active.
- Keep dynamic widget states synchronized while using icon-theme colors, with
  symbolic-only themes and icons falling back without color changes.
- Clarify the Chinese translation so it explicitly describes icon-theme colors.

### Tests
- Add source-contract coverage for the generic original-color fallback,
  dynamic icon-state refresh, hover effect, zoom transform, and translations.
- GCC and Clang autotest suites pass all 40 registered tests.

## [v1.2.46] - 2026-09-03

### Fixed
- Fix a dock crash (SIGABRT) when quitting during logout, shutdown or restart:
  the cascading-menu pointer tracker connected each tracked window's
  destroyed() signal to `View::onPointerWindowDestroyed` on Enter but never
  disconnected it, so a hovered-and-left window (including the dock's own
  window) kept a live connection that fired from `~QObject`'s destroyed()
  emission against the half-destroyed View. Connections are now dropped when
  the pointer leaves a window and for every still-tracked window in the View
  destructor.
- Preserve the user's XDG autostart entry across upgrades: pre-install
  cleanup passes the new `--preserve-autostart` flag, so reinstalling over an
  existing installation no longer removes the user's autostart preference.

### Tests
- Source-contract tests lock the pointer-window connection lifecycle on
  pointer Leave and in the View destructor.
- GCC and Clang autotest suites pass all 40 registered tests.

## [v1.2.45] - 2026-08-30

### Fixed
- Use the versioned `latte-dock-ng` icon name consistently in the application
  desktop entry, kicker action, and application window so updated shortcuts
  load the current artwork instead of a cached legacy icon.
- Fix the SVG icon wrappers to reference the PNG companion installed beside
  them, allowing KDE icon themes to render the new artwork correctly.

### Tests
- CMake build and the full registered autotest suite pass.

## [v1.2.44] - 2026-08-30

### Added
- Add opt-in per-window dots for grouped task indicators, showing up to four
  individual windows and an additional dot for remaining windows.
- Add the updated Latte application icon.

### Fixed
- Keep classic and modern indicator styles consistent when grouped-window
  options are enabled, including line width and active-window behavior.
- Restore the dock editor header settings context and keep indicator settings
  controls aligned with the desktop theme.
- Remove duplicate grouped-indicator properties from task items.

### Tests
- GCC and Clang autotest suites pass all 40 registered tests.
- QML lint passes without errors.

## [v1.2.43] - 2026-08-29

### Fixed
- Fix Qt 6 QML plugin loading on Unix installations by using the
  conventional `lib` prefix expected by the QML plugin loader for the core,
  containment, and tasks modules.
- Register Latte QML value types with valid lowercase names, preventing
  `Types` registration errors that could leave the dock invisible after a
  distribution package installation.

### Tests
- GCC and Clang builds complete successfully.
- GCC and Clang autotest suites pass all 40 registered tests.
- Runtime verification passes using the installed user build without
  development QML path overrides.
- NixOS package and flake metadata are kept in sync with the release version
  and supported Plasma baseline.
- The release workflow validates the NixOS flake with `nix flake check` and
  `nix build` before publishing release artifacts.

## [v1.2.42] - 2026-08-29

### Fixed
- XDG autostart is now the single source of truth (PR #50): the internal
  ensureAutostart flag is removed, so a normal dock start never changes the
  autostart state. Enabling autostart creates the desktop entry or sets
  Hidden=false, disabling sets Hidden=true; the Preferences dialog, CLI and
  DBus all use the same XDG state. Previously disabling could leave the active
  desktop entry untouched, while enabling could overwrite Hidden=true set by
  KDE.
- The configuration controls restored after the QML review regressions: the
  leftover maxlength debug ruler (Ruler/RulerMouseArea) and the stale qmllint
  backlog plan are removed, and the canvas configuration controls
  (MarginsArea, SettingsOverlay, HeaderSettings, CustomIndicatorButton) work
  again.

### Build & Toolchain
- CMake baseline modernized to 3.20 / C++20: the deprecated implicit capture
  of `this` via `[=]` is removed and `add_compile_options()` replaces the
  global CMAKE_CXX_FLAGS append.
- All three C++ QML plugin modules (org.kde.latte.core,
  org.kde.latte.private.containment, org.kde.latte.private.tasks) migrate from
  hand-written QQmlExtensionPlugin + qmldir to `qt_add_qml_module`: the
  generated qmldir and plugin are installed into both QML install roots, and
  the Types Q_GADGET / QObject types register declaratively via
  QML_NAMED_ELEMENT.
- plugins.qmltypes is installed next to each generated qmldir so qmllint and
  Qt Creator can resolve the latte types; a new type-resolution deep lint
  (scripts/qmllint-deep.sh) runs in CI against the freshly built modules.
- New scripts/qmllint.sh syntax gate lints every git-tracked QML file and runs
  as a dedicated `qml-lint` CI job; astyle is replaced by a clang-format
  configuration.
- The plugin-registration smoke tests no longer compile the removed plugin
  classes: they stage the generated qmldir + plugin .so into a temporary
  import path and resolve the types through a real QML engine, fixing the
  false-positive local pass (the engine silently fell back to the system
  latte-dock module).
- default.nix version is kept in lockstep with CMakeLists (was stuck at
  1.2.21).

### QML modernization
- Unversioned Qt module imports (QtQuick, QtQuick.Controls, Layouts, ...)
  across all 229 tracked QML files - strict 1:1 rewrite, no behavior change.
- Unversioned org.kde.* imports across 182 QML files (505 lines), dropping the
  Qt5-style version mix inherited from upstream.

### i18n
- Shared LatteComponents QML strings (CheckBox, TextField, BadgeText) are now
  extracted into latte-dock.pot (they were previously in no catalog), and the
  separator plasmoid strings into plasma_applet_org.kde.latte.separator.pot.

### Tests
- New direct tests for the shared XDG autostart implementation
  (autostartlogictest).
- New source-contract tests cover the qt_add_qml_module registration,
  singleton construction through the engine, and the unversioned abilities
  import.
- GCC and Clang autotest suites pass all 40 registered tests.

## [v1.2.41] - 2026-08-23

### Performance
- Reduce idle task hover work when window previews and window highlighting
  are disabled, while preserving tooltip and task auto-scroll behavior.
- Reduce repeated task, PulseAudio, layout-import, and headless desktop
  integration work across the dock's active and startup paths.

### Tests
- Add a source-contract autotest covering the inactive preview hover guard.
- GCC and Clang autotest suites pass all 39 registered tests.

## [v1.2.40] - 2026-08-21

### Fixed
- The separator at the tasks/widgets boundary no longer jitters or
  oscillates when the pointer rests or moves across it (macOS-style fixed
  divider).  At the boundary the top-most neighbour (e.g. an external widget
  drawing above the tasks) can briefly own the junction, zoom the adjacent
  task and then be pushed away by the resulting layout growth; its onExited
  nullifies the current item immediately, so the parabolic restore timer now
  keeps a 150 ms grace period that lets the task now covering the cursor
  re-enter and cancel the zoom clear instead of producing a visible blip.
- The separator line renders tight at its boundary slot: the content
  container now uses the separator's preferred length (falling back to
  `separatorLength` when the applet has not resolved `Layout.preferredWidth`
  yet, which is always the case for freshly added separators) instead of
  overflowing a full icon-sized slot into the neighbouring applets.  This
  also fixes a freshly added separator being invisible.
- The Trash widget now keeps its original full-color icon by default in
  every dock configuration (issue #44): newly added trash applets are
  automatically added to `userBlocksColorizingApplets`, and older layouts
  get a one-time migration (`trashKeepOriginalColorsDefaulted`) that marks
  every present trash widget, after which explicit user toggles are never
  overwritten again.

### Tests
- New source-contract tests lock the separator content-container fallback
  (`separatorContentContainerStaysTightWithFallback`), the restore-timer
  grace period that prevents the boundary zoom blip
  (`restoreZoomTimerGracePeriodPreventsBoundaryBlip`), and the Trash
  keep-original-colors default + migration
  (`trashKeepOriginalColorsDefaultsToCheckedForAllConfigs`).

## [v1.2.39] - 2026-08-21

### Fixed
- The bounce-induced zoom freeze (issue #42) is fixed: parabolic scale
  broadcasts are now addressed through `effectiveIndex` (`index >= 0 ? index :
  taskItem.lastValidIndex`), so a delegate kept alive by `ListView.delayRemove`
  during a launcher->window conversion (index -1) keeps tracking the pointer
  instead of being frozen at its old zoom or pinned to zoom level 1 by the
  clear broadcast; outgoing broadcasts use the same effective index, removing
  out-of-bounds addresses like -1/-2.
- Icon scaling no longer behaves abnormally when the pointer moves into the
  dock and over other icons while the parabolic zoom animation is still
  running (issue #40): the zoom gate in `ParabolicEventsArea.onParabolicMove`
  was removed, so the parabolic effect keeps updating during the zoom-in
  animation and the `Behavior on zoom` in ParabolicItem animates smoothly
  toward the new target.
- Zoom restore is delegated to the `Behavior on zoom`: `slotClearZoom` only
  sets the target value (`parabolicItem.zoom = 1`) and the Behavior animates
  toward it, avoiding jarring jumps when prior animations have not finished.
- A window without launcher identity (an app that ships no .desktop file,
  e.g. a bare window with empty AppId) no longer renders as a phantom
  separator line at the right end of the dock: the separator placeholder
  is now applied only to launcher-type entries whose URL is still being
  resolved asynchronously, never to plain windows or startup items.
  Previously such a window stayed thin (separator-like) forever, and
  "Remove Right/Left Separator" could not get rid of it — the phantom had
  an empty launcher URL, so removing it through the launcher list was a
  silent no-op that still reported success.
- The launcher-local separator removal path now refuses entries with an
  empty launcher URL, so a task that merely looks like a separator can
  never be "removed" without actually changing the launcher list.
- The Trash widget now has a "Keep Original Icon Colors" option in its
  context menu (issue #44): when enabled, Latte strips the "-symbolic"
  suffix from the applet's icon so the full-color icon from the icon theme
  shows, while the empty/full trash icon keeps switching; disabling the
  toggle restores the original icon immediately. Scoped to the Trash widget
  because other applets (launchers) render monochrome through their own
  color masks that this cannot override.
- Translations are synced with the source after the Dock/Panel -> Dock
  migration: ~25 strings in latte-dock and the containment-actions context
  menu silently fell back to English in every language because the po files
  were never regenerated. Msgids are realigned and several user-facing
  strings wrongly marked `notr="true"` in the Qt Designer dialogs (Thickness
  margin influence, Export Template, New, Remove, Import..., Export...) are
  translatable again.

### Tests
- New source-contract tests lock the `effectiveIndex` fallback in
  `ParabolicEventsArea` and the Behavior-driven zoom restore path
  (`zoomRestoreDelegatedToBehaviorAnimation`).
- New source-contract tests lock the empty-URL guard in the separator
  removal path, the isSeparator window/startup exclusion, and the context
  menu routing through the guarded launcher-local removal.
- New source-contract tests lock the "Keep Original Icon Colors" menu wiring
  and the Trash-only icon override path.
- New source-contract tests lock the Qt Designer notr fixes, the absence of
  stale Dock/Panel msgids across all po domains, and that the translation
  Messages.sh scripts reference only existing directories.

## [v1.2.38] - 2026-08-10

### Fixed
- The Application Menu widget's menu bar (and its cascading submenus) no
  longer closes the moment the pointer reaches a submenu: the dock no longer
  reconfigures its window flags / plasma shell surface while the widget
  reports NeedsAttentionStatus (issue #36).  The first-level menu now stays
  open on pointer-leave — matching the official panel behaviour — and closes
  on click-outside.
- Cascading submenus (e.g. kicker) no longer stay stuck open after the
  pointer leaves them: the dock closes the submenu tree event-driven when
  the pointer leaves the menu windows (kicker's own close timer is broken by
  its submenu window stealing the keyboard focus, so the close is driven
  from the dock instead, using Enter/Leave events rather than the stale
  Wayland cursor position).
- A crash (segfault) while interacting with a cascading menu is fixed:
  destroyed popup/menu windows are removed from the pointer tracker so the
  deferred close check never dereferences a dangling pointer.

### Tests
- New source-contract tests lock the NeedsAttentionStatus window handling,
  the hideOnWindowDeactivate default, the event-driven submenu close, and
  the dangling-pointer guard.

## [v1.2.37] - 2026-08-05

### Fixed
- The animation speed setting (Effects > Animations, x1/x2/x3) is now
  actually perceptible: the containment maps x1/x2/x3 to 1x/2x/3x
  animation durations matching the plasmoid's standalone semantics, and
  the inverted EffectsConfig buttons were corrected (issue #39).
- Transparent icons (e.g. the Colloid theme) no longer show a ghost of
  the original-size icon while a widget zooms: the applet drop shadow
  now fades out smoothly during the zoom instead of rendering a
  duplicated copy behind the scaled applet (issue #38).
- Widgets whose zoom is disabled no longer participate in the parabolic
  wave, so the task icon at the widget boundary restores its size
  immediately when the mouse leaves.
- Release builds no longer emit an unused-variable warning in the debug
  message filter.

### Added
- New "Zoom widgets on hovering" option (Behavior > Items): when
  disabled, external widgets keep their original size on hover so their
  icons stay sharp, while task icons and launchers still zoom.
- The default layout templates no longer include the mail (Thunderbird)
  launcher.

### Changed
- The durationTime config default is now x1 (normal) instead of x2.

### Tests
- New source-contract tests cover the animation speed mapping, the
  EffectsConfig button values, the applet shadow fade, the widget-zoom
  option scope, and the default template launchers.

## [v1.2.36] - 2026-08-02

### Fixed
- Autostart no longer breaks silently when the XDG autostart desktop
  file disappears (e.g. removed by a package uninstall, depclean or a
  failed update): startup now restores it and logs a warning instead of
  leaving the dock unlaunched on every login.
- Autostart updates are staged: the replacement file is copied next to
  the working entry and swapped in only after a successful copy, so a
  failed copy can never delete the existing entry.
- Autostart failures (missing system desktop file, failed copy) now log
  warnings instead of failing silently.

### Tests
- New importer-logic and source-contract tests cover the autostart
  self-heal and staged-update behavior.

## [v1.2.35] - 2026-08-02

### Fixed
- Fixed logout, reboot and shutdown hanging on Plasma 6.7: KWin's
  session shutdown waits for every xdg_toplevel window to close, and the
  dock views ignored the compositor close request until the
  session-ending flag was set. The views are now unmapped as soon as the
  logout is announced and restored if the user cancels.
- Filtered cosmetic Plasma theme SVG warnings from the debug log.
- Mirrored system Kirigami template qmldir files in the KNS compat
  overrides.

### Build
- CI now builds and runs the full autotest suite (ctest) on every push,
  pull request and release tag.
- The Debian 13 (trixie) deb now carries the `+deb13u1` revision marker,
  per the Debian convention for stable-specific builds; the testing/sid
  build keeps the plain `-1` name.
- Documented the two deb variants in the README and installation docs.

## [v1.2.34] - 2026-08-01

### Fixed
- Lowered the minimum Plasma version from 6.5.0 to 6.3.0; Plasma 6.3
  (Debian 13 trixie) is now verified as the minimum supported version,
  development happens on Plasma 6.5+ / Qt 6.11.
- Fixed dock indicators disappearing on Plasma 6.3: the
  org.kde.plasma.plasmoid QML module is only registered lazily by
  PlasmaQuick on that version, so indicator components are now created on
  first access instead of at View construction.
- Fixed the latte_indicator package structure plugin shipping without
  embedded metadata on Qt 6.8 (moc macro expansion through the compat
  forwarding header), which made KPackage unable to resolve the
  "Latte/Indicator" structure.
- Fixed KNS dialog compatibility overrides never being created on
  Kirigami 6.12+ where org.kde.kirigami.controls was merged into the
  main module.
- Added infinite-loop and recursion guards across the codebase; made the
  guards regression-safe and repaired distro install contracts.
- Restored synchronous deletion in layout unload paths; added contracts
  keeping the behavior stable.
- Restored KDE compiler enforcement (-Wall, QT_NO_CAST_*, QT_NO_KEYWORDS)
  and fixed all norm violations; both GCC and Clang build warning-free.
- Fixed the latte-dock icon reference to the name installed by ECM.
- Removed a set-but-unused variable that triggered -Wunused-but-set-variable.

### Changed
- Concurrent parabolic zoom and launcher bounce animation.
- Bounce animation replaced with a parabolic bounce.

### Build
- The release .deb is now built on Debian 13 (trixie) with
  dpkg-shlibdeps versioned dependencies, so the package installs on
  Debian 13 stable, testing, sid and Ubuntu 26.04+.
- Linked Qt6::Quick in toolsunittest so tests build on distros with
  arch-triplet Qt header layouts.

### Test
- Added contract tests for the infinite-loop guard follow-ups and the
  layout unload deletion behavior; registered the plasmoid module stub
  for the smoke tests on Plasma 6.3; forced KConfigGui linkage in
  schemecolorsunittest for --as-needed linkers. Full ctest suite passes
  on Plasma 6.3 (Debian 13) and Plasma 6.5+ with both GCC and Clang.

## [v1.2.17] - 2026-06-28

### Fixed
- Fixed third-party clocks (e.g. Colorful Digital Clock) still overflowing
  after the v1.2.16 cap increase.  Clock detection now matches any plugin
  name containing "clock" (excluding "analogclock") instead of only
  "digitalclock".  The natural-width cap is further increased from 5× to
  8× maxIconSize for the widest clock representations.
- Added signal-driven slot width updates via onImplicitWidthChanged and
  onChildrenRectChanged so the slot resizes immediately when clock text
  content changes (no more 2 s polling delay).
- Added a height cap (3× maxIconSize) to guard against runaway compact
  representation heights (e.g. h=1352 from Colorful Digital Clock).
- Fixed "Unable to assign [undefined] to int" startup warning from
  MyView.qml:37 with a safeInt() helper.

### Test
- Added 15 boundary regression tests covering previously untested
  special-cased logic: indicator factory builtin exclusion, wayland
  window whitelist, context menu wiring, layout manager cleanup,
  separator plugin constants, export model applet list, latte package
  branching, indicator type remapping, message suppression, internal
  view splitter guards, fallback tracked windows, constraint hints,
  launcher/drag-drop detection, plasmoid wheel bypass, and compact
  applet fallback sizing.  Test suite: 61 → 76.

## [v1.2.16] - 2026-06-28

### Fixed
- Fixed digital clock widget overflowing past the dock edge and overlapping
  neighboring icons when using long date formats.  The natural-width cap was
  increased from 3× to 5× maxIconSize to accommodate formats like "Saturday,
  June 27, 2026 10:30 AM".
- Fixed "Unable to assign [undefined] to int" startup warning from
  MyView.qml:37.  Added a safeInt() helper that validates bridge-host
  property values before assignment, preventing undefined from reaching
  int-typed properties during initialization and bridge transitions.
- Guarded LayerShellQt::Window::setScreen with CMake feature detection to
  prevent build failures when the LayerShellQt version lacks the method.

### Test
- Added 60+ source contract regression tests covering widget-specific
  special handling: digital clock sizing, middle-click close active window,
  auto-pin on drag, scroll minimize/unmaximize, system tray guards, volume
  and application menu popup sizing, clipboard/digital-clock error
  suppression, applet insertion boundaries, separator/spacer detection,
  and MyView int property guard.

## [v1.2.15] - 2026-06-27

### Fixed
- Fixed systemsettings and other KDE applications crashing on startup due to KNS compat QML import paths leaking into child processes via environment variables. All QML and plugin import paths are now engine-scoped using `addImportPath()` and `addLibraryPath()` instead of `qputenv()`.
- Fixed `uninstall.sh` to clean up KNS compat QML overrides from both old (`~/.local/lib*/qt6/qml/`) and new private paths during uninstall.

## [v1.2.14] - 2026-06-26

### Fixed
- Fixed middle-click close active window not working on empty dock areas.
- Fixed scroll-down minimize not working for ScrollToggleMinimized action.
- Fixed auto-pin when dragging non-pinned tasks into launcher area.
- Fixed drag-and-drop icon reordering stability and visual feedback.

## [v1.2.13] - 2026-06-26

### Fixed
- Fixed KNS dialog compatibility QML overrides being written to Qt's global user QML path (`~/.local/lib*/qt6/qml/`), which could crash incompatible KDE applications like systemsettings on startup.
- Fixed `uninstall.sh` to clean up KNS compat overrides from both old (global QML) and new (private) paths during uninstall.

## [v1.2.12] - 2026-06-25

### Fixed
- Fixed widget hide/show synchronization across all screens during removal and undo.
- Fixed Plasma panel overlap for vertical docks on multi-screen Wayland setups.

## [v1.2.11] - 2026-06-23

### Fixed
- Fixed all-screens dock synchronization for widget removal, widget add, drag-and-drop widget placement, applet ordering, and launcher/menu-backed applets.
- Fixed Wayland always-visible dock strut reservations so cloned docks reserve space on their own screen instead of affecting the primary screen.
- Refined session shutdown handling so Latte quits after committed shutdown blockers close while still surviving cancelled logout attempts.
- Fixed duplicate instance handling to exit cleanly with return 0 instead of calling qGuiApp->exit(), and moved SharedQmlEngine creation after the single-instance guard to avoid unnecessary teardown.

## [v1.2.10] - 2026-06-21

### Fixed
- Session shutdown handling now stays alive when logout is cancelled while still quitting cleanly after blocking windows close during committed shutdown.
- Modern dock background shadows now default to the same compact 6px effect as explicitly setting Appearance > Background > Shadow to 6px.

## [v1.2.9] - 2026-06-19

### Fixed
- Task icons now refresh immediately when the system icon theme changes, including switching back to the default Breeze icon theme.
- Audio stream badges now scale with task icon zoom while preserving their relative position.

## [v1.1.26] - 2026-06-14

### Fixed
- Analog clock widget no longer produces extra empty space on both sides when added to the dock. The clock was incorrectly classified as a text-heavy applet alongside the digital clock, causing an oversized slot allocation.

### Changed
- Wrap global-scope classes in namespace Latte to prevent symbol collisions
- Replace string-based SIGNAL()/SLOT() macros with type-safe &Class::method syntax
- Add override keyword to 46 virtual destructors for compiler-enforced signature checking
- Replace [&] lambda captures with [this] in connect callbacks to prevent dangling references
- Replace C-style casts with static_cast<> for type safety
- Centralize scattered plugin name strings into shared app/pluginids.h header
- Add required keyword to critical QML properties for clear runtime errors
- Create Constants.qml documenting shared visual-proportion values
- Replace const T return-by-value with T to enable move semantics in GenericTable
- Use concrete QML types (point, Instantiator) instead of var where applicable


## [v1.1.23] - 2026-06-13

### Fixed
- Volume widget and systray volume icon no longer show incorrect muted state when first added to a dock. PulseAudio output device subscription is primed at startup and a repeating safety timer forces plasma-pa's PreferredDevice to read the initial default sink state.
- Updating/reinstalling no longer silently deletes user custom dock configurations. The pre-clean step now preserves `~/.config/latte/` and saved layouts unless `--purge-user-data` is explicitly passed.

## [v1.1.22] - 2026-06-13

### Fixed
- Volume widget and systray volume icon no longer show incorrect muted state when first added after a cold system boot. PulseAudio output device (SinkModel) subscription is now primed at startup alongside the existing stream subscription.

## [v1.1.21] - 2026-06-13

### Added
- Automatic QML disk cache clearing on version change, preventing stale compiled QML from masking fixes after upgrades.

### Fixed
- Default background thickness in new docks now correctly defaults to 6% (was 10% due to stale template values).

### Changed
- Project license upgraded from GPL-2.0-or-later to GPL-3.0-or-later.

## [v1.1.20] - 2026-06-13

### Fixed
- Eliminated binding loop on `inNormalState` property in visibility controller.
- Prevented false muted icon when no audio stream exists.

## [v1.1.19] - 2026-06-13

### Changed
- Moved taskmanager fallback QML module from `org.kde.plasma.private.taskmanager` to `org.kde.latte.compat.taskmanager`, so latte no longer installs or removes files in Plasma's namespace.
- Removed dead `TaskManagerApplet` import from `TaskItem.qml`.

### Fixed
- Wheel events now pass through to all external applets, not just systray.
- Wayland no longer destroys applet popups on open.
- Widget explorer now uses single-click to add widgets instead of double-click.
- External C++ plasmoids that request `fillWidth` now render correctly.
- Widget explorer places new applets before systray/tasks, not at dock end.
- Systray drag-and-drop reorder works without breaking layout.
- Suppressed benign KDE framework property override warnings and KIO teardown errors.

## [v1.0.14] - 2026-05-15

### Added
- Added the modern dock style screenshot to README.
- Added modern/classic dock style switching support with preserved parabolic animation behavior.

### Fixed
- Fixed Justify alignment for both modern and classic dock styles by removing the legacy splitter-based layout path from dock-style views.
- Fixed widget/task spacing, separator placement, widget drag ordering, and style-specific indicator behavior across classic and modern dock styles.
- Cleaned temporary debug logs after validation so startup logs stay focused on actionable warnings/errors.

## [v1.0.8] - 2026-05-04

### Fixed
- Refined task icon highlight behavior to avoid stale clicked-highlight regression while preserving hover feedback behavior.
- Improved task-state indicator contrast logic against panel light/dark themes, while keeping audio mute/unmute corner badge color independent.
- Fixed task drag sorting policy:
  - dragging a non-pinned running app into pinned area now auto-pins it and reorders into the target position;
  - dragging a pinned launcher into non-pinned area remains blocked.

## [v1.0.6] - 2026-05-03

### Fixed
- Fixed mixed install/runtime import-path regression: system installs no longer force-load `~/.local` Qt6 QML paths by default.
- Prevented stale user-local QML trees from overriding packaged system modules when launching `/usr/bin/latte-dock-ng`.
- Added explicit env toggles for diagnostics:
  - `LATTE_FORCE_USER_LOCAL_QML_IMPORTS=1`
  - `LATTE_DISABLE_USER_LOCAL_QML_IMPORTS=1`

## [v1.0.5] - 2026-05-03

### Fixed
- Fixed logout/session shutdown blocking by adding a reliable Wayland session-end path:
  - detect KDE session shutdown via `org.kde.ksmserver.isShuttingDown()`
  - mark fast teardown state consistently
  - quit Latte promptly when shutdown is detected.
- Fixed indicator-record removal crash path during teardown (`removeAt(-1)` guard in `Indicator::Factory::removeIndicatorRecords`).

## [v1.0.4] - 2026-05-03

### Fixed
- Fixed context-menu callback lifecycle for "More Places" to avoid stale-object warnings in `ContextMenu.qml`.
- Fixed audio badge interaction so clicking the mute indicator no longer leaves a stuck selected/highlight state.

### Changed
- Aligned the audio badge input model with Plasma 6 task-manager behavior (`HoverHandler`/`TapHandler` for click/hover state, wheel handling isolated).

## [v1.0.3] - 2026-05-03

### Added
- Added fallback app-name hover tooltip for dock task items when thin-tooltip is unavailable.
- Replaced README screenshot with the latest Latte Dock NG screenshot asset.

### Changed
- Bumped runtime/application version to `1.0.3` to keep About dialog aligned with release tag.

## [v1.0.2] - 2026-05-03

### Notes
- Baseline public release tag.
