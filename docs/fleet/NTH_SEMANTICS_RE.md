# NTH_SEMANTICS_RE — how 1.14d resolves duplicate AnimData names (wave 44)

Status: DONE 2026-10-08. Suite: `tests/glm_wave2/nth_semantics_re_test.py`
(stdlib; real tier SKIPs without d2data.mpq). Method: Ghidra 12.1.4 on a
reflinked 1.14d sandbox (sha256 `631066c1649c…d658`; build/, gitignored).

## The consumer chain (1.14d monolith addresses)

- DATATBLS init `0x619300` runs the AnimData loader `0x66a770` once and
  stores the table in global `0x96c8a4` (getter `0x611d20`). Table layout:
  `{raw ptr; bucket[256] each -> &bucket count; default record}` = 4 +
  1024 + 160 = 0x4a4 bytes. The default record (table+0x404) is zero-named,
  frames 0x800, speed 0x100 (= 25 fps), 144 zero events.
- THE lookup `0x66a8f0` (query name in a register arg, record ptr out):
  (1) uppercase the query in place; (2) hash = sum(query bytes) & 0xFF —
  the landed d2r_animdata_hash rule; (3) walk table->bucket[hash] in file
  order (u32 count first, 160-byte stride); (4) fatal (AnimTbls.cpp
  217/218) if query or record name strlen > 8; (5) compare the first 8
  bytes as two u32s and return the FIRST match, else NULL. **No nth/index
  parameter exists — duplicates cannot be picked by position.**
- Closed caller set (reachable only via the getter): `0x66a9b0` composes
  the 7-char <token><mode><wclass> name and returns the record or the
  default record on miss; `0x66aa80` returns frames / speed /
  first-trigger-frame (first nonzero events byte, capped at
  min(frames,144)), filling the defaults on miss; `0x66aa20` writes a
  speed INTO the first-match record (no direct callers left).
- Consumers, all AnimData-field-only: duration gate `0x62a710` computes
  `(256*frames) / (((stat93+100+stat68)*speed)/100)` game frames (45 on
  miss; trailer dropped); Units.cpp apply `0x623f50` scales the cached
  record speed by clamped stat percentages; `0x620f00` caches the record
  pointer on the unit (+0x50); `0x650f00` precomputes monstats speeds.
  NONE reads the COF anim_rate (u16 @ 24) — nothing in the chain does.
- COF side: path builders `0x46f490` (monsters) and `0x5034b0` (chars and
  monsters) emit only `<root>\<token>\COF\<token><mode><wclass>.COF`; the
  cache (`0x46dc40` lookup / `0x46dcc0` load) keeps the raw COF and
  validates only direction-count <= 64 — the nested `vm\cof\vm\` copies
  are unreachable at runtime in 1.14d.

## Selection rule (testable pseudocode)

    resolve(name):
        key = upper(name)[:8] zero-padded to 8 bytes
        for rec in bucket[sum(key) & 0xFF] in file order:
            if rec.name[0:8] == key: return rec   # FIRST match == nth0
        return default_record                     # frames 0x800, speed 0x100

## PREDICTED vs OBSERVED — all 7 duplicate names (records in file order)

| name | nth0 spd | nth1 spd | std rate | nested rate | OBSERVED (lanes) | PREDICTED |
| --- | --- | --- | --- | --- | --- | --- |
| VMA1HTH | 256 | 232 | 232 | 256 | std↔nth1 nested↔nth0 | nth0 256 |
| VMDDHTH | 256 | 256 | 256 | 256 | clean nth0 | nth0 256 |
| VMDTHTH | 256 | 256 | 256 | 256 | clean nth0 | nth0 256 |
| VMGHHTH | 192 | 184 | 184 | 192 | (new) std↔nth1 nested↔nth0 | nth0 192 |
| VMNUHTH | 224 | 184 | 184 | 224 | (new) std↔nth1 nested↔nth0 | nth0 224 |
| VMS1HTH | 200 | 160 | 160 | 200 | std↔nth1 nested↔nth0 | nth0 200 |
| VMWLHTH | 224 | 256 | 256 | 224 | (new) std↔nth1 nested↔nth0 | nth0 224 |

## VERDICT

Record resolution is NAME-KEYED FIRST MATCH: the game consumes the nth0
record (file order) for every name and every COF copy; nth1 records are
dead data at runtime. The lanes' rate pairings are real but export-time:
nested rates equal nth0 speed, standard rates equal nth1 speed, yet the
standard rate field is never read — timing comes from the record.
Falsifiable differential: the vampire plays A1 at 256 (not 232), S1 at
200 (not 160); boot-level confirmation out of scope (boot lane sovereign).
Events are identical per name — the landed trigger tables stand as-is.
(The suite pins all 14 COF sha256s, rates, unknown1 signatures, keyframes
== shared events, and the rule's nth0 pick, gcc AND clang.)
