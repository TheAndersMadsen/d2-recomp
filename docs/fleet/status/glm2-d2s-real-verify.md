# glm2-d2s-real-verify — lane status (wave 44)

Owner: glm2-d2s-real-verify (flash). Evidence lane: verify `runtime/src/d2s.c`
against the REAL wave-41 sealed saves (`build/w41-targeted-gameplay/**`,
read-only). Production sources read-only; no git writes; no boot; no
gameplay; no save bytes or item data in tracked files (stats numbers,
checksums, sha256 hashes only). Python stdlib only.

## Delivered

`tests/glm_wave2/d2s_real_verify_test.py` — 5-test stdlib unittest suite
over the sealed saves (4 distinct by sha256; 15 copies in the tree):

- discovery walks `build/w41-targeted-gameplay/**` + `build/w43*/**`;
  SKIPs cleanly (exit 0, explicit message) when absent;
- independent pure-Python header + rotl-checksum + `gf` bitstream stat
  parse (CSvBits from the run's real ItemStatCost.txt);
- shipped-parser fidelity: embeds a small C reader harness, compiles it
  per run into a unique `build/glm2-d2s-real-verify/run-*/` dir against
  `runtime/src/d2s.c` + `runtime/src/d2s_itemdb.c` with gcc AND clang
  (`-Wall -Wextra -Werror`), runs strict + reject-unknown with the run's
  five real tables, asserts `d2r_d2s_verify` OK, C checksum == stored ==
  Python, parse rc=0, byte-identical round trip, C stats == Python stats;
- published-fact assertions: version 96, HP stats 6/7 = 14080 everywhere,
  XP 33 on pre-kill seals and XP 66 on the final seal with checksum
  1196849267 and size 985; cross-checked against each run's recorded
  `independent-stats.json`;
- integrity: every `.d2s` copy in the evidence tree hashes to a seal;
- writes `manifest.json` (sha256 + facts only) into its unique run dir;
- negative control (private copy, flipped HP fact): 5 failures — binds.

`docs/fleet/D2S_REAL_VERIFY.md` — evidence table, method, honesty notes,
reproduction (81 lines).

## Result

`d2s.c` validates all four sealed checksums (`VERIFY_RC 0`, computed ==
stored, including save985's 1196849267), parses 8/8 (gcc+clang × 4 saves)
strict with reject-unknown, and re-serializes byte-identically. Stats match
the published w41 facts (XP 33 → 66, HP 14080 unchanged). No parser finding;
no production proposal.

## Verification (2026-10-08, e.g. build/glm2-d2s-real-verify/run-50icw37g)

```text
python3 tests/glm_wave2/d2s_real_verify_test.py
Ran 5 tests in 0.9s — OK
skip-path control (evidence roots pointed elsewhere): 5 skipped, exit 0
negative control (flipped HP fact): FAILED (failures=5) — oracle binds
make poc / make test — green (24 unittest tests OK)
make runtime — green except runtime/dt1, which is the glm2-dt1-v41
worker's in-flight edit (dt1.c mtime seconds before the run; d2s lanes
PASS: d2s_test 199 checks 0 failures, d2s_itemdb_test 119 checks)
python3 tools/repo_guard.py tree — clean
```
