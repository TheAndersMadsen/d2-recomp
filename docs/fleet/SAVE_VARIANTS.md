# Save variant matrix — authored .d2s parser coverage

2026-10-08, wave 44 `glm2-save-variant-matrix`. Coverage matrix for
`runtime/src/d2s.c` across AUTHORED format variants: every fixture is built
in-test by an independent LSB-first bit-writer (`tests/glm_wave2/
save_variant_matrix_test.c`); the production serializer never produces a
test input, so no outcome is round-tripped through the code under test.
Checksums come from an in-test rotate-left sum (formats.md §8).

## Matrix (case × expected × actual)

All rows ran 2026-10-08 under GCC 16.1.1 and Clang 22.1.8 (aarch64),
`build/glm2-save-variants/run-fDZnGUAt` (plus ASan+UBSan run
`run-S85Pm26k`). "PASS" = actual matched expected on both compilers;
exact byte lengths are asserted in-test.

| case | variant | expected | actual |
|---|---|---|---|
| classic_minimal | v96 classic, 1 stat, empty item+corpse | OK; 811 B; stat {12,42}; no tail | PASS |
| expansion_minimal | status 0x20, no merc/golem | OK; 816 B; tail, no merc/golem | PASS |
| expansion_merc_simple | merc_seed≠0 + "jf" JM list | OK; merc=1 simple | PASS |
| expansion_golem_simple | "kf" flag 1 + tree | OK; golem=1, dur exact | PASS |
| expansion_merc_golem | merc list + golem, max_dur 0 | OK; no current-dur field | PASS |
| ear_only_no_db | ear only, NULL db + REJECT policy | OK; ears bypass db | PASS |
| extended_magic_armor | magic armor + 1 socket gem | OK; prefix/suffix/defense/mod raw exact | PASS |
| socketed_parent_two_children | sockets_filled=2, max_dur 0 | OK; 3 records, children linked | PASS |
| corpse_one_item | corpse 1 + 12-B block + item | OK; block bytes exact; died bit | PASS |
| stats_empty_list | terminator only | OK; 0 stats, pad 0 | PASS |
| stats_byte_edge | 7×32-bit stats = 37 B exactly | OK; 844 B; pad 0; values exact | PASS |
| stats_multibyte | 10/21/32-bit stats, pad value 5 | OK; raw values + pad kept | PASS |
| header_fields_skills_echo | status/progression/class/level | OK; echoed; 30 skill bytes exact | PASS |
| version_89_1_08era_rejected | version 89 (1.08 era) | ERR_VERSION; **gap GAP-1** | PASS |
| version_92_1_09d_rejected | version 92 (1.09d) | ERR_VERSION; **gap GAP-1** | PASS |
| version_97_future_rejected | version 97 | ERR_VERSION | PASS |
| magic_corrupt_rejected | magic byte flipped | ERR_MAGIC | PASS |
| size_field_wrong_rejected | size field +1 | ERR_SIZE | PASS |
| checksum_body_corrupt / _field_zeroed / _valid | stale or zeroed cksum; valid file | strict ERR_CHECKSUM ×2; lenient OK ×2; valid OK, agrees with d2r_d2s_checksum | PASS |
| npc_tag_missing | "w4"→"x4" (re-checksummed) | strict ERR_MAGIC; lenient OK | PASS |
| classic_with_expansion_tail | classic + appended tail | strict ERR_SIZE; lenient OK | PASS |
| stats/skills/item_list tag bad | "gf"→"gx", "if"→"xy", "JM"→"km" | ERR_MAGIC ×3 | PASS |
| expansion_without_tail | status 0x20, stream ends at corpse | ERR_TRUNCATED (clean) | PASS |
| merc_list_without_merc_seed | "jf" list with merc_seed 0 | ERR_MAGIC ("kf" gate) | PASS |
| golem_flag_2_rejected | flag byte 2 | ERR_BAD_VALUE | PASS |
| ear_name_12_byte_edge | 12-char ear = 176 bits | OK; record ends on byte edge, pad 0 | PASS |
| ear_name_max15 | 15 chars (D2R_D2S_MAX_NAME) | OK | PASS |
| ear_name_16_rejected | 16 chars | ERR_LIMIT (clean) | PASS |
| item_pads | authored pad 5 / pad 0 | OK; pad bits kept verbatim | PASS |
| mod_variants | empty; param+value (107); chained 17/18 | OK; ids/params/raws exact | PASS |
| item_optional_fields | jav/tbk/bks/runeword/set×2/rare sparse | OK; every optional field exact | PASS |
| item_negatives | bad record magic; all-space code; extended ear; quality 0/10; unknown code both policies | ITEM / ITEM / ITEM / BAD_VALUE ×2 / OK+ERR_UNKNOWN_ITEM | PASS |
| oversized_counts | 8193 and 0xFFFF trees; corpse 2 | ERR_LIMIT ×3 | PASS |
| stat_limits | 513 stats; unknown stat id 499 | ERR_LIMIT; ERR_SCHEMA | PASS |
| truncation_matrix | 962-B full save, every cut 0..961, lenient+strict | 1922/1922 cuts rejected cleanly; 764→ARG, 765→TRUNCATED | PASS |
| bitflip_fuzz_survives | 2000 deterministic LCG body flips | no crash; doc freeable every iter | PASS |

