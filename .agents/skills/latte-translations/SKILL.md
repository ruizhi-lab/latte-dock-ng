---
name: latte-translations
description: Use when adding or updating Latte Dock NG UI translations (po/*.po) or offline helper guide pages (docs/help), especially with local LLM translation, terminology fallbacks, or before a release.
---

# Latte UI and helper translations

## Terminology and fallback rules

- Key feature names, preset identifiers and coined technical terms do **not**
  have to be force-translated. Keep them in US English when the locale has no
  established standard computing term (for example the `Modern` preset name and
  coined feature labels such as `Soft glass edge`).
- Never commit awkward literal coinages or LLM-invented compounds (e.g. turning
  "glass edge" into an unrelated object noun). Surrounding UI sentences should
  use each locale's standard UI words (background, opacity, shadow, gradient).
- String-level fallback to US English `msgstr` / English description text is
  allowed and preferred over uncertain machine phrasing. Do **not** commit a
  whole untranslated English guide copy under a non-English locale; the runtime
  handbook already falls back for missing pages (`docs/help/README.md`).
- Keep one established term per control within a locale. Chinese handbook pages
  (`zh_CN`, `zh_TW`) retain `<small>English UI label</small>` for cross-reference;
  omit a duplicate `<small>` when the visible label itself is US English.

## UI catalogs (`po/`)

- Only `.po` files are tracked (no `.pot`). Find the owning domain before editing
  by grepping an existing `msgid` from the same file: root `Messages.sh` maps
  `app/`, `shell/` (settings pages such as `AppearanceConfig.qml`) and
  `declarativeimports/` into `latte-dock`; `containment/` has its own
  `plasma_applet_org.kde.latte.containment.po`.
- QML strings use `i18n()` / `i18nc()`. `qmllint` reports context `i18n` as
  `unqualified`; put trailing `// qmllint disable unqualified` on those specific
  lines (`page.i18n()` is invalid and raises `missing-property`). Qualify config
  access through local root ids (`page.dockConfiguration` in `AppearanceConfig.qml`)
  so other `unqualified` counts do not grow. Never refresh
  `docs/qmllint-baseline.json` from local runs.
- Avoid blind `xgettext` without KDE i18n keywords or `msgmerge` against a partial
  POT; both can mark or overwrite existing translations as fuzzy. To add new
  strings without disturbing existing entries, append non-fuzzy blocks with
  escaped strings (`json.dumps(s, ensure_ascii=False)`), `#, kde-format` matching
  neighbors, and never add `msgctxt` unless the source `i18n` call has one.
- Validate every touched catalog with `msgfmt --check --check-format -o /dev/null
  po/<code>/latte-dock.po`. User Debug `install.sh --user Debug` compiles tracked
  `.po` files into the dev prefix's `share/locale/.../LC_MESSAGES/`.

## Local LLM translation discipline

- Follow the user `local-model-runtimes` skill first: run its preflight script,
  never stack heavy GPU jobs, and keep >=1.5 GiB free VRAM. Prefer the running
  `llama-server.service` Router on `127.0.0.1:11437` (`/v1/chat/completions`); leave
  it enabled to sleep on its own and do not start a second Strata service on top.
- Use structured `response_format` `json_schema` output, `temperature` 0.1–0.2 and
  `chat_template_kwargs: {"enable_thinking": false}`. Keep batches small (about
  10–15 short strings per request): one 40-locale long-text JSON request timed out
  a 240s client timeout and can keep decoding on the server.
- Treat LLM output as a draft: short isolated labels and small languages are prone
  to hallucinated nouns and wrong gender/compound forms. Feed per-locale glossaries
  extracted from existing `.po` `msgstr` entries, review with a second pass or a
  curated dictionary, and fall back to US English per string for anything still
  questionable. Always re-run `msgfmt --check` after edits.

## Offline helper guide (`docs/help/`)

- Every language with `po/<code>/latte-dock.po` plus `en` must have a guide (41
  locales currently). Read `docs/help/README.md` and
  `docs/release-workflow.md#help-documentation-gate` first; releases must review
  the guide against **all** user-visible changes since the previous release.
- `handbookdocumenttest` runs `autotests/test_handbook.py`, which enforces parity
  with `en` for section/heading ids and order, TOC targets, `<tr>` row count,
  `class="group"` count, `<span class="advanced">` count and the language
  `<select>` entries (`data-lang` set and exact `../<code>/index.html` links).
- When adding an option `<tr>`, insert it at the **same relative position** (after
  the same anchor row) in all 41 files with identical badge markup. Match
  `Advanced` badge presence to actual UI visibility (`page.dialog.advancedLevel`);
  an option visible in basic mode must not carry `.advanced`. Alternatively update
  the existing row text without changing row or badge counts.
- Update English first, then localize or apply US-English key-term/fallback rules
  for all affected pages. Keep the `<select>` entries intact.

## Required checks

- Run `ctest -R 'handbookdocumenttest|handbooktest|helpmenuqmltest|releaseversiontest'`
  after building those targets (or full preset suites for release).
- Run `scripts/qmllint-local-check.sh` and confirm `added: []`.
- After Python checks, run `git restore scripts/__pycache__/` if tracked `.pyc`
  files changed, and verify `git status --short` contains only intended files.
