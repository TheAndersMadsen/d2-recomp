# FLAG_POLICY_DIVERGENCE — root cause of the canonical corpus's one DIVERGED row

Analysis lane w81-flagpolicy (2026-10-12), read-only: NO source or test
edits. Every command below was run in this worktree; outputs are pasted
unabridged. Facts only (addresses, rule text, ISA theorems) — no
disassembly listings.

## 1. The exact diverged row

| field | value | source |
|---|---|---|
| family | `d2client-widen6` (55th of 70 canonical families in the table) | CANONICAL_CORPUS_REPORT.md |
| row | `0x6fb9d08d` (`FUN_6fb9d08d`, 56 B, 27 insns, 121 ops) | `build/glm2-d2client-widen6/d2l6-run/report.json` |
| failing seed | s2 — `fail`, the family's only non-pass fail seed | same |
| first divergence | record index 4; record pc `0x6fb9d095`; **producer `dec ebx` @ `0x6fb9d094`** | repro §3 |
| why | `prefix divergence: after 0x6fb9d094: PF: expected 0 got 1; OF: expected 0 got 1` | report.json triage |
| stream | `trace_len [18573, 18573]`, `write: null` — pc/GPR/write/call identical on both sides | report.json triage |
| run | `d2l6-run` (`run.py --funcs all --seeds 4 --seed-base 0 --prefix 20001 --lifter pcodelift_fp80.py --jobs 3`), rerun-stable x2, fail stable x8 @20001; the same seed is §11 UL @40001 | provenance.json, probe reports |
| module | D2Client.dll **1.14b base-install bytes** — `priv/game/1.14b/PC-100x/D2Client.dll`, sha256 `f9cb265e6bda8437a474bf53436ea782515620c4b64d84bb62ef1b8cbcc13b7a` (a 1.14d install runs it unpatched — carried finding, suite-asserted) | provenance.json `one14d_provenance` |
| addresses | image base `0x6fad0000` (PE header, magic 0x10b); entry VA `0x6fb9d08d` → RVA/file `.text` `0xcd08d`; producer VA `0x6fb9d094` → RVA/file `0xcd094` | computed from the PE section table |
| lifter | `pcodelift_fp80.py` wrapper over pcodelift.py `3006113ef605…` (slice has zero float rows); runtime `f044e808542f` | provenance.json |

Attribution correction: the canonical prose calls this row "the
memory-form FLAG_POLICY gap". The row's producer is a REGISTER-form
`dec ebx`; the memory-form shapes (`sub ecx,[esp+0x2c]` @ `0x6fb86e4b`,
`cmp [ebp+0xc],0` @ `0x6fb99f7c`) are PROBE witnesses of the same
uncovered family, not this row (§4). The gap is: the unary producers
`dec`/`inc`/`neg` and memory operand images are outside
FLAG_POLICY.md's covered set.

## 2. The failing rule, stated precisely

`tools/recomp/difftest/run.py` (landed; live file == run-time file, §3):

- `flag_spec(pc)` decodes the producer's operands to plain data. For
  `dec ebx` it returns a full spec `('dec', 32, ('reg', EBX), None,
  None)` — the spec layer is NOT the gap for this row. For a
  memory-DESTINATION operand (`cmp [ebp+0xc],0`) `which()` returns None
  for `X86_OP_MEM`, so `flag_spec` returns None (uncovered) — gap M2.
  For a memory-SOURCE operand (`sub ecx,[esp+0x2c]`) the spec survives
  with `src=None`.
- `flag_image_check(mnem, …)` covers exactly: zero-forcing
  `xor/sub/cmp r,r`; `and/or/xor/test` reg forms; `add`; `sub/cmp
  reg,imm|reg`; `shl/sal/shr/sar` with decoded count. **There is no
  `dec`/`inc`/`neg` branch** — any unary producer falls through to
  `return "uncovered", f"{mnem}: flag semantics not covered"` — gap U.
  The `sub/cmp` branch also requires `src is not None`, so the
  memory-source spec from above is rejected there — gap M1.
