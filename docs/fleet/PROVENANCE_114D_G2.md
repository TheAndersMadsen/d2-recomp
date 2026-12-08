# PROVENANCE_114D_G2 — gap G2(a) closed: the BNUpdate delta decoder

Status: COMPLETE, 2026-10-15, `t3/configure-recurring-scheduler-tick`
(on top of G1, `876f59fa`). Executes option (a) of the G-table row G2 in
[PROVENANCE_114D.md](PROVENANCE_114D.md) §5: finish the BSDIFF-style
delta operand decode in `tools/mpq.py` and re-derive the delta-terminal
targets the intake skipped. Lane bounds: nothing booted; `build/`
untouched except scratch probes under `build/g2-delta*/` (analysis only);
the fresh G1 tree `priv/game/1.14d/reextract-2026-10-15/` was only ever
READ; all new artifacts live in `priv/game/1.14d/delta-2026-10-15/`.

**Verdict: G2(a) CLOSED.** Every one of the 1,232 patch.lst targets now
has proven 1.14d bytes: 1,068 by full payload (unchanged from G1) and
**164 delta-terminal targets by delta decode** — 165 of 228 delta steps
applied with **0 decode failures**, 0 unresolved targets, 0 carryover
guesses. The decoder is validated byte-exact against the patcher's own
behavior (§3), against **112 retail ground-truth (source, result) pairs
with 112/112 byte-exact** (§4), including independent re-derivation of
the wave-21 known-good `armor.txt`/`weapons.txt` bytes. What G2 does NOT
change: no
retail 1.14d reference hash exists (G3 still open) — the bytes are now
proven by the patcher's own programs, not by an independent retail
artifact.

## 1. The format, fully decoded

Recovered from BNUpdate.exe 2.72 (the 1.14d patcher's own updater,
sha256 `4c720560d0481b0e…`, ~10 KB of apply code at `0x4072d0`
(wrapper/CRC/pre-pass), `0x407570` (interpreter 1), `0x407730`
(interpreter 2), operand readers at `0x4075b9`/`0x4079f0`), then
validated against every delta step with a CRC-identified source.

```
delta payload (after the 24-byte wrapper, mpq.split_bsdelta):
  u32 len_ctrl   control stream: interpreter-1 program
  u32 len_diff   diff stream:     interpreter-2 correction script
  (payload is exactly 8 + len_ctrl + len_diff bytes)

apply (mpq.bsdelta_apply):
  1. crc32(source, src_size) must equal the wrapper's src_crc32
  2. T = src_size-sized copy of the source, differentiated backward in
     16-bit words:  T16[i] -= T16[i-2]  for i = src_size-2 down to 2
     (0x407433 allocates local_10 = the wrapper's src_size bytes)
  3. interpreter 1 over the control stream — u16 LE token,
     flags = token >> 14, size = token & 0x3FFF, one shared source
     cursor `spos` (advanced by every op):
       0x0000 literal    append the next `size` ctrl bytes; spos += size
       0x4000 copy       spos += seek; out += source[spos:spos+size]
       0x8000 add        spos += seek; append `size` bytes as a chained
                         16-bit running sum over T:
                         acc = out16[-2] + T16[spos+k] per 2 bytes
       0xC000 zero-fill  append `size` zero bytes
     seek = signed varint applied before the op; width by the top bits
     of the first byte (1/2/3/4 bytes, 7/14/21/29-bit values, sign at
     bit 6/13/20/28 — magnitude bit-packed little-endian)
  4. interpreter 2 over the diff stream (only when non-empty) —
     UNSIGNED varints, explicit output offsets:
       while (v = uvarint) != 0:
           acc += v; off = uvarint; out16[off] += acc
           while (s = uvarint) != 0: off += s; out16[off] += acc
  5. output = result_size bytes
```

The `40 xx` bytes the 2026-10-07 probes correlated with the diff stream
are the high byte of the u16 token (`0x40` = copy-flag | length hi
bits); the "2-byte trailer" is interpreter 2's zero terminator. The
 ElemTypes walkthrough in [mpq-notes](../research/mpq-notes.md) was
correct as far as it went: `b6 40 00` = copy 182, seek +0.

Implementation: `tools/mpq.py` `bsdelta_apply()` (+ `split_bsdelta`,
`_bsdelta_svarint`, `_bsdelta_uvarint`), clean-room from the
disassembly. Unit tests: `tools/test_mpq.py` §13 — synthetic streams
for every op and every operand width class (positive and negative),
the running-add chain over a hand-computed differentiated source,
diff-script offsets/strides/addend chains, and 16 malformed-stream
negatives (truncated tokens/operands, literal/copy/add bound
violations, odd add size, output length mismatches, unterminated
scripts, trailing stream bytes). `python3 tools/test_mpq.py` → all
tests pass.

## 2. The delta pass (tools/fleet/g2_delta.py)

`python3 tools/fleet/g2_delta.py --pack PACK
 --fresh priv/game/1.14d/reextract-2026-10-15
 --out priv/game/1.14d/delta-2026-10-15`

