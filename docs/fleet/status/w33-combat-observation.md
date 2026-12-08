# w33-combat-observation

STATUS: DONE — validated health/target observations followed by one bounded deliberate attack/damage/kill in Blood Moor. Sole boot/canonical successor to terminal w32-bridge-exit. No production source change or canonical promotion.

## Actual milestone and evidence

Combat run: `build/w33-combat-observation/observe-0xvelqfy`. Exact successful w32 input route retained through route-final, then hover(442,260), one left-button hold with captures, release, accepted ESC/save/exit. Target identity was established within this run; enemy population differed from prerequisite replay, so no cross-run target identity claim.

Same target throughout: type1/id14/class5, unit7d8a4b00, path7e51e800, statlist7cdd3380, matching path/stat owner. Actual hovered UI identifies Zombie/Undead. All five combat captures are in level2, player(5038,4246):

- target-before, present2235: active selection type1/id14; target health32768/32768, mode1; player health14080/14080.
- attack-start, present2238: same active selection/target/full health; player mode7 (attack).
- attack-mid, present2253: same active selection/target, health11776/32768 (35.9375%), mode3; player mode7.
- attack-end, present2288: same target identity, getter-defined zero health, mode12 (dead); selection cleared. Actual frame shows corpse.
- attack-released, present2291: same target zero health/mode12; player remains55/55 health.

New resaved SaveHero is985 bytes, checksum-valid, full-parse/byte-exact-roundtrip valid. Independent bitstream decode proves experience stat13 added with value33 (previously absent/zero); all prior character stats unchanged. Both GCC and Clang frozen accepted parser probes pass12/12 full parses and byte-exact roundtrips, including strict reject-unknown policy. This corroborates the kill beyond animation/screenshots. No exact death tick, absolute server damage amount, second-session combat-save reload, or general combat-system acceptance claimed.

Actual screenshots under combat run `observe-png/`: 18-target-before.png, 19-attack-start.png, 20-attack-mid.png, 21-attack-end.png, 22-attack-released.png. All26 captures independently pixel-compared with actual PPMs. Detailed records: observations.json, combat-result.json, save-verification/independent-stats.json and gcc.log/clang.log.

## Observation semantics established before combat

Read existing local1.14b Ghidra analysis without importing, editing or invoking guest functions. Addresses/layout facts: stat getter0x6256e0 -> unit+0x5c;0x6251d0 selects full array+0x48 under flag0x80000000, otherwise base+0x24;0x624e10 searches8-byte keyed records with16-bit count. Layer0 health keys0x60000/0x70000; runtime metadata confirms shift8. Client lookup0x45f190 uses table0x79def8,128 buckets/type, unit type+0/id+0xc/next+0xe4. Every observed unit also checks path+0x30 and extended-stat+0x44 owner equality, counts and sorted keys.

Critical distinction: client monster max32768 is normalized full health, not128 absolute HP. Existing receiver0x45a8e0 writes max32768 and received health-byte shifted8; initializer0x4ab530 agrees. Report raw values/ratio. When zero-valued health disappears from otherwise valid sorted records, getter0x6251d0 returns0; setter0x627400 removes zero-valued records. `found=2` explicitly records absent health/present max; it is not a failed read silently converted to health0. Player HP uses actual shift8 values.

Raw selection active/type/id is recorded separately. Inactive selection can retain stale IDs; never counted as an active target. Guest selected-unit accessor0x463250 also validates and mutates globals, so observer never calls it. Combat before/start/mid selection resolves to the same enumerated identity; end/released selection is explicitly inactive.

Prerequisite run `observe-fg1m1cgf`: exact successful w32 route, fresh accepted full state,134 valid health records,21 actual screenshots, player55->50 after crossing. No deliberate attack there. Ending tile5039,4246 differs by one from predecessor5038,4246. Combat replay crosses level1(4998,4244)->level2(5018,4245); preserves route, not deterministic frame/tile/enemy population. Original w32 exact transition remains independently sealed and verified.

## Preservation, cleanup and limitations

Both runs nice10, sequential, unique frozen outputs; each fresh byte-exact accepted full state. Canonical SHA2567fcfcedf741c1ac26b278a61d83b9517713ce12e7cb77abda3bdb7428dd0e495, all seven overlays and w22runtime closure preserved. Exact w32 frozen manifest retained except private read-only observer addition to copied boot_probe. Proposal recorded in own outbox before edit/run. No shared boot_probe/run_boot edits, game_runtime edits/adoption, guest-memory writes, audio/cine activation, recovery, live upgrades, installs, git writes, nested agents or schedules. Both full private probes compile GCC/Clang C11/O1/Wall/Wextra/Werror without diagnostics.

Both boots rc0, ExitProcess(0), unresolved0, no timeout/blocker; strict false solely `status guest-exit`. Registry9 byte-identical; save-exit clears player/client units. Input SaveHero980 preserved; observation output980, combat output985 validated as above.625/663-artifact seals cover each immutable run; do not regenerate.47 actual screenshots pixel-verified. All predecessor seals reverified, including both w29 exit runs and all three w32 runs.

Two verification assumptions were corrected without rerunning gameplay: premature inspection of the still-running observation report had no runs key; fixed-size980 output assumption failed on legitimate added experience in the985-byte combat save. Full parsing and independent stats established the cause before updating checks. Zero-health key removal was independently inspected before accepting it. No hidden extra gameplay runs.

## Commands actually run and output

`python3 build/w33-combat-observation/run_observe.py` twice, each on newly prepared unique directory: `PASS GCC/Clang full private probe -Wall -Wextra -Werror`; `runner rc 0 <run>`. Exact absolute nice10 runner argv in each command.txt; accepted frozen run_boot,180-second bound. Compilers and parser commands/logs retained. No shared aggregate rerun; root/build owner retain it.

`python3 build/w33-combat-observation/verify.py`:
```
PASS Blood Moor target type1/id14/class5 same unit/path/stat owner: health32768 ->11776 ->0, mode12 corpse; player attack mode7; persisted experience0 ->33
PASS GCC/Clang each12/12 full-save parses and byte-exact roundtrips; input980/output985; all prior character stats unchanged
PASS both bounded runs sealed; validated observation prerequisite and one deliberate combat kill; no further boot
```
Full output verify-final.log also includes closure/provenance/cleanup and47 screenshot checks.

`python3 build/w29-world-gameplay/verify_exit.py` — prior-exit-verify.log; all predecessor and both exit seals pass.
`python3 build/w32-bridge-exit/verify.py` — prior-bridge-final.log; final:
```
PASS EXACT TRANSITION level1 (4999,4244) -> level2 (5019,4245); final (5038,4246) level2; same player/path/owner
```
`python3 tools/repo_guard.py tree`:
```
repo_guard: clean — no Blizzard binaries/assets tracked (0 violations)
```

READY TO COMMIT (root alone):
- docs/fleet/status/w33-combat-observation.md
- docs/fleet/outbox/w33-combat-observation.md

Reverify with the four read-only verifier/guard commands above. All other authored outputs are private build/w33-combat-observation. PROPOSALS: none required outside scope. NEXT: root independent review; separately scoped reload of the validated combat save could establish persistence across a new session. No additional boot planned.