- `flag_artifact(er, lr, spec)`: the guards keep the row honest. It
  found the stream-identical pair and the first divergence (dec, index
  4), then required `lv == "unsat" and ev == "sat"` from
  `flag_image_check`; both sides returned `"uncovered"`, so it returned
  None. run.py then keeps the plain fail: row verdict DIVERGED. This is
  FLAG_POLICY.md working as documented ("the policy is inert, never
  wrong") — the row is a REAL recorded-image defect that the covered
  set simply cannot witness yet.

What the record actually claims (from the retained traces, §3): the
dec's result is in the record's own GPR image — EBX `0x200375fc` →
`0x200375fb`. For that result the ISA fixes PF = 0 (low byte `0x5b`
has odd parity) and OF = 0 (result != `0x7fffffff`). The lifted record
claims PF=1, OF=1 — UNSATISFIABLE for its own operand images: a stale
dead-write image (LIFTER.md §11 elision), exactly the class the policy
exists to classify. CF agrees (0 = 0) because `dec` leaves CF untouched
— which is also why the covered `sub` theorem must NOT be reused
naively for `dec`: it would demand CF = (a < 1) and misfire whenever
the incoming CF is stale-1.

## 3. Evidence — commands run in this worktree

Toolchain identity (live == run-time; last difftest commit 670fab46
2026-10-09 predates the Oct 10 23:11 run; `git status --porcelain
tools/recomp/difftest/ tools/recomp/pcodelift.py` → empty):

```
$ git log --format="%h %ad %s" --date=iso -1 -- tools/recomp/difftest/
670fab46-adjacent 3cbad15c 2026-10-10 10:18:02 +0200 harness: ... (touches only harness.c + RECOMP_STATE.md)
$ git status --porcelain tools/recomp/difftest/ tools/recomp/pcodelift.py
(empty)
```

The row in the frozen comparator output:

```
$ python3 - <<'EOF'
import json
r = json.load(open('build/glm2-d2client-widen6/d2l6-run/report.json'))
fn = [f for f in r['functions'] if f.get('key') == '0x6fb9d08d'][0]
print(fn['verdict'], '|', fn['seeds']['2']['why'])
print(fn['triage']['mnemonic'], fn['triage']['trace_len'], 'write:', fn['triage']['write'])
EOF
fail | prefix divergence: after 0x6fb9d094: PF: expected 0 got 1; OF: expected 0 got 1
dec [18573, 18573] write: None
```

First-hand reproduction (`build/w81-flagpolicy/repro.py`, run with
`nice -n 10 build/venv/bin/python`; reads the retained index cache,
context cache, PE, harness exe and `prefix2.bin`; writes only under
`build/w81-flagpolicy/repro-run/`):

```
pe sha256 f9cb265e6bda8437a474bf53436ea782515620c4b64d84bb62ef1b8cbcc13b7a
image.bin regenerated 95b0d4d02a105028 == retained 95b0d4d02a105028: True
oracle: status=limit trace_len=18573
lifted: status=limit trace_len=18573
first_divergence: {"pc": 1874448532, "what": ["PF", "OF"], "detail": "after 0x6fb9d094: PF: expected 0 got 1; OF: expected 0 got 1", ... "trace_len": [18573, 18573], ...}
landed flag_artifact -> None   (None = uncovered guard)
first differing flag record: index 4, record pc 0x6fb9d095, producer pc 0x6fb9d094
oracle flags {'CF': 0, 'PF': 0, 'ZF': 0, 'SF': 0, 'DF': 0, 'OF': 0}
lifted flags {'CF': 0, 'PF': 1, 'ZF': 0, 'SF': 0, 'DF': 0, 'OF': 1}
EBX pre 0x200375fc post 0x200375fb (post == pre-1: True)
PROPOSED dec rule: oracle sat  lifted unsat (OF: image requires 0, record claims 1; PF: image requires 0, record claims 1)
=> lifted UNSAT + oracle SAT + stream-identical: True
patched flag_artifact -> {"producer": 1874448532, "mnemonic": "dec", "index": 4, "why": "lifted flag record after 0x6fb9d094 (dec) is UNSAT for its own operand images: OF: image requires 0, record claims 1; PF: image requires 0, record claims 1"}
flag_spec(0x6fb99f7c) -> None   disasm = 'cmp'
flag_spec(0x6fb9aec1) -> ('neg', 32, ('reg', 3), None, None)   disasm = 'neg'
flag_spec(0x6fb9d094) -> ('dec', 32, ('reg', 3), None, None)   disasm = 'dec'
```

Reading: with the LANDED policy the row stays DIVERGED (artifact=None);
with the proposed `dec` theorem applied to the SAME records, the
comparator's own acceptance predicate (lifted UNSAT + oracle SAT +
stream-identical) is TRUE, and the patched checker emits the exact
artifact record the policy's other five D2Client witnesses use (same
`why` shape as `build/glm2-d2client-widen6/d2l6-run/artifact-log.jsonl`).
Gap U proven for this row; gap M2 (spec=None for memory-destination)
and the `neg` spec-flow (spec survives, checker uncovered) proven in the
same run.

