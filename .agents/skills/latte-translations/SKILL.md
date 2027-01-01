---
name: latte-translations
description: Use when adding or updating Latte Dock NG UI translations (po/*.po) or offline helper guide pages (docs/help), especially with local LLM translation, terminology fallbacks, or before a release.
---

# Latte UI and helper translations

## Terminology and fallback

- Keep preset/coined names (`Modern`, `Classic`, `Custom`) in English; use natural
  UI words around them and one consistent term per control per locale.
- Prefer per-string English fallback over uncertain text, but never commit a
  wholly English guide under a non-English code.
- Only `zh_CN` / `zh_TW` guides keep `<small>English label</small>` after UI labels
  (omit `<small>` when label is already English).

## UI catalogs (`po/`)

- Only `.po` is tracked. Domains from root `Messages.sh`: `latte-dock` for
  `app/`, `shell/` settings, `declarativeimports/`; `plasma_applet_org.kde.latte.containment`
  for `containment/`. Use `i18n()`/`i18nc()` (never `page.i18n()`) with
  `// qmllint disable unqualified` on QML `i18n` lines.
- Never run `xgettext`/`msgmerge` blindly on partial POTs (marks fuzzy). Append
  non-fuzzy blocks (`json.dumps` strings, `#, kde-format`, `msgctxt` matching
  source) and validate touched files with `msgfmt --check --check-format -o /dev/null po/<code>/latte-dock.po`.

## Local LLM translation

- Respect user `local-model-runtimes` preflight: no stacked GPU jobs, >=1.5 GiB free
  VRAM. Use router `127.0.0.1:11437/v1/chat/completions`; never start a second
  Strata service.
- Params: `json_schema` response_format, `temperature` 0.1–0.2,
  `chat_template_kwargs: {"enable_thinking": false}`. Keep batches at ~10–15 short
  strings (40-locale single request timed out 240s and kept decoding server-side).
- Treat drafts as unverified: cross-check per-locale glossary and fall back to
  English per string when unsure; re-run `msgfmt` after edits.

## Offline guide (`docs/help/`)

- 41 locales: `en` plus every `po/<code>/latte-dock.po` code. Read
  `docs/help/README.md` and the release [help gate](../../../docs/release-workflow.md#help-documentation-gate)
  before releases and cover user-visible changes since previous tag.
- `handbookdocumenttest` (`autotests/test_handbook.py`) enforces parity with `en`:
  heading IDs & order, TOC targets, `<tr>` count, `class="group"` count,
  `<span class="advanced">` count, and `<select>` `data-lang` + `../<code>/index.html`
  links. Keep `<select>` entries intact.
- Prefer editing existing `<tr>` text without changing row/badge counts. New rows
  go at the same position in all 41 files with identical badge markup (`.advanced`
  badge only where `page.dialog.advancedLevel` gates the control). Edit `en`
  first, then localize (or per-string English fallback).
- Locate rows by global `<tr>` index computed from `en` (not "first 7 rows after
  a group", which lands on Behavior Visibility) or exact label. Only `zh_*` have
  `<small>` tags; other locales' first `<td>` is localized. Verify diffs touch only
  intended rows before running tests.

## Required checks

- Run `ctest -R 'handbookdocumenttest|handbooktest|helpmenuqmltest|releaseversiontest'`.
- Run `scripts/qmllint-local-check.sh` (must report `added: []`); never refresh
  `docs/qmllint-baseline.json` locally (CI evidence only).
- Run `git restore scripts/__pycache__` if modified and keep `git status --short`
  limited to intended files.
