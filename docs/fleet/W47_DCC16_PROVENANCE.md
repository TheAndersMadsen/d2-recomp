# W47 DCC16 provenance repair

Status: implementation and bounded verification complete; exhaustive current-source
coverage remains partial. The authoritative probe has **3 AGREE files / 480
frames, 0 seeds, 0 disagreements, 14,402 pending out of 14,405**. This is decoder
agreement evidence only, with no visual/gameplay completion claim.

## Historical evidence and migration

W46 reported 14,405 AGREE / 2,843,360 frames (524 live + 13,881 seeded).
That fullcoverage claim is withdrawn in W46_DCC16.md. Both the original W46
state/report and W44 seed remain untouched. Hash-prefix corroboration cannot
prove historical fullhash identity, and W46's seed path bypassed decoder drift
invalidation. Consequently even W46's apparently fullhash rows are untrusted
for current-source reuse: the old envelope cannot establish which were safely
derived rather than promoted.

The repaired writer emits schema 2 and `dcc16-verify/2`. Both local state and
`--seed` require the exact schema and complete manifest (kind, source map, and
combined hash), not just a matching combined string. Missing/old schemas,
missing manifests, malformed envelopes/maps and changed manifests admit zero
rows. No compatibility path promotes legacy 8-hex evidence. Re-decode is required.
A user manually adding a schema/manifest to old evidence is not a migration.
The format assumes trusted local evidence writers; hashes are not signatures.

Before replacing state/report or reading a seed, exact original JSON bytes are
retained under the output tree's `history/` with content-addressed names.
Reports explain each admission/rejection and identify the input hash and backup.
`--fresh` preserves the prior evidence too. State checkpoints use atomic rename.
W47 defaults to `build/w47-dcc16-provenance`; `--out` supports isolated run trees.
No existing W46 files were rewritten by this task.

## Evidence checks

- Rows require full 64-hex input SHA256, AGREE, no errors, integer positive frame
  counts consistent with `16 * fpd`, valid direction/endpad/palette metadata,
  dimensions and output hash. Wrong types, booleans masquerading as integers,
  negative/inconsistent counts and incomplete rows fail closed.
- Path, archive, size, fpd and census detail must match the current candidate.
  The full census hash, when present, must match both the current input and row.
  All candidates are freshly rehashed. No prefix matching remains.
- The manifest hashes named sources, recursively resolved repository C headers
  (including dcc, d2pal, video_driver and address_space), the Python oracle and
  comparison machinery, MPQ extraction, asset sweep/census Python, census C
  harness and its linked runtime sources. Names and hashes enter the canonical
  combined hash. This is repository source provenance, not an attestation of
  historical extraction, compilers, system headers or the operating system.
- Live verification uses a worker-private snapshot whose full hash must match
  planning; both decoders consume those same bytes. Final source drift clears
  reusable evidence, retains the invalidated rows separately and reports
  SOURCE_DRIFT. A forced row immediately stops counting until its live check
  succeeds, including when the verification budget expires.
- Existing byte comparisons, frame/dimension/FNV checks and stream accounting
  remain in the unchanged wave2 helpers. A valid matching manifest can seed or
  resume; origin is preserved across local resume.

## Budget correction

The old `ProcessPoolExecutor.map` queued work eagerly and
`shutdown(wait=True)` waited for running tasks after the nominal deadline.
The repaired POSIX worker loop has at most one file in flight per worker,
uses a monotonic deadline, and kills/reaps each private worker process group
(including compiler/harness children). No queue is drained after expiry.
Workers default to two; all verification here used at most two.

The verification budget includes compilation. Population hashing, JSON I/O,
manifest checks and teardown are additional overhead; it is not a hard limit on
whole-command wall time. Reap waits are bounded to two seconds per worker.
Timed-out/unverified rows remain pending. A regression hangs a worker for 30s
with a `sleep` child and verifies return within 3s under a 0.15s budget, with
no descendant still executing.

## Verification performed

Command:

```sh
PYTHONDONTWRITEBYTECODE=1 timeout 120s nice -n 10 python3 tests/glm_wave46/dcc16_verify_test.py -v
```

Result (full output: `build/w47-dcc16-provenance/tests-final.log`):

```text
Ran 12 tests in 8.470s
OK
DCC16-VERIFY: 3 files / 480 frames / agreement 3/3 = 100.000%  (live this run: 3 files / 480 frames; seeded: 0; disagreements 0; pending 14402)
```

Regressions cover unchanged seed after decoder drift, legitimate schema-2 seed
and local resume, real authored-fixture resume without decoding, historical
prefix rejection, malformed envelopes/rows, forced timeout invalidation,
mid-run source drift, recursive dependency inclusion and hung worker descendants.
The real-census suite probe was retained separately under
`build/w47-dcc16-provenance/probe-20261008-092233-a98b58fb`.

Actual W46 seed admission probe (unique output directory):

```sh
PYTHONDONTWRITEBYTECODE=1 timeout 120s nice -n 10 python3 tools/dcc16_verify.py \
  --out build/w47-dcc16-provenance/legacy-probe-U5WtGd7v \
  --seed build/w46-dcc16_sweep/state.json \
  --probe 0 --limit 3 --workers 2 --budget-s 60
```

```text
population 14405 | identity-valid rows 0 (seeded 0, dropped-on-identity 0) | census-sha drift 0 | pending 14405 (forced live 0) | plan+rehash 0.6s
DCC16-VERIFY: 3 files / 480 frames / agreement 3/3 = 100.000%  (live this run: 3 files / 480 frames; seeded: 0; disagreements 0; pending 14402)
exit=2
```

Exit 2 means partial. Report status PARTIAL; verify wall 3.66s, plan 0.61s.
The envelope gate rejected the entire W46 seed before per-row checks, hence
`dropped-on-identity 0` does not mean the seed was accepted: its recorded reason
is `historical/unsupported schema; re-decode required`, admitted_rows 0.
The W46 seed SHA256 is
`14dd9943bf98a4035e321e0573a7a5ebf95ad8c7c6dc3a34405c0d9818a283c9`.
A byte comparison confirmed its preserved backup equals the original.
The final probe manifest matched current sources at verification time:
`3d739218e99665acafbe8a0ec29ec11f385d994066b0900204b2083d025e96b2`, 21 sources.
Independent probe runs overlap; their counts must not be added.

```text
PYTHONDONTWRITEBYTECODE=1 python3 tools/repo_guard.py tree
repo_guard: clean — no Blizzard binaries/assets tracked (0 violations)
```

No full sweep, boot, aggregate build/test, installation, git writes or nested
agents were run. In particular `make poc test runtime` was not run because the
brief explicitly restricted verification to bounded tests/live probes.

## Next work for root

The exact 14,402 pending paths are in
`build/w47-dcc16-provenance/legacy-probe-U5WtGd7v/report.json`.
Resume from that schema-2 state in a separately authorized bounded slice, after
checking its manifest still matches. Any subsequent relevant source change
invalidates those three rows too. Historical W44/W46 totals must not be used to
fill the remainder. Root should reconcile any aggregate milestone/status claims;
those files are outside this lane's ownership.