Why the row is FAIL at the landed window but §11 UL at the 40001 probe:
`compare.prefix_check` hands a flag-image-only divergence to
`dead_flag_prefix`, which rejects ("plain fail") when a differing
interval OPENS at the last compared pre-state (`start == n-1`, no
overwrite witness) and accepts when every interval is constant and
re-converges inside the window. At 20001 an SF interval opens at the
window cut → fail; at 40001 (`probe-seeds8`, 37144 compared
instructions) all intervals close → `untriaged-liveness`. The
record-artifact rule is independent of that machinery — it keys on the
FIRST divergence, which sits at record 4 in BOTH windows and is the
`dec` record proven above. Retained probe evidence:

```
$ python3 -c "import json; r=json.load(open('build/glm2-d2client-widen6/probe-seeds8/report.json')); fn=[f for f in r['functions'] if f.get('key')=='0x6fb9d08d'][0]; print(fn['verdict']); print(fn['seeds']['2']['why'])"
untriaged-liveness
prefix agrees for 37144 instructions except the OF/PF/SF images the lifted TU elides as dead flag writes ...
```

## 4. Blast radius across retained corpus families

Scanner `build/w81-flagpolicy/blast.py` (run: `nice -n 10 python3
build/w81-flagpolicy/blast.py`) walks ALL 70 canonical-generation
reports — the exact `FAMILIES` list of
`tests/glm_wave2/canonical_corpus_report_test.py`, zero missing files —
and buckets every non-pass row by its comparator triage producer:

```
canonical families listed : 70
generation reports missing: 0
non-pass rows scanned     : 223
unary-class rows          : 1 in 1 families
  d2client-widen6    0x6fb9d08d fail               dec        after 0x6fb9d094: PF: expected 0 got 1; OF: expected 0 got 1
covered-mnemonic non-pass : 0 rows in 0 families
families w/ unary rows    : 1 -> ['d2client-widen6']
families w/ covered-mnem  : 0 -> []
```

- The 218 UNTRIAGED-LIVENESS rows have no producer triage at all (no
  trace divergence — nothing for the record rule to judge; they stay
  §11). The 4 INCONCLUSIVE rows are the documented HL-003 oracle class.
  No canonical non-pass row anywhere names a covered-class producer
  (so no memory-form candidate hides in the canonical set either).
- **Canonical blast radius: exactly 1 row in 1 family** — the diverged
  row itself. Corpus totals after the corrected rule: DIVERGED 1 → 0,
  RECORD-ARTIFACT 35 → 36, rows 7827 unchanged; d2client-widen6:
  1249 V + 28 UL + 2 RA + 1 D → 1249 V + 28 UL + 3 RA + 0 D.
