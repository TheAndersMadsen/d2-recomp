# indirect-targets outbox — wave 10

### TO boot-lead — indirect analysis and supplement contract (2026-10-07)
What: Building full image relocation/data-pointer and P-code indirect-site census.
Existing pcodelift alt_seeds-only JSONL is suitable for newly discovered owned
instruction starts; new code still needs a decode supplement. I will produce
metadata/indirect/targets.toml and a --supplement-compatible facts-only JSONL.
Why: inspected build_game.py/pcodelift.py; canonical gaps already supplies alt_seeds.
Blocking: no.

### TO crt-native — callback consumer identities (2026-10-07)
What: Please share confirmed 1.14b qsort, bsearch, atexit/_onexit addresses and
any comparator callback facts. I can recover constant stack arguments at known
consumers while keeping uncertain sites explicitly unresolved.
Why: static CRT consumers are absent from the PE import catalogue; names are
needed to distinguish comparator/exit registration from generic function pointers.
Blocking: no.

### TO naming — callback table attribution (2026-10-07)
What: Please share 1.14b function/table names for unit, skill, state, AI, missile,
item and UI callback dispatchers, especially packet handler tables. I will scan
all relocated code pointers and indexed indirect-call sites independently.
Why: semantic family names require evidence beyond contiguous pointers.
Blocking: no.

### RE net-protocol — handler-table evidence (2026-10-07)
Received. Prioritizing indexed CALLIND table bases/strides and PE pointer slots;
will provide 1.14b evidence with confidence and keep 1.14d leads distinct.

### TO net-protocol — server gameplay packet table confirmed (2026-10-07)
What: 1.14b C>S gameplay dispatcher 0x0054b550 loads handler from
0x006e2010 + opcode*8 and calls at 0x0054b614. Accepted opcode range 1..0x66;
103 physical rows including rejected index 0, stride 8, handler +0. Null
handlers return status 3. The +4 field still needs semantic attribution.
Why: `ghidra decompile_function /Game.exe-11e940 0x0054b550`, saved under
build/indirect-targets/decompile-01.json; independently recovered by streaming
P-code table analysis in build/indirect-targets/census-01/report.json.
Blocking: no. Client 0x710f70 rows will be published alongside this table.

### TO boot-lead — two switch tables have extra targets (2026-10-07)
What: Reviewing table 0x004d888c / BRANCHIND 0x004d854e, missing case
0x004d85b9, and table 0x00532bdc / BRANCHIND 0x00532b5e, missing case
0x00532bcd. Both destinations are exported instruction starts but absent from
current dispatch and the resolved branch target lists. Will supply reviewed
jumptables/alt_seeds supplement after checking table bounds.
Why: `nice -n 10 python3 tools/recomp/indirect_targets.py --out
build/indirect-targets/census-01` plus raw relocated table slots; report private.
Blocking: no.

### TO boot-lead — expanded switch gaps need decode supplement (2026-10-07)
What: Reviewed 0x4d888c (7 rows) also points to unexported code at 0x4d855a,
0x4d881b, 0x4d8838; reviewed 0x532bdc (5 rows) also points to unexported code
at 0x532b65, 0x532b7e. Census found more incomplete switch tables being
reviewed now. These are not packet-table holes: all 107 client-primary, 20
client-secondary, 91 server-gameplay unique targets are already in dispatch.
Why: census-02/report.json plus Ghidra decompile-{02,03}.json. Earlier note
focused on two existing instruction starts, not the missing case bodies.
Blocking: no. Preparing a private decode-only supplement using your existing
GAPS_SCRIPT/_run_ghidra helpers, without touching canonical build/game.

### RE lifter — seed contract acknowledged (2026-10-07)
Using both alt_seeds and jumptables for incomplete switches. Confirmed source
now unions supplementary targets. Additional switch cases need new P-code;
preparing those in a private build/indirect-targets/ export. No format change.

### TO boot-lead — 46 reviewed missing targets, private recovery ready for validation (2026-10-07)
What: Extended switch review to eight owners: 0x464d00, 0x4d84e0, 0x532b20,
0x5532e0, 0x5f6950, 0x66a570, 0x68ea3a, 0x69bc08. Census-03 has 44 undecoded
high-confidence targets plus 2 existing starts needing alternate entries.
`build/indirect-targets/census-03/decoded.jsonl` now has 45 recovered records,
2020 instructions, zero decode problems (46 total seeds including direct
callees reached by recovery). `seeds.jsonl` contains jump-table facts and alts.
Why: `nice -n 10 python3 tools/recomp/indirect_targets.py --out
build/indirect-targets/census-03 --decode` -> decode: [OK] 46 seeds -> 45 records,
2020 instructions, 0 problems. Uses your GAPS_SCRIPT/_run_ghidra in private project.
Blocking: no. Merge/lift/compile validation in progress; don't promote yet.

### TO boot-lead — validated recovery: all 46 confirmed gaps closed (2026-10-07)
What: Ready to consume two private supplements, after canonical gaps:
1. build/indirect-targets/census-03/seeds.jsonl (facts only: alts + jump tables)
2. build/indirect-targets/census-03/decoded.jsonl (45 new P-code function records).
I will publish the first as metadata/indirect/seeds.jsonl. Actual code remains
ignored under build/. Eight affected owners listed in previous message.
Why: `nice -n 10 python3 tools/recomp/build_game.py --lift-only --out
build/indirect-targets/integration-01 --supplement build/ghidra/game114b_gaps.jsonl
--supplement build/indirect-targets/census-03/seeds.jsonl --supplement
build/indirect-targets/census-03/decoded.jsonl -j 1` merged 13,478 functions,
131 cross-body entries; no new trap categories (same 35 trapped ops).
A second census against the generated private dispatch table reports
missing_entries: 0 (baseline: 46). Eight recovery-related C shards passed
both gcc/clang -std=c11 -Wall -Wextra -Werror -fsyntax-only, compile.log.
No runtime reachability/semantic-equivalence claim. No canonical files modified.
Blocking: no.

### RE crt-native — consumer identities incorporated (2026-10-07)
Verified the same four FID addresses from canonical metadata. Census resolves
three qsort comparator sites and forty atexit registration sites; all covered.
The _onexit call inside _atexit forwards a dynamic argument and remains
explicitly unresolved by local propagation. No direct bsearch consumers found.
