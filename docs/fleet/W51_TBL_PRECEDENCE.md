# W51 named-string consumer precedence

Implemented in the actual USER32 native key consumer. The additive
`d2r_user32_text_tables` set and `d2r_user32_text_out_key_tables` /
`d2r_user32_text_extent_key_tables` APIs resolve named keys in patch >
expansion > base order before the existing byte widening, font/DC6 and
raster stages. The first lookup success wins, including empty values and
values too long to render; render errors never select a lower table.
Missing tables are skipped. All misses return ERR_KEY, preserving extent
outputs and pixels; draw metrics are cleared.

The table set, opened handles and backing bytes are borrowed, immutable
for the duration of each call, and never retained or freed. Each table is
optional. The new APIs ignore ctx->strings. Existing single-table entry
points delegate through a temporary base-only set; context layout and
existing function signatures are unchanged. No initialization changes or
other-owner edits are required for existing callers.

Compatibility policy: a leading # retains the reader's strict decimal
record addressing, scoped only to the explicit base table. No table search
or original-engine numeric ID offset is inferred. Empty keys use ordinary
lookup. This is the existing native consumer policy, not an implementation
of the original wrapper's empty-key special case, string conversion, or
allocated diagnostic missing-name fallback. W47 establishes named ordering;
W48 and W50 document the deliberately distinct native reader policies.

## Focused evidence

Ownership was checked in fleet statuses/outboxes before writing. The prior
USER32 adapter owner and W50 consumer owner were terminal; no active
collision was found. tbl.c/h and font_tbl.c/h were read only.

`nice -n 10 python3 tests/astra_wave51/tbl_precedence_test.py` (exit 0):

```text
gcc ASan+UBSan: PASS (144 queries; 8 table-presence combinations)
clang ASan+UBSan: PASS (144 queries; 8 table-presence combinations)
ARTIFACTS: /srv/dev/.t3/worktrees/d2-recomp/t3code-0a611284/build/w51-tbl-precedence/run-0_uvpjaf
FROZEN: source closure; drift none
```

The stdlib driver freezes source/header/test inputs, compiles serially with
C11 -Wall -Wextra -Werror and ASan+UBSan, and records exact commands, hashes,
outputs and drift checks in manifest.json. Authored tables overlap with
explicit different expected values. All eight presence combinations cover
patch/expansion/base selection, fallback-only names, empty and embedded-NUL
values, signed bytes, case-sensitive and total misses, length rejection,
empty keys, legacy # forms, NULL keys, NULL sets and absent tables. Each
query uses both actual production consumer entry points. Reused W50
assertions verify independently expected width, height, glyph cells,
nonidentity frame mapping, exact pixels, background and pitch padding.
Fixtures contain no game-derived bytes. The script relies on the frozen
W50 harness template and fails explicitly if its expected interface changes.

`nice -n 10 python3 tests/astra_wave50/tbl_consumer_test.py --real` (exit 0):

```text
gcc ASan+UBSan: PASS (53 queries; 8 tables)
clang ASan+UBSan: PASS (53 queries; 8 tables)
ARTIFACTS: /srv/dev/.t3/worktrees/d2-recomp/t3code-0a611284/build/w50-tbl-consumer/run-7j3irhs_
FROZEN: source closure and requested real-table hashes; drift none
REAL COVERAGE: 35 bounded queries / 6 frozen tables
```

W50's unchanged driver creates its own unique build/w50-tbl-consumer output;
its real bytes remain ignored. This is single-table regression coverage,
not real multilingual table-set coverage. Prior W50 limits still apply:
21 real renders, eight length rejections, six misses; authored glyph assets.

`python3 tools/repo_guard.py tree` (exit 0):

```text
repo_guard: clean — no Blizzard binaries/assets tracked (0 violations)
```

No git writes, agents, schedules, aggregate builds, new game boots,
extraction, or production activation. Aggregate build health is delegated
to its owner and not claimed here. No original engine rerun was necessary.

## Owner proposal

A future language-loader/caller owner can construct an explicit set from
already-opened tables and opt into the new consumer pair, keeping buffers
alive for each synchronous call. Existing callers require no change.
This lane does not select languages, open archives, attach sets to HDCs,
or activate production calls. Next: root review the API and let the
caller owner adopt it when that lifecycle is grounded.