- Retained PROBE evidence (not canonical rows) that the corrected rule
  classifies mechanically — all three in D2Client, all §11 UL at their
  landed generations, all failing only at a doubled window:
  1. widen5 `0x6fb86df0` s3 @40001 — PF/SF after memory-source
     `sub ecx,[esp+0x2c]` @ `0x6fb86e4b` (gap M1);
     `build/glm2-d2client-widen5/probe-6fb86df0-triage/report.json`,
     trace_len [39994, 39994].
  2. widen6 `0x6fb9aea8` s2 @40001 — SF after `neg ebx` @ `0x6fb9aec1`
     (gap U; spec flows, checker uncovered — same shape as the dec row);
     `build/glm2-d2client-widen6/probe-seeds8/report.json`.
  3. widen6 `0x6fb99f76` s2 @40001 — CF after memory-destination
     `cmp [ebp+0xc],0` @ `0x6fb99f7c` (gap M2);
     same probe report.
- No other family's retained evidence names a dec/inc/neg or
  memory-form producer: the fix cannot change any verdict outside
  d2client-widen6's canonical row, and it can only convert fail →
  record-artifact (flag_artifact runs solely on fail/flags seeds), so
  no VERIFIED row is reachable.

## PROPOSALS

For the FLAG_POLICY owners (run.py is glm2-flag-policy's landed file;
tests/ and the canonical doc are root's) — apply in one succession:

1. `run.py flag_image_check`: add a unary branch for `dec`/`inc`/`neg`
   with dst a full 32-bit register (flag_spec already passes these
   through — no spec change needed for reg forms):
   - result witness (the established guard): post GPR must equal
     pre−1 (`dec`), pre+1 (`inc`), or 0−pre (`neg`) mod 2^32, else
     "uncovered — the record does not witness the result";
   - `dec`/`inc`: demand PF/ZF/SF from the result and
     OF = (result == 0x7fffffff) for dec, OF = (pre == 0x7fffffff)
     for inc; **do NOT demand CF** (SDM: INC/DEC leave CF untouched —
     the one semantic difference from the covered `sub`/`add`
     theorems, and the reason they must not be reused);
   - `neg`: demand PF/ZF/SF from the result, CF = (pre != 0),
     OF = (pre == 0x80000000).
   My repro ran exactly these theorems on the retained records: oracle
   sat / lifted unsat → artifact record.
2. `run.py flag_spec` + `flag_image_check`: cover memory operand
   images (gaps M1/M2) — the operand value is recoverable per record:
   effective address from the record's own GPR image, byte image from
   the deterministic seeded page both sides replay (harness case
   pages), and for writing forms (`dec/sub [mem]`) the result is
   additionally witnessed by the write log entry ("cross-checkable
   from the write log", glm2-d2client-widen5 NEXT). Keep the
   conservatism: unknown addressing/segment forms stay uncovered.
3. Pin updates (root): `tests/glm_wave2/d2client_widen6_test.py`
   FAIL_ENTRY/FAIL_SEED/FAIL_WHY + NONPASS seed 2 and verdict
   (`fail` → `record-artifact`); `tests/glm_wave2/
   canonical_corpus_report_test.py` `named_fails` → `{}` (plus its
   refresh prose: DIVERGED 1 → 0, RA 35 → 36, and the attribution
   "memory-form gap" → "uncovered unary `dec` producer; memory forms
   are probe witnesses"); `docs/fleet/D2CLIENT_WIDEN6.md` §verdict
   table; `docs/fleet/FLAG_POLICY.md` covered-set sentence + evidence
   table row. Expected numeric effect (§4): corpus DIVERGED 1 → 0,
   RECORD-ARTIFACT 35 → 36, rows 7827 unchanged; the three probe
   witnesses (§4.1-3) classify mechanically at any future doubled-window
   rerun.
4. The row itself needs NO lifter change: the seed re-converges by
   40001 and the stream is byte-identical; the defect is a stale
   recorded image, exactly the class the policy names.

## Verify

```
$ python3 tools/repo_guard.py tree          # clean (0 violations)
$ nice -n 10 python3 tests/glm_wave2/canonical_corpus_report_test.py   # 38 tests OK
$ nice -n 10 build/venv/bin/python build/w81-flagpolicy/repro.py       # §3 transcript
$ nice -n 10 python3 build/w81-flagpolicy/blast.py                     # §4 transcript
```
