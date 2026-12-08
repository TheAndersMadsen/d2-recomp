# status — glm2-d2launch-difftest (wave 44, bench; RELAUNCH r2)

Lane: the module-agnostic differential harness pointed at D2Launch.dll —
the game-launcher module (process management, splash screen, config
loading) — the corpus's **17th distinct PE**. The first attempt died to a
GLM rate limit after landing doc + test (root late-flush commit `00abf7f`);
this relaunch verified the on-disk evidence end-to-end, added a fresh
independent rerun, and landed the missing status/outbox. LANDED.

1. **Corpus `d2launch-w1`: 41 new rows** on the real D2Launch.dll 1.14b
   PC-100x (reflink sandbox, sha256 `292ed20df036d6bb…` == priv,
   176,185 B). The w1 selection IS the module's entire export surface —
   the family's smallest: image base 0x6fa70000, ordinal base 1,
   exactly ONE export slot, the named `QueryInterface` (ord 1 →
   `0x6fa76330`, a 2-insn census leaf; the COM IUnknown delegation
   stub), zero empty. Strata (frozen pre-run, 41 unique bodies):
   ord_leaf = ALL 1 census-leaf code ordinal (1/1); **ord_call EMPTY**
   (no non-leaf code ordinal — the d2net inverse); small 12 / medium 12;
   **nonleaf 16** (the d2glide sizing note: 1+0+12+12+16 clears the
   ≥40 bar). Behind the shell: census 344 functions / 111 thunks / 40
   non-thunk leaves; 3 float-hinted bodies excluded (no-float rule),
   1 computed-jump, 8 over the 400-insn bound. Prepared 41 / 15,289 ops
   / 37 distinct ops; 1 BRANCHIND resolved; 251 imports.
2. **Verdicts: 36 VERIFIED-IDENTICAL (87.8%) / 4 UNTRIAGED-LIVENESS
   (named) / 1 FAIL (budget-edge placement artifact, witnessed) /
   0 unexplained DIVERGED / 0 UNSUPPORTED-OPS.** Mean pass coverage
   60.7% (9 rows at 100%), op-type coverage 37/37 distinct ops, 30/41
   run a seed to function end. Static-CRT verified: `__aulldiv`/
   `__aullrem`/`__allmul`/`_strlen`/`_strchr`/`_strncmp`.
3. **The FAIL row is classified, not hidden.** `0x6fa858d0` seed 3
   (`dec → SF` after `0x6fa858e3`) is a **budget-edge placement
   artifact, witnessed**: seed 3's SF/PF dead-flag interval opens
   exactly AT the 20001-instruction cut and the comparator's
   conservative rule ("an interval that OPENS at the last index has no
   overwrite witness") files it `fail`; at prefix **20002** and
   **40001** the same seed classifies UNTRIAGED-LIVENESS (the astra
   20,000/20,001 boundary class; d2client-widen2's placement precedent,
   inverted). The raw `fail` stays pinned in run1 and the tracked suite
   pins both classifications. Doubled-budget probe (5 rows × 8 seeds ×
   prefix 40001 = 40 pairs): ZERO fail/flags/lift-trap anywhere; the
   placement row's fresh seeds 4-7 pass. The 4 UL rows are the named
   budget-edge dead-flag class (LIFTER.md §11): `_strncpy 0x6fa85630`,
   `_memset 0x6fa89320` (the static-CRT pair, now budget-edge FIVE
   modules wide), `0x6fa73380`, `0x6fa85600` (the latter two carry the
   FLAG_POLICY record-artifact seeds on UL rows).
4. **1.14d provenance pinned honestly.** `priv/game/1.14d/` ships no
   D2Launch.dll (no MANIFEST row) and both 1.14d patch installers'
   patch.lst (classic 1153 + LoD 215 lines, 0 bad) carry ZERO D2Launch
   targets — a 1.14d install runs the base-install 1.14b PC-100x bytes
   verified here.

## Corpus after the lane

| scope | rows | V | UL | RA | D | UO |
|---|---|---|---|---|---|---|
| canonical 27-family + d2glide-w1 (before) | 2879 | 2745 | 55 | 28 | 2 | 0 |
| d2launch-w1 (this lane) | +41 | +36 | +5 | 0 | 0 | 0 |
| **combined after** | **2920** | 2781 | 60 | 28 | 2 | 0 |

The concurrent d2sound-w1/d2gfx-w1/d2ddraw-w1/bnclient-w1 families (docs
pin 2924/2909/2828/2892) are NOT folded here; the six-family union
reconciles at **3185** for the next canonical refresh (distinct PEs,
disjoint by construction). Full tables:
`build/glm2-d2launch-difftest/d2l1_tables.md`.

## Verification (all green, see outbox)

- `python3 tests/glm_wave2/d2launch_difftest_test.py` → 19 tests OK,
  **0 skips** (every artifact claim re-checked live)
- fresh independent rerun (this relaunch) `d2l1-run4-r2` == run1 on all
  41 verdicts AND per-seed outcomes, identical input hashes
  (pcode/PE/meta), reruns run2/run3 == run1 (suite-pinned)
- `make poc test runtime` → exit 0
- `python3 tools/repo_guard.py tree` → clean (sandbox bytes gitignored)
- finalize pass (this lane's third instance, after the r2 write): every
  line above re-executed and reproduced — suite 19/19 OK 0 skips,
  sandbox sha256 `292ed20df036d6bb…` == priv re-hashed, run4-r2 vs run1
  verdicts + per-seed outcomes byte-compared equal with identical
  `input_sha256` (pcode `2d2ce1dd…` / pe `292ed20d…` / meta
  `dfde30d1…`), mean pass coverage 60.7% / 9 rows at 100% recomputed
  from d2l1_tables.md, and the full gate re-run green (exit 0 / clean)

No git writes, no boot, priv/ read-only; run artifacts under
build/glm2-d2launch-difftest/ (gitignored; sandbox is a reflink, never a
second copy).

## placement succession (root, 2026-10-09)

The gameexe verified-deadflag sweep wrapper re-run at the 40001 window:
`d2l1-ver7-40001`/`d2l1-ver8-40001` (41 rows — 36 V + 4 VD + 1 RA + 0
UL/FAIL; rerun x2 identical): the 0x6fa858d0 placement FAIL verifies
pass-deadflag exactly as the doc's 20002/40001 probe predicted; three UL
rows upgrade to pass-deadflag (0x6fa73380, 0x6fa85630, 0x6fa89320) and one
to proven RA (0x6fa85600). The ENTIRE D2Launch export surface verifies.
Canonical cites ver7-40001; DIVERGED 5 -> 4 corpus-wide.
