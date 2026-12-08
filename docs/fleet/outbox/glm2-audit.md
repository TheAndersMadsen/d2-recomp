# outbox — glm2-audit (wave 44)

FILES:
- docs/fleet/AUDIT_W44.md (new, 113 lines) — 47-lane audit table, stale
  findings with exact deltas, PROPOSALS routing, aggregate verdict
- docs/fleet/status/glm2-audit.md (new) — lane status + suite waiver
- this outbox

VERIFY:
- Audit table: docs/fleet/AUDIT_W44.md (verbatim re-run results for all
  47 landed lanes; 44 GREEN / 8 STALE-with-exact-delta / 1 BROKEN; per-row
  outputs also in build/glm2-audit/20261008-*/).
- One GREEN example, re-run exactly as documented (dt1-v41 fresh pipeline,
  unique out dir):
  `python3 tools/asset_sweep_full.py --out-dir <uniq> --state <uniq>/state.json --archives d2data`
  → `swept 7912 files: 7912 OK / 0 FAIL / 0 skipped (budget); 703
  duplicate instance(s) deduped by sha256; 0 block(s) not an asset format
  (sniffed)` — matches the lane's documented 7912/7912 exactly.
  (Full-sweep example, asset-sweep-full documented headline, also exact:
  `swept 25999 files: 25847 OK / 29 FAIL / 0 skipped (budget); 1230
  duplicate instance(s) deduped by sha256; 123 block(s) not an asset
  format (sniffed)`.)
- `python3 tools/repo_guard.py tree` →
  `repo_guard: clean — no Blizzard binaries/assets tracked (0 violations)`
- Shared gates bound to every lane documenting them: `make poc` rc=0;
  `make test` → `Ran 24 tests ... OK`; `make runtime` exit 0 with
  `PASS runtime/{tbl,touch_cursor,mixer,font_tbl,d2pal,ds1,dt1,...}` and
  `advapi adapters: PASS (149 shim calls, 19 imports bound)`.

STATUS: done. 47/47 landed lanes audited by execution; ~60 documented
commands re-run; 5-minute bound never hit; no git writes, no boots, no
other lane's files or run dirs touched; the one BROKEN row is a leftover
empty file from dcc-remainder's cancelled run, not a code defect. This
lane's own test suite is waived by brief (documented in the status file):
the audit is the test.

PROPOSALS:
1. root / dcc-remainder owner: delete or complete the 0-byte
   `build/glm2-dcc-remainder/report.json` — dcc_remainder_test.py only
   skips when the file is ABSENT, so the empty leftover makes test_02
   error (JSONDecodeError).
2. tls-fidelity doc owner: TLS_FIDELITY.md still lists R04 as a mismatch;
   live table is 15/17 with only R03+R15 (the landed TlsGetValue fix
   flipped R04).
3. census-registrar owner: headline `314/371 (84.6%) missing 11` vs live
   `300/371 (80.9%) missing 25` — restate or re-measure; surrounding
   lanes' census claims reproduce exactly.
4. adapter-w-twins (8911→8915 checks), font-tbl (248→612, superseded by
   text-stack), apple-phase2 (22→13 jobs): refresh moved counts in
   status/outbox; outcomes unchanged.
5. difftest-scale owner: mark the 60-fn roll-up historical; compare-fixes
   (102-fn) and widen2 carry current numbers.
6. root: fold this audit into the ship-manifest wave close.

NEXT: after root acts on the dcc-remainder leftover file, re-run
`python3 tests/glm_wave2/dcc_remainder_test.py` to flip the last BROKEN
row GREEN and mark wave 44 fully audit-clean.
