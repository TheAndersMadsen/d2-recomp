# w26-doc-links status — 2026-10-07

Task: check links in completed wave23-25 owned deliverable docs; bounded
stdlib readonly checker reusing tools/check_doc_links.py; distinguish
unavailable private artifacts from broken tracked references.

STATUS: done for the bounded corpus check. READY TO COMMIT for this package.

## Current task state

- Corpus: the 25 unique `Owned:` deliverable docs from FLEET_WAVE23/24/25
  (+ CINE_BINDING.md per w23-bink-lifecycle status). Roster files, fleet
  status/outbox and pre-wave23 docs are out of scope by brief.
- Frozen snapshot: build/w26-doc-links/run-20261007T211136-604a0153/
  (snapshot.json + report.txt, hashes recorded in DOC_LINKS_W26.md).
- Result: 25/25 corpus docs present; 35 markdown links: 33 ok, 0 broken,
  2 URLs skipped (no network); 0 markdown links into private roots; mention
  tier: 136 tracked paths ok, 39 private artifacts (all present, never
  "broken"), 2 tracked mention misses — both classified (1 stale proposal
  path with current reference, 1 intentional absence statement), pinned in
  the test's ACKNOWLEDGED_MENTION_MISSES.
- Live-tree event handled: docs/reversing/CINE_PIXEL_ABI.md (w25-bink-packing)
  landed mid-task; owner status flipped to done/READY, so it was promoted
  from the in-flight list into the corpus and is fully scanned.
- Reuse: markdown tier imports tools/check_doc_links.py unchanged (w15 suite
  re-run: 27 tests OK); no duplicate link grammar. No C compilers, no binary
  scans, no git writes, no edits to files outside OWNED.

## Last verified results (commands + key output)

```sh
PYTHONDONTWRITEBYTECODE=1 python3 tests/astra_wave26/test_fleet_doc_links.py
```
```text
Ran 27 tests in 0.035s
OK
```

```sh
python3 -c "import sys; sys.path.insert(0,'tests/astra_wave26'); \
import test_fleet_doc_links as t; sys.exit(t.main_cli(['--out','build/w26-doc-links/run-20261007T211136-604a0153']))"
```
```text
scanned 25 corpus docs
markdown broken: 0
tracked mention misses: ['platform/apple/cmake/game_identity.json.in', 'platform/host/drlg_harness.c']
private mentions recorded: 39
exit 0 (both misses acknowledged)
```

```sh
python3 tools/check_doc_links.py --root .   # unchanged w15 baseline, context only
```
```text
scanned: 1096 files (518 markdown, 343 C/H); 717 links/references checked
ok: 324  broken: 2   (both in docs/fleet/outbox|status/w21-iocp-doc.md — outside corpus)
```

## READY TO COMMIT

- `tests/astra_wave26/test_fleet_doc_links.py`
- `docs/fleet/DOC_LINKS_W26.md`
- `docs/fleet/status/w26-doc-links.md`
- `docs/fleet/outbox/w26-doc-links.md`

(build/w26-doc-links/ is gitignored evidence; nothing else was created or
modified. No registration in Makefile/check_all.sh — not owned.)

## VERIFY commands for root

```sh
PYTHONDONTWRITEBYTECODE=1 python3 tests/astra_wave26/test_fleet_doc_links.py  # expect: OK (27 tests)
python3 tools/repo_guard.py tree                                              # expect: clean
```

Limitations (honest): mention tier is conservative (backticked single-path
tokens only; 1140 spans intentionally ignored); anchor coverage follows the
w15 tool (GitHub ATX slugs only); corpus is exactly the roster deliverable
set, so a whole-repo guarantee is NOT claimed — the w15 tool owns that scope.
