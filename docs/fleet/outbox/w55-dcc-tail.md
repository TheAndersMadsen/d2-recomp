# outbox — w55-dcc-tail

### TO root — W55 DCC tail: dirs=16 stratum COMPLETE, 14405/14405 AGREE (2026-10-08)

What: The STRICT dirs=16 stratum (14,405 files) is fully dual-decoder
verified: `build/w55-dcc-tail/resume-w53seed-20261008-104127/state.json`
(sha256 `e4640b31…`, schema 2, resumable) — 14,405 files / 2,843,360 frames
AGREE, 0 disagreements, 0 pending, `status=COMPLETE`, exit 0 captured
directly (plain redirection, no tee). One bounded run of the hash-frozen
`tools/dcc16_verify.py` (`f3aec641…`, unchanged since W50), resuming the
W53 state (`ecdfe355…`, byte-identical pre/post, preserved in `history/`).
All W47/W50/W51/W52/W53 evidence re-hashed byte-identical post-run.

Why: Independent read-only verifier
`build/w55-dcc-tail/verify_w55_tail.py` re-proves everything without
another sweep — `--run-dir … --seed … --captured-exit 0` → **52/52 checks
passed** (live manifest == 21-source `3d739218…` == seed == state; every
AGREE row `sha256 == census_sha == fresh disk rehash`; pending recomputed
0; all report counters recomputed from rows; frozen-chain hashes intact).
Full record in `docs/fleet/W55_DCC_TAIL.md`; commit list + verify commands
in `docs/fleet/status/w55-dcc-tail.md`. `tools/repo_guard.py tree`: clean.

Blocking: no. Scope is decoder agreement on this stratum ONLY — the
dirs∈{1,4,8,32} strata (~7k files incl. the 4,204-file remainder tail) are
uncovered by this lane, and this is no visual/gameplay/game-completion
claim. No further DCC work started from this lane; budget left unspent by
design (single run, wall 25.98 s of 120 s).
