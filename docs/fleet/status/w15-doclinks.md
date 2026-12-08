# w15-doclinks — status

## Current task

Wave-15 bounded local Markdown/code-doc link checker implemented and green:
`tools/check_doc_links.py` (stdlib only, no network, deterministic) +
`tests/test_doc_links.py` (27 synthetic tests, all pass) + full-repo report in
`docs/fleet/DOC_LINK_REPORT.md`.

## What the tool does

- Checks Markdown inline/reference links, image targets, fragment anchors
  (GitHub slugs, em-dash double-hyphen case verified against
  `docs/reversing/SEEDED_ACCEPTANCE.md` → `DIFFTEST.md`), and `.md`
  references in C/H comments (the class that produced the known dangling
  `README.d2r.md`).
- Skips **explicitly and separately**: URL links (never any network; 389 at
  snapshot), gitignored private evidence roots `build/ priv/ reference/ out/
  .git/ ghidra-proj*/` (0 at snapshot), targets escaping the repo root (0).
- Strips fences/inline code spans first — real false positives avoided:
  `` `[[0x7C11D4]+0](bits, w, h)` `` in `docs/research/prior-art/render-wrappers.md:36`
  and `shadows[32][256]` array bracket pairs in the same file.
- Exit codes: 0 clean, 1 operational error, 2 broken found. Deterministic:
  byte-identical output across runs on an unchanged tree.

## Verified evidence (repo root, 2026-10-07, frozen run)

Snapshot dir `build/w15-doclinks/run-192011-c/` (ignored) holds frozen copies
of tool + tests + captured output. sha256:

- `tools/check_doc_links.py` = `4bd2026eced7425c8323743588340228d2897e970cbdc147ea206f88c80a4546`
- `tests/test_doc_links.py` = `c8a38345b6b945ed14cf72750a5f4c8ea693f36e64d31986f10fa122416c2285`
- `run-192011-c/report.txt` = `70f5a1887deb7ac8d2020a05cff94be5b9a433cbfa7d5ec3aaac9f4f95b2b3fb`

```
nice -n 10 python3 tests/test_doc_links.py
→ Ran 27 tests ... OK            (also OK from the frozen snapshot copy)
nice -n 10 python3 tools/check_doc_links.py --root .
→ scanned: 728 files (234 markdown, 306 C/H); 614 links/references checked
  ok: 218 (code-doc: 126, inline: 92)  broken: 7
  skipped URLs ...: 389 (https: 386, http: 3)
  skipped private ...: 0   skipped outside-repository ...: 0   EXIT=2
python3 tools/repo_guard.py tree
→ repo_guard: clean — no Blizzard binaries/assets tracked (0 violations)
```

Exit 2 is expected and honest: 7 broken items, all C/H comments citing
nonexistent `.md` files (full table + per-item classification/owner in
`docs/fleet/DOC_LINK_REPORT.md`):

- `cine.h:2`, `cine_ffmpeg.c:3`, `cine_ffmpeg.c:6` → `docs/platform/CINEMATICS.md` (w12-cine)
- `storm_harness.c:15,91` → `docs/reversing/STORM_HARNESS.md` (w15-storm, doc in flight)
- `cof.h:5` → `docs/reversing/UNIT_ANIM.md` (stale; real doc is `UNIT_ASSETS.md`)
- `d2r_softfloat.c:2` → `README.d2r.md` (predecessor-reported; w13-fp80-lifter)

## Known limitations

- Working-tree scan: 234 md scanned vs 79 git-tracked (fleet docs are
  untracked by design until root commits). Tracked-only mode not implemented
  (can be added on request).
- No shortcut-reference links, multi-line link targets, setext/HTML anchors,
  nested .gitignore parsing, or TOML/py docstring scanning (documented in the
  report). No downloads, no subagents, no peer-doc edits.

## READY TO COMMIT

- tools/check_doc_links.py
- tests/test_doc_links.py
- docs/fleet/DOC_LINK_REPORT.md
- docs/fleet/status/w15-doclinks.md
- docs/fleet/outbox/w15-doclinks.md

(`build/w15-doclinks/**` is ignored, not part of the commit.)

READY TO COMMIT verification commands (root):

```sh
python3 tests/test_doc_links.py            # expect: OK (exit 0)
python3 tools/check_doc_links.py --root .  # expect: 7 broken code-doc refs, exit 2, exact list in DOC_LINK_REPORT.md
python3 tools/repo_guard.py tree           # expect: clean
sha256sum tools/check_doc_links.py tests/test_doc_links.py   # hashes above
```
