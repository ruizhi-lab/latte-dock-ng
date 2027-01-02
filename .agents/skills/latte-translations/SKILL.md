---
name: latte-translations
description: Use when adding or updating Latte Dock NG UI translations (po/) or offline handbook pages (docs/help).
---

# Translations and offline guide

- `Classic`/`Modern`/`Custom` stay English in natural local wording, one term per
  control. Per-string English fallback over uncertain text, never a wholly English
  non-`en` guide. `<small>` English labels only `zh_CN`/`zh_TW` (omit if English).

## UI catalogs (`po/`)

Only `.po` tracked. Domains: `latte-dock` (`app/`, `shell/` settings, `declarativeimports/`
per root `Messages.sh`); `plasma_applet_org.kde.latte.containment` (`containment/`).
Use `i18n()`/`i18nc()` (not `page.i18n()`) with `// qmllint disable unqualified` on QML
i18n lines. Never blind `xgettext`/`msgmerge` on partial POTs: append non-fuzzy blocks
with `#, kde-format` and matching `msgctxt`, then run
`msgfmt --check --check-format -o /dev/null po/<code>/latte-dock.po`.

## Translation workflow

Use any suitable translation method; no local model or specific service is
required. Treat every draft (human- or model-written) as unverified: check the
locale's existing glossary, preserve placeholders and format strings, prefer
per-string English fallback when unsure, and re-run `msgfmt` after edits.

## Offline guide (`docs/help/`)

`en` plus every `po/<code>/latte-dock.po` language. Edit `en` first, then localize.
Parity/row rules: [help README](../../../docs/help/README.md) (single source).
Releases only: [help gate](../../../docs/release-workflow.md#help-documentation-gate) (that section).

## Required checks

`handbooktest`/`helpmenuqmltest` are `EXCLUDE_FROM_ALL`; preset fails on zero tests:

```bash
cmake --preset gcc-debug
cmake --build --preset gcc-debug --target handbooktest helpmenuqmltest
ctest --preset gcc-debug --no-tests=error -R 'handbookdocumenttest|handbooktest|helpmenuqmltest|releaseversiontest'
```

- QML changed: before edits on clean QML tree `bash scripts/qmllint-local-check.sh build/modernization/gcc-debug --record`,
  then after `bash scripts/qmllint-local-check.sh build/modernization/gcc-debug`
  (`"added": []`). `docs/qmllint-baseline.json` is CI-only, never edit locally.
- Keep `git status --short` limited to intended files.

## Helper script

`scripts/check_po.py` (Python stdlib, path relative to this skill dir): runs
`msgfmt --check --check-format` plus non-fuzzy placeholder checks (`%N`/`%LN`, plural-aware)
and optional `--check-english` warnings (allows `Classic`/`Modern`/`Custom`); `--strict`
fails on warnings, `--no-msgfmt` skips external msgfmt. Complements, not replaces, the
handbook gates above.
