# glm2-nth-semantics-re — lane status (wave 44)

Status: DONE 2026-10-08 (bench #28, RELAUNCH r2 after the T3 server
restart killed the first instance pre-output — no prior scratch existed;
deps landed: trigger-corpus-sweep + trigger-mode-widen ground truth).

Deliverable: the D2CMP/D2Game-side answer to "which of the duplicate
AnimData records does the game consume" — reverse-engineered from the
1.14d Game.exe monolith (Ghidra 12.1.4, reflinked sandbox under
build/glm2-nth-semantics-re/sandbox/, sha256 631066c1649c… verified) and
proven against the real 7-name corpus.

VERDICT: record resolution is NAME-KEYED FIRST MATCH. The only AnimData
lookup (0x66a8f0; table global 0x96c8a4 via getter 0x611d20) uppercases
the query, hashes it (sum of bytes & 0xFF — the landed
d2r_animdata_hash rule), walks that bucket in file order and returns the
FIRST record whose first 8 bytes equal the query's first 8 bytes (two
u32 compares). There is NO nth/index parameter anywhere in the family —
duplicates cannot be selected by position. Consumers (closed set):
duration gate 0x62a710 = (256*frames)/(((stat93+100+stat68)*speed)/100),
Units.cpp speed apply 0x623f50, unit record cache 0x620f00, monstats
precompute 0x650f00 — all read AnimData record fields only; the COF
header anim_rate (u16 @ 24) is consumed by nothing in the chain. Both
COF path builders (0x46f490 monsters / 0x5034b0 chars) emit only
<root>\<token>\COF\<token><mode><wclass>.COF, so the nested vm\cof\vm\
copies are unreachable at runtime. Miss behavior: 0x66aa80 fills the
loader-initialized default record (frames 0x800, speed 0x100 = 25 fps,
zero events; table+0x404 in the 0x4a4-byte table) and the gate returns
45 frames.

PREDICTED vs OBSERVED: the rule predicts nth0 consumption for every name
and every COF copy. It agrees with the lanes' record-independence (events
identical per name — re-proven) and with 7/9 observed rate equalities;
the "standard COF pairs nth1" facts (VMA1HTH 232, VMS1HTH 160) are
re-interpreted as export-time correlations in a header field the game
never reads. This lane additionally measured the 5 duplicate names the
corpus lanes could not see (DD/DT/GH/NU/WL — all 7 VM COFs have nested
copies, a new archive fact): the std↔nth1 / nested↔nth0 rate pattern
holds for ALL 5 divergent-speed names (GH 184/192, NU 184/224, WL
256/224, plus A1 232/256 and S1 160/200), std unknown1 = 0x9c00, nested
= 0 (A1) or 0x7ffdf000, and every copy's keyframes equal the shared
events.

- Suite: tests/glm_wave2/nth_semantics_re_test.py (6 stdlib unittests;
  fact-consistency + truth tiers never skip, real tier SKIPs cleanly
  without d2data.mpq; embedded C harness links runtime/src/animdata.c
  READ-ONLY, gcc AND clang). Standalone lane-test convention.
- Falsifiable differential (boot-level, out of scope — boot lane
  sovereign): the vampire should play A1 at AnimData speed 256 (not the
  standard COF's baked rate 232) and S1 at 200 (not 160).
- Rerun stable x3 (one run with ResourceWarning-as-error), suite 6/6 OK
  each time; real-tier facts re-extract fresh from d2data.mpq per run.

Gates: suite PASS (6/6 x3); `make poc test runtime` exit 0 (102 PASS
lines); repo_guard clean. Docs: docs/fleet/NTH_SEMANTICS_RE.md (facts +
pseudocode + PREDICTED/OBSERVED table, exactly 70 lines). Evidence:
build/glm2-nth-semantics-re/ (sandbox Game.exe reflink, staging
AnimData.d2 + 14 VM COFs with sha-pinned extraction logs,
pairing_verdict.json from the latest run; gitignored).
