# glm2-nth-semantics-re — final report (wave 44, bench #28, r2)

## FILES

- tests/glm_wave2/nth_semantics_re_test.py (NEW; 6 stdlib unittests in
  three tiers: fact-consistency + doc-drift guard and an authored-fixture
  truth tier that never skip, real tier SKIPs cleanly when
  priv/game/1.14d/d2data.mpq is absent; embedded C harness links
  runtime/src/animdata.c READ-ONLY and runs under gcc AND clang
  -std=c11 -O2 -Wall -Wextra -Werror). Standalone lane-test convention,
  not under make test/runtime.
- docs/fleet/NTH_SEMANTICS_RE.md (NEW; exactly 70 lines: consumer chain,
  selection-rule pseudocode, PREDICTED-vs-OBSERVED table, VERDICT).
- docs/fleet/status/glm2-nth-semantics-re.md (NEW).
- docs/fleet/outbox/glm2-nth-semantics-re.md (this file).
- build/glm2-nth-semantics-re/ (gitignored): reflinked sandbox Game.exe
  (sha256 631066c1649c…d658 verified before import), staging
  (AnimData.d2 + all 14 VM COF copies extracted via tools/mpq.py with
  sha256 logs, dup_records.json / vm_pairing.json dumps), latest-run
  evidence dir with pairing_verdict.json. No shared/runtime/Makefile
  files touched; no git writes.

## VERIFY

    $ timeout 600 python3 tests/glm_wave2/nth_semantics_re_test.py -v
    test_10_struct_closes ... ok            (0x4a4 = 4+256*4+160 closes;
                                               default record offsets close)
    test_20_doc_pins_match ... ok           (16 pinned addresses exactly
                                               once in NTH_SEMANTICS_RE.md;
                                               doc <= 70 lines)
    test_30_rule_picks_nth0_and_c_agrees ... ok  (authored fixture; Python
                                               game-rule resolver ==
                                               d2r_animdata_find(name,0),
                                               gcc AND clang)
    test_40_seven_duplicates_pinned ... ok  (exactly the 7 VM names, x2
                                               records, blocks/speeds/
                                               frames/global indexes/
                                               identical events pinned)
    test_50_rule_predicts_nth0_for_all_seven ... ok (rule consumes nth0
                                               for every name; C find0 ==
                                               pinned gi; count == 2)
    test_60_pairing_table_predicted_vs_observed ... ok (14 COF sha256s +
                                               rates + unknown1 signatures
                                               + keyframes == shared
                                               events; std rate == nth1
                                               speed, nested rate == nth0
                                               speed for all 7)
    ----------------------------------------------------------------------
    Ran 6 tests in 2.1s    OK   (x3 invocations, all OK; one run with
                                 ResourceWarning-as-error also OK)

    $ make poc test runtime ; echo exit=$?     # exit=0 (102 PASS lines)
    $ python3 tools/repo_guard.py tree         # clean (0 violations)

## STATUS

done — the game-side nth question is CLOSED at the code level. The 1.14d
AnimData lookup (FUN 0x66a8f0, table global 0x96c8a4, loader 0x66a770 off
DATATBLS init 0x619300) is NAME-KEYED FIRST MATCH with NO nth parameter:
uppercase-in-place, hash = sum(bytes) & 0xFF, walk the bucket in file
order, compare the first 8 bytes as two u32s, return the first match.
The caller/consumer set is closed (the table global is reachable only
via getter 0x611d20): wrapper 0x66a9b0 (token compose + default-record
fallback at table+0x404: frames 0x800, speed 0x100, zero events),
0x66aa80 (frames/speed/first-trigger query, defaults on miss),
0x66aa20 (record-speed writer, no direct callers); consumers 0x62a710
(duration = (256*frames)/(((stat93+100+stat68)*speed)/100), 45 on miss),
0x623f50 (Units.cpp speed apply), 0x620f00 (unit record cache +0x50),
0x650f00 (monstats precompute) — all consume AnimData record fields;
the COF header anim_rate (u16 @ 24) is read by none of them, and both
COF path builders (0x46f490/0x5034b0) can only emit the standard
<root>\<token>\COF\<name>.COF layout, so the nested vm\cof\vm\ copies
are unreachable at runtime. Therefore: the game consumes the nth0 record
(file order) for EVERY name and EVERY copy — the corpus lanes' "standard
COF pairs nth1" is an export-time rate correlation in a dead header
field, not a runtime selection. Predictions match the observed facts on
all 7 names (events identical per name re-proven; 7/9 rate equalities
agree; the 2 divergent standard-copy rates are the classified
re-interpretation). NEW archive facts from this lane: ALL 7 VM COFs
have nested copies (the corpus lanes could only see A1/S1), and the
std<->nth1 / nested<->nth0 rate pairing holds for all 5 divergent-speed
names (GH 184/192, NU 184/224, WL 256/224 newly measured; std unknown1
0x9c00, nested 0 or 0x7ffdf000; every copy's keyframes equal the shared
events). Honest labels: the speed differential (vampire A1 plays at 256,
S1 at 200, not the standard COFs' baked rates) is a PREDICTION from
byte-pinned code — no boot was run (boot lane sovereign); the COF-rate
"never read" claim is scoped to the pinned consumer chain; DCC/priority
and trigger-code semantics stay out of scope.

## PROPOSALS

1. docs/reversing/UNIT_ASSETS.md owner: record the full VM duplicate
   picture — all 7 names (A1/DD/DT/GH/NU/S1/WL) carry 2 AnimData records
   AND the archive ships nested vm\cof\vm\ copies of all 7 COFs; rates
   pair std<->nth1 / nested<->nth0 across the board; runtime consumption
   is nth0 per NTH_SEMANTICS_RE.md.
2. runtime/src/animdata.c owner (documentation nit only): the header
   comment for d2r_animdata_find says "nth selects among duplicate
   names" — true of the parser API, but the 1.14d game never passes
   anything but the first match; a one-line cross-reference to
   docs/fleet/NTH_SEMANTICS_RE.md would prevent future readers from
   assuming a game-side nth mechanism.
3. difftest/gameexe corpus lanes: FUN_0066a8f0 (0x66a8f0) and the
   duration gate FUN_0062a710 are small, self-contained, high-value
   candidates for the 1.14d difftest module list (pure computation,
   no imports beyond the CRT); the gate's formula also pins stat ids
   93/68 as animation-rate inputs for the excel/txtbin lanes.

## NEXT

Optional closure: boot-lane confirmation of the speed differential
(vampire A1 at 25*256/256 = 25 fps vs the 232-rate reading) — one
timed capture settles the last honest label on this lane. Otherwise
the nth semantics item is complete; the natural follow-on RE target
from this chain is the COF keyframe/trigger firing path (which side —
COF keyframes or AnimData events — drives skill event frames), using
the cache/consumer entry points pinned here (0x46dc40/0x46dcc0,
0x620f00).
