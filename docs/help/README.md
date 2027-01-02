# Offline user guide

The settings windows open the installed HTML guide through
`app/settings/handbook.cpp`. Keep help in the window toolbar/footer, outside
settings tabs. Each menu opens its window’s guide section: `edit-dock` or
`configure-latte`. The `copies-and-clones` section belongs to the guide’s own
navigation, not to either window’s help menu. Its sub-anchors
(`create-independent-copy`, `create-clone`, `differences`) document how each
kind of dock is created, how it is configured afterwards and how they differ.
The `configure-latte` chapter also documents `layout-details`, `docks-dialog`,
`screens-dialog` and `context-menu-actions`, because those dialogs are opened
from the Layouts Editor and Preferences windows.

English is the fallback. Every language with a `po/<code>/latte-dock.po` catalog
has a translated guide. Simplified Chinese (`zh_CN`, including Hans) and
Traditional Chinese (`zh_TW`, including Hant and Hong Kong) follow KDE's ordered
UI language list. A language is searched across data prefixes before trying the
next language. Missing files and browser-launch failures produce translated
messages rather than silently failing.

The language switcher is a native `<select>` dropdown, not a flat row of links.
It lists every translated guide. The select uses
one inline `onchange` handler to navigate; the table of contents and all guide
links still work without scripts.

Keep every language's section IDs (and heading order), TOC targets, group rows
(`class="group"`), advanced badges (`<span class="advanced">`), option coverage,
table row (`<tr>`) counts and `<select>` `data-lang` / `../<code>/index.html` links
aligned (`handbookdocumenttest` checks these). Prefer editing existing `<tr>` text
without changing row or badge counts. New rows go at the same position in every
language file with identical badge markup (`.advanced` only where
`page.dialog.advancedLevel` gates the control). Locate rows by global `<tr>` index
computed from `en` or by exact label, never by a fixed offset after a group. Only
`zh_CN` / `zh_TW` pages use `<small>` English labels; in other locales the first
`<td>` is localized. Keep `<select>` entries intact and verify diffs touch only
intended rows. The left directory stays visible beside the option tables
and moves above the content on narrow screens. Use the actual UI labels;
Chinese pages retain the English source labels for cross-reference. Options that
need Advanced mode carry the `.advanced` badge, and each tab repeats the rule in
a short note. Update descriptions when option behavior, scope, defaults or
supported plugins change. Dock settings, widget settings, launcher sharing, layout settings and
global preferences have different scopes. Independent copies and linked clones
must remain distinct throughout the guide: an independent copy is created with
Duplicate Dock and is configured separately; a clone is created by the original
dock’s On All Screens or On All Secondary Screens mode and is configured through
its original. Use the UI terms for clones and widgets consistently within each
Chinese guide; do not mix in alternative terms or untranslated English labels
for the same control.

## Translation status

All interface languages have complete guide pages, translated from the English
source. Keep established software terminology where a suitable translation is
unavailable. Do not force literal translations for coined feature names or
key terms that lack a standard computing equivalent in a locale; use US
English for those key terms (and for full strings only when no natural local
wording is reliable). When adding an interface language, create
`docs/help/<code>/index.html` with the same section IDs, group rows, advanced
badges and table row counts, add its option to every page's selector, and run
`handbookdocumenttest`. Do not add an untranslated copy under a non-English
language code; the runtime fallback already covers missing translations.

The HTML and stylesheet are installed under `latte-dock-ng/help` in the standard
data directory. All assets and navigation are local; no network access or extra
runtime dependency is required. Interface strings remain in `latte-dock.po`.