`save-variant-matrix: PASS (38 cases, 113 checks, 0 failures)` — both
compilers (175 checks in `--emit` mode: 58 authored fixtures dumped per
compiler as byte-exact reproducers under the run dir).

## Reproduction (repository root; unique output dir per run)

```sh
out=$(mktemp -d build/glm2-save-variants/run-XXXXXXXX); mkdir -p "$out"
for cc in gcc clang; do
  $cc -std=c11 -O0 -g -Wall -Wextra -Werror -Iruntime/include \
      -o "$out/$cc" tests/glm_wave2/save_variant_matrix_test.c \
      runtime/src/d2s.c runtime/src/address_space.c
  timeout 120s "$out/$cc"
done
```

Link set = the shipped d2s test lane (Makefile generic rule: test + `d2s.c`
+ `address_space.c`); nothing invented. Optional `--emit DIR` dumps each
authored fixture (58 `.d2s` files) for offline inspection. Also green on
both compilers at `-O1` ASan+UBSan (`detect_leaks=1`, run-S85Pm26k).
Negative control: one flipped expectation in a private copy exits 1 naming
the check (`negctl-7Xj40K4e`), so the oracle binds.

## Coverage gaps (parser rejects; not fixed — proposals would be for owners)

- **GAP-1 — pre-96 save versions.** Any structurally valid 1.09d-era
  (version 92) or 1.08-era (version 89) save is rejected `ERR_VERSION`;
  `d2r/d2s.h` scopes the parser to "version 96 = 1.10..1.14d" by design.
  Reproducer: `--emit` fixtures `version_92_1_09d_rejected.d2s` /
  `version_89_1_08era_rejected.d2s` (same-named cases). Matters only if
  legacy-save import becomes a goal; until then a documented boundary.
- No other authored variant that the 1.10+ format docs call legal was
  rejected: no suspected parser bug, hence no production proposal.

## Honesty note

This is **authored-format coverage**: every byte is synthetic, built from
the documented format facts (docs/research/formats.md §8, `d2r/d2s.h`), and
proves how the parser treats those variants — nothing more. It is **not**
evidence about any real save beyond the existing sealed-run milestones
(w28 `REAL_SAVE_PARSE`: 2 sealed SaveHero saves parse + byte-exact
round-trip; w41: 12/12 full parses/round-trips per compiler). Real 1.09d
behavior claims would need a real 1.09d save, which this lane never had.
No boot, no gameplay, no Blizzard bytes in tracked files.