Reads the fresh G1 tree's 10 data MPQs (the 1.00-era delta-source
universe) and the LoD 1.14b tome's `patch_d2.mpq`; re-walks every
patch.lst chain with BNUpdate's CRC dispatch (a delta applies only when
its `src_crc32/src_size` matches the current content or a universe
copy; otherwise the native patcher would skip it). Writes only under
`delta-2026-10-15/`: `G2_DELTA_REPORT.json` (per-target provenance,
every chain step, before/after hashes) and `decoded/<target>` for the
healed members.

| Measure | G1 intake (before) | G2 delta pass (after) |
|---|---|---|
| patch.lst targets | 1,232 | 1,232 |
| full-payload finals | 1,140 steps won / 1,068 targets | 1,068 targets (unchanged) |
| delta steps | 228 skipped (181 source-identified, 47 not) | **165 applied, 0 decode failures**, 63 inapplicable |
| delta-terminal targets | 164 kept unverified 1.14b bytes | **164 proven** (see below) |
| unresolved targets | 0 (audit-era count: 6) | **0** |
| 1.14b-byte members | 246 of 1,227 (G1 census) | 160 delta-terminal members PROVEN correct, 4 healed, 82 full-payload finals whose 1.14d content legitimately equals the 1.14b file |

The 228 steps close as: **165 applied** (each source CRC-verified
before decode), **63 inapplicable** = 47 steps whose source version was
never shipped in the pack (BNUpdate's "upgrade from any 1.00+" chains;
the intermediates do not exist in any archive we hold) + 16
alternative-chain steps already satisfied (the target was already at
its final version when the duplicate LoD/classic line was reached). No
target's final depends on an inapplicable step.

The 164 delta-terminal targets (a target whose chain ends on an applied
delta, matching G1's 164 fallback-base targets):

* **160 PROVEN-SAME** — the decoded 1.14d result is byte-identical to
  the bytes the fresh tree already carries (and all 160 of those bytes
  are 1.14b-patch content: for these targets the 1.14d delta output
  legitimately equals the 1.14b file). Previously "unverified 1.14b
  bytes"; now machine-proven correct.
* **4 HEALED** — the stored bytes were stale 1.14b content (4/4:
  `invscl.DC6`, `3dnuhth.cof`, `GAONHTH.COF`, `OpenBetaLogo.dc6`);
  the decoded 1.14d bytes are written to
  `delta-2026-10-15/decoded/` (2 `.dc6`, 2 `.cof`). The retained live
  tree `priv/game/1.14d/patch_d2.mpq` and the frozen fresh tree are NOT
  modified; adopting the healed bytes into a rebuilt patch layer is a
  follow-up lane decision.

The audit's "138 members are 1.14b bytes" figure was the RETAINED
archive's census (the fresh G1 tree counts 246); on the delta-terminal
question both pictures close the same way: every delta-terminal member
is now either proven-correct or has its corrected bytes derived and
written.

## 3. Why the decode is trusted

1. **Source of truth is the patcher itself** — the semantics were
   transcribed from BNUpdate.exe's apply code (addresses above), not
   inferred; every constant in `bsdelta_apply` maps to an instruction.
2. **165/165 applied steps structurally clean** — every applied delta
   decodes through the exact program to exactly `result_size` bytes,
   consuming its streams exactly. 0 failures. (The 63 inapplicable
   steps never decode: no shipped archive holds a CRC-matching
   source.) The §4 pair validation adds 112 retail ground-truth pairs
   decoded byte-exact.
3. **Dual-chain convergence** — 14 targets ship the same target's delta
   twice (classic and LoD chains from DIFFERENT 1.00-era sources);
   both decode to byte-identical results (e.g. `charstats.txt`:
   1,520-byte d2data source and 1,973-byte d2exp source → identical
   3,360-byte outputs).
4. **Byte-equality against independently verified bytes**:
   * the 160 proven-same members (above);
   * the 112 retail ground-truth pairs (§4);
   * `armor.txt` decodes to `d8a4827d…` and `weapons.txt` to
     `05a938e3…` — exactly the wave-21 "good shadow" bytes G1 §2
     verified as the correct retail excel shapes (204×164 / 308×166);
   * `ElemTypes.txt` (the 2026-10-07 hand-verified pair) still decodes
     byte-exact to the 1.14b copy.
5. **Unit tests** pin every op, every operand width class, and 16
   malformed-stream rejections (§1).

## 4. The decisive pair validation — 112 retail ground-truth pairs

Structural cleanliness (§3.2) does not prove the decoded BYTES are what
BNUpdate produces. The decisive check pairs each delta with BOTH sides
known from retail bytes:

* **source** — a member of the 1.14b installer tomes (`patch_d2.mpq` or
  one of the ten base MPQs) whose CRC32+size match the wrapper's
  `src_crc32/src_size` — exactly the bytes BNUpdate's own CRC gate
  would dispatch on;
* **result** — the 1.14b `patch_d2.mpq` member of the delta's target
  when its size equals the wrapper's `result_size` (most 1.14d delta
  chains legitimately end on 1.14b-identical content; §2).

