# Fleet rules (read before touching anything)

You are one of several agents working **concurrently in the same git worktree**.
The orchestrator reviews and commits your work. Follow these rules exactly.

1. **File ownership.** Only create/edit the files your brief lists as OWNED.
   Read anything. If you need a change in a file you don't own, write it as a
   proposal in your final report — do not edit it.
2. **No git writes.** Never `git commit`, `git stash`, `git checkout`,
   `git reset`, `git add`, or delete files you don't own.
3. **No Blizzard bytes in tracked files.** Game binaries/assets and anything
   derived from them (dumps, extracted files, P-code JSON, decompiled C) go
   under `priv/` or `build/` only (both gitignored). Never paste disassembly or
   decompiled Blizzard code into docs or source. Facts (addresses, struct
   offsets, names) are fine. `python3 tools/repo_guard.py tree` must stay clean.
4. **Prove it.** Every deliverable needs a command that verifies it. Run it
   and paste the real output in your report. Do not claim something works
   without having run it. If something fails, say so — partial honest results
   beat fake green.
5. **Keep the build green.** `make poc test runtime` must still pass when you
   finish. Runtime tests: `runtime/src/X_test.c` is auto-built linking
   `runtime/src/X.c` + `address_space.c` (+ `DEPS_X` in the Makefile — propose
   additions, don't edit the Makefile unless you own it).
5b. **Disk retention (root-enforced).** Evidence = captures (ppm/png),
   reports/state (json/jsonl), sealed saves (.d2s), manifests, verify
   scripts, and small sources — keep those. Regenerable bulk inside
   `build/<lane>/` run trees (guest `sandbox/` copies, `pcode.jsonl`,
   lifted `frozen/build/game/` corpora, `*.o/*.d/*.a`, copied `*.mpq`,
   oversized canvas/PPM intermediates) may be pruned by root when
   `build/` exceeds ~20 GB. Hashes in manifests are the provenance —
   the bytes are reproducible from the user's install + tracked sources.
5c. **Storage layer (m1box: project volume is XFS on VDO; root fs is
   btrfs/zstd).** VDO dedupes identical 4K blocks and compresses (~66%
   saving observed) — identical sandbox clones and repeat captures are
   physically cheap, but `du` shows logical size; physical truth is
   `vdostats` (host). Therefore: (a) clone game dirs for sandboxes with
   `cp --reflink=always` (instant CoW, never a second full copy);
   (b) don't delete duplicate evidence eagerly — VDO already deduped it;
   (c) after root prunes regenerable bulk, the freed blocks reach VDO
   only via FITRIM — `sudo fstrim -v /srv/dev` from the host (the
   container lacks CAP_SYS_ADMIN; root ran it after the 2026-10-08
   purge: 150 GiB trimmed).
6. **Never leave a broken file in a shared build path.** `make runtime` builds every
   `runtime/src/*_test.c`; a half-written test there blocks every other agent's
   verification. Draft under `build/` until it compiles, and check new C with both
   `gcc` and `clang` at `-Wall -Wextra -Werror`. Use unique per-run output dirs in
   tests so concurrent runs can't race on shared artifacts.
7. **Style.** C11, `-Wall -Wextra` clean, no warnings. Python stdlib only.
   Prefix runtime symbols with `d2r_`. Match the surrounding code.
8. **Final report format** (your last message):
   - `FILES:` list of files created/modified
   - `VERIFY:` exact commands + pasted output
   - `STATUS:` done / partial (what's missing) / blocked (why)
   - `PROPOSALS:` changes needed in files you don't own
   - `NEXT:` the most valuable next step

Paths: repo root is the worktree you're started in. Game files: `priv/game/`
(1.14b extracted; 1.14d pack sources at
`/data/d2-recomp-priv/pack/`).
Ghidra: `tools/ghidra/run_headless.sh` (see `docs/reversing/PIPELINE.md`).
Architecture: `docs/ARCHITECTURE.md`. Roadmap: `docs/ROADMAP.md`.

## Fleet tool revisit-triggers (root ledger)
- **REA** (github.com/morluto/rea, evaluated NEGATIVE as RE driver, docs/fleet/REA_INTEGRATION.md; upstream issue morluto/rea#1131): revisit when ANY of (a) upstream ships linux/arm64 Ghidra support, (b) REA CLI gains persistent project/session reuse, (c) the fleet runs an x64 host. Recipe + vendored patch preserved at build/glm2-rea-integration/ + build/ext/rea.
