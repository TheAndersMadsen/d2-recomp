# chars_cof.d2 — container characterization (wave 44, glm2-chars-cof-pack)

Status: DONE 2026-10-08. Suite: `tests/glm_wave2/chars_cof_pack_test.py`
(13 stdlib unittests; embedded C harness, gcc AND clang, links the
SHIPPED runtime/src/cof.c). Evidence: `build/glm2-chars-cof-pack/run-*`
(manifest + summary + facts; regenerable). Facts below are corpus-wide.
Provenance: d2exp.mpq block 7420 @ 0x09F8ACBE, csize 145,482, fsize
1,278,822, EXISTS|COMPRESS; sha256 `6c1aa967…86cf`, FNV `cf0d09cd`.

## Container format (discovered; 754 records, walk closes exactly at EOF)

No file header, no count, no listfile — just back-to-back records:

    record = u32 0xFFFFFFFF   record magic
             u32 0            zero in every record
             u32 size         COF body length (exact)
             char[8] name     7 chars [a-z0-9] + NUL, e.g. "bawlhth"
             u32 0xFFFFFFFF   body magic
             uint8[size] cof  a COMPLETE .cof image (28-byte header,
                              9·L layer records, F keyframes, D·F·L priority bytes)

`size` == 28+9L+F+D·F·L for every record: a packed superset of the
loose COFs — a LoD-shipped "COF pack", not an MPQ itself.
## Corpus (754 records, 754 distinct names)

tokens: ba 150 / ai 138 / am 95 / so 94 / ne 94 / pa 91 / dz 92 · 112
(token,mode) pairs (5-class subset 79 == cof-anim's pin) · 14 weapon
classes · 19 modes · layers {1:14, 8:392, 9:290, 10:58} · dirs
{16:752, 8:2} · frames 1–28 · anim_rate 64–288 · version 20 · pad 0.

## Independent cross-check (fleet rule: two independent parsers)

C = own container walker + SHIPPED d2r_cof_parse per body; Python =
independent walker + reader. Canonical per-record fact lines (header
fields + layers + keyframes + full-priority FNV) compared verbatim:
C-vs-Python 754/754 records 0 mismatches; gcc == clang == fresh rerun
facts sha256 `ec75700f…196f` (×3); truth tier (authored fixtures,
never skips): deep agreement + truncate-all-190 and garble-all-190
sweeps — verdicts AND facts byte-identical at every offset.

## d2char.mpq cross-check + AnimData join

524/524 corpus COFs byte-identical inside the pack (sha256 each);
0 d2char-only; pack-only = ai 138 + dz 92. AnimData.d2: 524/524 class
records join their row (speed == anim_rate, frames == frames_per_dir,
keyframes == event row, tail zero); ai/dz have NO AnimData keys.
Priority-row permutation holds for all 754 (extends cof-anim's 524).

## Samples decoded (8 of 10 pinned; suite pins soscbow/bawl1js/amwk1hs)

| name | L/F/D | rate | box | unknown1 | sha256-16 |
| --- | --- | --- | --- | --- | --- |
| soscbow | 8/14/16 | 256 | -82..54, -92..6 | 0x7ffdf000 | fd5f8e2d78534e0a |
| bawlhth | 8/8/16 | 168 | -56..35, -90..10 | 0x7ffdf000 | b6902552f5aa50a8 |
| bawl1js | 9/8/16 | 168 | -96..87, -106..10 | 0x7ffdf000 | 56772a23d74553db |
| amwk1hs | 9/8/16 | 256 | 4344688..1240876, 4207807..0 (!) | 0x7ffdf000 | 6d6a55cc7fbde124 |
| pakk1hs | 9/12/16 | 256 | -89..61, -118..12 | 0x9c00 | d8e934e4ead3e8e0 |
| airn2ht | 8/8/16 | 256 | -111..104, -84..15 | 0x92f900 | ae57ac49fcb8c088 |
| aia1bow | 8/16/16 | 256 | -64..42, -93..7 | 0x92f900 | d376bdfce3676d24 |
| dzkkbow | 8/12/16 | 256 | -58..57, -93..8 | 0x2f1f900 | 0060f251f3a9be76 |

## Findings / unknowns

- `unknown1` = 16 distinct pointer-like values (0x7ffdf000 ×322 — the
  classic XP PEB address — 0x92f900 ×100, …): leaked generator
  addresses, present verbatim in d2char.mpq's loose COFs too.
- `amwk1hs` is the only record with garbage bounds (min>max). Per-layer
  weapon_class may differ from the name's class (real COF property).
- Unknown: in-game purpose of ai/dz (full mode sets, 8–10 layers, no
  AnimData rows); loader path — no literal "chars_cof" in either 1.14
  monolith (grepped Game.exe/BNUpdate.exe/sidecars).