`python3 tools/fleet/g2_pair_validation.py --pack PACK --out
priv/game/1.14d/delta-2026-10-15` (committed this round; finished from
the cancelled session's scratch probes under `build/g2-delta/`) walks
all 228 delta payloads, resolves 227 sources by CRC in the 1.14b tomes,
and forms **112 pairs**. The 116-payload remainder: 1 payload with no
CRC-matching source anywhere, and 115 source-identified payloads whose
1.14b result member is absent or a different size — including the four
§2 healed targets, whose 1.14d result legitimately differs from the
1.14b bytes.

Results (run 2026-10-15, P1 hash pins MATCH):

| decoder | pairs byte-exact |
|---|---|
| **committed `bsdelta_apply` (HEAD, post-`200ab5a0`)** | **112/112** |
| independent disassembly transcription (scratch `decoder.py`) | 112/112 |
| pre-fix `3cbfe4ea` (result_size-sized T) | 109/112 |

The three pre-fix failures are precisely the shapes the `200ab5a0`
T-buffer fix addresses, failing exactly as that defect predicts:

| pair (src → result) | shape | pre-fix failure |
|---|---|---|
| classic `Levels.txt` (50,498 → 66,615) | even source → odd result: differentiation starts on the wrong word parity | first divergence at offset 51,172 |
| LoD `levels.bin` (94,168 → 74,532) | shrinking delta; add window [82,874:82,918) past result_size, inside src_size | "add outside differentiated source (74532)" |
| LoD `monstats.bin` (496,804 → 311,220) | shrinking delta; add [372,026:372,036) | same |

Post-fix all three decode byte-exact. `tools/test_mpq.py` §13 now pins
both shapes synthetically (a 32→24 shrinking delta; an even→odd
parity-flip delta over a distinct non-arithmetic source) — each passes
at HEAD and rejects under the pre-fix decoder, so the fix cannot
silently regress.

One committed-vs-transcription divergence remains, deliberately: an
ADD as the first output op. The transcription seeds `out16[-1] = 0`
(the native patcher reads uninitialized allocation slop there); the
committed code rejects the stream instead. No retail payload exercises
that shape (all 228 decode clean under the committed code, which fails
loud on it), so the strict behavior stands unless a real stream shows
otherwise.

**Verdict: the committed decoder reproduces every exercisable retail
ground-truth pair byte-exact — 112/112, zero mismatches — and the
pre-fix variant fails exactly the 3 pairs its known defect predicts.
The G2(a) decode is validated against Blizzard's own patch programs,
not just against itself.** Per-pair rows land in
`G2_PAIR_VALIDATION.json` under `--out` (§6).

## 5. Residuals

* **63 inapplicable delta steps** — dead code for this upgrade path
  (source versions not shipped / alternative chains); listed per step
  in `G2_DELTA_REPORT.json`.
* **The diff-stream checksum**: interpreter 2's scripts end in their
  zero terminator and no separate checksum is verified by the apply
  code; the shared `47 32 2a 2f 00 00` tails across the
  bord1/bord11/bord12 family parse as ordinary (zero-value) script
  groups under the rejected-trailing-bytes rule, so they are consumed,
  not metadata. They never affect decoded output.
* **G3 (retail reference hash) remains open** — G2(a) proves the bytes
  come from Blizzard's own patch programs; it does not produce an
  independent retail artifact hash.
* `tools/intake.py` itself is unchanged (its walk still skips deltas
  so fresh full extractions keep G1 semantics); the delta pass lives in
  `tools/fleet/g2_delta.py`.

## 6. Reproduction

```
python3 tools/test_mpq.py                       # decoder unit tests
python3 tools/fleet/g2_delta.py --pack PACK \
    --fresh priv/game/1.14d/reextract-2026-10-15 \
    --out priv/game/1.14d/delta-2026-10-15      # exit 0 = clean pass
python3 tools/fleet/g2_pair_validation.py --pack PACK \
    --out priv/game/1.14d/delta-2026-10-15      # 112/112 pairs, exit 0
```

Run 2026-10-15 (re-run after the interpreter-2 signed-addend fix and the
src_size-sized differentiation-buffer correction; see git history):
P1 hash pins MATCH; exit 0; report
`priv/game/1.14d/delta-2026-10-15/G2_DELTA_REPORT.json`; 4 healed
members under `decoded/`. Pair validation same day: 112/112 byte-exact,
`G2_PAIR_VALIDATION.json`.

The G-table row in [PROVENANCE_114D.md](PROVENANCE_114D.md) §5 becomes:
**G2 CLOSED (via (a))** — the delta decoder is finished and every
patch.lst target's 1.14d bytes are derived from Blizzard's own patch
programs; G3 stays the open authenticity gap.
