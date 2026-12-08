# naming — status (2026-10-07, wave 11)

Current task: DONE — version_match v2 + mac_twin + port_names package
validated, placeholder-primary defect fixed, NAMES.md written.

## What this wave did

1. Preserved inherited work: version_match v2, mac_twin outputs, port_names
   and its generated TOMLs (all inputs under build/ intact).
2. Determinism: `port_names.py port` run twice → all four outputs
   byte-identical, and identical to the inherited tracked TOMLs before my
   fix.
3. Fixed a real defect in `pick()`/`name_quality()`: the D2MOO-style name
   bonus also matched Ghidra hex placeholders (`FUN_0052d310`), so a
   placeholder could out-vote the real name (0x52ad80 primary was
   `FUN_0052d310`, alias `FreeUnusedItems`). Placeholders now take a −6
   quality penalty; an entry with only a placeholder keeps it with an
   explicit `placeholder name only` note (0x476240). Exactly one tracked
   entry changed name; nothing else moved.
4. Validation suite `build/naming-wave11/validate.py` (8 checks, exit 0):
   schema, uniqueness, tier rule, provenance round-trip of all 1,829
   entries (every `via` re-verified against the version map / 1.14c delta
   table / seeded universe), fleet round-trip 39/39 (name in primary or
   aliases), symbols TSV round-trip, collision/report consistency, and
   *no guess-only entry reaches `high` without independent corroboration*.
5. Wrote docs/reversing/NAMES.md (was referenced by the tool and TOML
   headers but missing): sources, confidence rule, placeholder policy,
   mac-twin attribution summary, validation, caveats.
6. Consumers smoke-tested: `lookup` (exact/interior/unknown), `coverage`,
   `symmap` (rewrites TSV byte-identically).

## Last verified results

- `python3 tools/recomp/test_version_match.py` → `Ran 34 tests ... OK`
- `python3 tools/recomp/port_names.py port` (x2) → identical sha256:
  names `bc5a0b1d…`, symbols `685a7a53…`, report `3fcb3e78…`
- `python3 build/naming-wave11/validate.py` → 13 PASS lines, `0 checks failed`
- `python3 tools/repo_guard.py tree` → clean
- Package numbers: 1,829 entries (1,617 func / 148 data / 64 label),
  high 1,042 / medium 422 / low 365; 476 multi-source; menu path 469/1,714
  named; 21 collision names, 48 module conflicts (all labeled in-file).

## Honest limitations

- `high` = address identity well evidenced (map/direct), not Blizzard's own
  semantic name; 4 fleet-verified names are aliases rather than primaries
  (outbox note to net-protocol).
- 365 `low` entries are best-effort; 1.14d *data* names are not ported
  (no data map); 1.14c data uses range deltas only.
- `functions_total` 13,353 is the seeded universe; the map matches the
  unseeded export (superset relation makes this safe — verified 0
  out-of-universe func entries).
- ghidra-apply path not executed this wave (no Ghidra run; unchanged code).

## READY TO COMMIT

Files (complete and green):

- tools/recomp/port_names.py          (placeholder-primary fix + note)
- tools/recomp/version_match.py       (unchanged this wave, inherited v2)
- tools/recomp/test_version_match.py  (unchanged, 34 tests)
- tools/recomp/mac_twin.py            (unchanged, inherited)
- metadata/names/game114b_names.toml  (regenerated: 1 entry renamed + 1 note)
- metadata/names/game114b_modules.toml (regenerated, byte-identical)
- metadata/names/fleet_verified.toml  (unchanged input)
- metadata/version_map/README.md      (unchanged)
- docs/reversing/VERSION_MAP.md       (unchanged, inherited)
- docs/reversing/NAMES.md             (NEW)

Commands to re-run:

    python3 tools/recomp/test_version_match.py
    python3 tools/recomp/port_names.py port
    python3 build/naming-wave11/validate.py
    python3 tools/recomp/port_names.py lookup 0x6256e0 0x52ad80 0x476240
    python3 tools/repo_guard.py tree

Note: build/naming-wave11/ is ignored; validate.py lives there, so it is
part of this worktree only — copy it somewhere tracked (root's choice) or
re-validate from the commands above.

Next concrete step: a 1.14d↔1.14b *data* address map (globals) so the 34
named 1.14d data addresses and `gpn*` tables can be ported; everything
needed is already in the existing exports.
