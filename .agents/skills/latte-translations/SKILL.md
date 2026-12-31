---
name: latte-translations
description: Use when adding or updating Latte Dock NG UI translations (po/*.po) or offline helper guide pages (docs/help), especially with local LLM translation, terminology fallbacks, or before a release.
---

# Latte UI and helper translations

## Terminology and fallback

- Keep preset names and coined terms (e.g. `Modern`) in US English when a locale
  lacks an established term; avoid literal coinages. Use natural standard UI
  words (background, opacity, shadow, gradient) around them.
- Prefer per-string English `msgstr`/description fallback over uncertain text,
  but never commit a whole untranslated English guide under a non-English code.
- One term per control per locale. `zh_CN`/`zh_TW` guides keep
  `<small>English UI label</small>`; omit `<small>` when label is already English.

## UI catalogs (`po/`)

- Only `.po` is tracked (no `.pot`). Confirm domain via an existing `msgid`:
  root `Messages.sh` maps `app/`, `shell/` settings, `declarativeimports/` to
  `latte-dock`; `containment/` to `plasma_applet_org.kde.latte.containment.po`.
- `i18n()`/`i18nc()` only (`page.i18n()` invalid). `i18n` raises `unqualified`:
  append `// qmllint disable unqualified` on that line; access config via local
  root like `page.dockConfiguration`. Never refresh
  `docs/qmllint-baseline.json` locally (CI evidence only).
- Never blind-run `xgettext` or `msgmerge` on a partial POT (marks/overwrites
  fuzzy). Append non-fuzzy blocks via `json.dumps(s, ensure_ascii=False)` with
  `#, kde-format` matching neighbors; `msgctxt` only when source `i18nc` has one.
- Validate each touched catalog: `msgfmt --check --check-format -o /dev/null
  po/<code>/latte-dock.po`. `install.sh --user Debug` compiles `.po` to dev prefix.

## Local LLM translation

- Follow user `local-model-runtimes` preflight: no stacked GPU jobs, keep
  >=1.5 GiB free VRAM. Use router `127.0.0.1:11437/v1/chat/completions`; leave it
  to sleep on its own, never start a second Strata service.
- Params: `json_schema` response_format, `temperature` 0.1–0.2,
  `chat_template_kwargs: {"enable_thinking": false}`. Batches ~10–15 short
  strings (40-locale single request timed out 240s and kept decoding server-side).
- Drafts are unverified: check against per-locale `.po` glossaries and fall back
  per string to English when unsure; re-run `msgfmt --check` after edits.

## Offline guide (`docs/help/`)

- Every `po/<code>/latte-dock.po` locale plus `en` has a guide (41 locales). Read
  `docs/help/README.md` and `docs/release-workflow.md#help-documentation-gate`
  before releases; review every user-visible change since previous release.
- `handbookdocumenttest` (`autotests/test_handbook.py`) checks parity with `en`:
  section/heading ids & order, TOC targets, `<tr>` count, `class="group"` count,
  `<span class="advanced">` count and `<select>` `data-lang` + exact
  `../<code>/index.html` links. Keep `<select>` entries intact.
- Prefer editing existing `<tr>` text without changing row/badge counts. New
  rows go at the same relative position in all 41 files with identical badge
  markup (`Advanced` badge matches `page.dialog.advancedLevel`; basic-mode rows
  must not have `.advanced`). English first, then localize or English fallback.
- Locate rows by global `<tr>` index computed from `en` (row order is
  parity-checked) or exact label. Only `zh_*` pages have `<small>` English tags;
  other locales' first `<td>` is localized. Never take the first 7 two-cell rows
  after the first `<tr class="group">` (that is Behavior Visibility, not Items).
  Check diffs touch only intended rows before running tests.

## Required checks

- Build and run `ctest -R 'handbookdocumenttest|handbooktest|helpmenuqmltest|releaseversiontest'`
  (or full preset suites).
- `scripts/qmllint-local-check.sh` must report `added: []` and `removed: []`.
- Restore tracked `scripts/__pycache__/` (`git restore`), delete untracked test
  `.pyc` files, and verify `git status --short` has only intended files.
