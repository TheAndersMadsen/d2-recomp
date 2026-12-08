# Wave38 bounded gameplay continuation

STATUS: PARTIAL / TERMINAL — damaged-state save/reload verified; no second
outgoing attack or kill established. Sole boot owner w38-gameplay-loop; at most three sequential
180-second gameplay runs. Outputs and helpers live only under ignored
`build/w38-gameplay-loop/`. No production code changes or canonical promotion.

## Inputs and preservation

Predecessor read-only verifiers passed before new gameplay:
`python3 build/w33-combat-observation/verify.py` and
`python3 build/w36-combat-reload/verify.py`; logs retained in the owned build
root. The accepted w33 milestone remains one client-observed kill with saved
XP33; w36 establishes fresh-session XP33 reload/resave. Neither is campaign
completion or acceptance of mutable runtime work.

Runs1/2 copy the complete eight-file w36 output state, including nine-entry
registry, from `build/w36-combat-reload/reload-sh4st9x9/frozen/build/state`.
Initial SaveHero is985 bytes, XP33, SHA256
`a35130b153e49ae07c9d4cce31a35133fc45d186980cdb76180012df5e92320b`.
Frozen manifests exactly equal w36, including its private XP/health observer.
Canonical SHA256 remains
`7fcfcedf741c1ac26b278a61d83b9517713ce12e7cb77abda3bdb7428dd0e495`;
all seven overlays and accepted w22 runtime closure are unchanged. No
retranslation, guest function calls from observers, guest-memory writes,
mutable runtime/exit/cinematic adoption, installs, git writes, nested agents,
shared boot edits or aggregate tests.

Every run has unique frozen input/output directories, explicit timeout180,
sequential nice10 compilers and runner, full provenance, read-only observations,
authentic PPM captures and independently pixel-checked PNG conversions. Parser
sources and tables come from the sealed w33 save validation, not current
production sources. GCC and Clang each exercise twelve full parses and exact
roundtrips including strict reject-unknown. A separate Python bitstream reader
checks character stats and header checksum. Screenshot appearance alone is
never accepted as combat evidence.

## Run1: navigation blocked; no combat

`build/w38-gameplay-loop/run-1-b11iahxu` replays the w33 input unchanged, starting
with XP33. It loads class4/id1 SaveHero at level1 tile4873,4228, HP14080/14080
(55/55), present762. Approaches initially move to tile4934,4236 at present1080,
then stall around x4938. The route-final observation at present2232 remains
level1 tile4938,4248. The retained route-map capture reads Rogue Encampment;
actual AREA records independently establish level1 throughout.

At target-before2235 and all attack-labelled samples, raw selection is inactive
(type1/id3 retained stale). No combat target identity was established. The
scripted left hold instead moves the player north, ending tile4938,4226 at
present2291. Observed player HP stays55/55 and XP33; no new damage/kill claimed.
Type1 unit enumeration also contains town NPCs, so enumeration alone does not
establish hostile targets.

Save/resave succeeds: input/output985, XP33 ->33, all twelve saved character
stats unchanged. Output SHA256
`dd099baee110b1e2cd49d3d02bfd24e16d9e47b7de0f965765eee5afb9e144ed`.
ExitProcess(0), unresolved0, rc0, no timeout; strict remains false solely
`status guest-exit`. Registry9 byte-identical; save-exit clears the player.
192 valid health observations, no invalid observer reads,26 pixel-exact
captures. Immutable seal655 artifacts. No file inside this run is rewritten.

## Run2: live health loss in Blood Moor; no selected attack target

`build/w38-gameplay-loop/run-2-s2koarx1`. Same full source state and unchanged frozen closure. Adds one
click620,240 followed by100 presents immediately after approach-3. This is
based on the run1 capture showing the player behind a wall whose endpoint is
to the upper right. All remaining route and attack/save inputs are unchanged.


The detour succeeds in this run: cross-2 present2084 is level1 tile4997,4244;
cross-3 present2200 is level2 tile5017,4245. Cross-4 present2316 reaches
tile5036,4246 with HP13568/14080 (53/55), down from14080/14080 at cross-3.
Target-before2341 and attack-start2344 remain53/55. Attack-end2394 and
attack-released2397 have HP12800/14080 (50/55); pause2418 preserves50/55.
XP33 throughout. Same player identity within run: class4/id1,
unit7e1c2500, path7edf6c00, statlist7e1b6300, both owners equal player.

All five target/attack samples have inactive selection, retaining stale
type1/id15. Player does not enter observed attack mode7. The left hold moves
the player to5037,4230. Six enumerated type1 entities remain at normalized
32768/32768 throughout these samples: ids14/15 class63, ids16/17/18 class19,
id19 class5. Their unit/path/statlist identities and owner checks are retained
in observations.json. Id14 is unit7d825400/path7cccf800/statlist7cd52000;
id15 is unit7d825200/path7cccf600/statlist7cd53f00. These are nearby entities,
not validated active targets or proof of which entity caused player damage.
No precise attacker, second successful outgoing attack, monster damage, kill,
XP gain, or exact damage tick is established.

Independent output save HP12921, maxHP14080, XP33,985 bytes; all other saved
character stats match input. SHA256
`b12de865d7b1ca1a82c7d843bb4b6dfc82d7cc5cb47a86671a001b9e1a0407d5`.
SavedHP12921 differs from the last live client sample12800; do not silently
substitute one for the other or attribute that difference to an unverified
mechanism. GCC/Clang each12/12 complete parses/exact roundtrips pass.
27 pixel-exact captures; one extra interim conversion equals final
13-cross-1.png byte-for-byte. Immutable seal658 artifacts.

## Run3: fresh reload of run2 damaged state

`build/w38-gameplay-loop/run-3-jogq0ejb` uses all eight run2 output files byte-exact, including the actual
HP12921/XP33 SaveHero. Uses the accepted w36 load/stable/pause/save/exit route;
no further movement or attack scripted. This is the final authorized run.


Fresh loaded-world762, reload-stable822, and pause843 observations each show
level1 tile4873,4228, class4/id1, live HP12800/14080 (50/55), XP33. Player/path/
statlist ownership checks pass; no invalid observer reads. The independently
parsed input and output each retain savedHP12921, maxHP14080, XP33 and all twelve
identical character stats. This proves this particular damaged state survived
reload/resave; it does not equate the saved fractional value to the rounded
live client sample. Output985 bytes, checksum918754675, SHA256
`1cc4d4d1393a98731b72760aba314bdfeb322c4411bb71a6af94ffa432ff6678`.
GCC/Clang each12/12 full parses/exact roundtrips pass. Seven pixel-exact captures,
24 valid health records, immutable seal618 artifacts. Loaded-world and save-exit
captures visually inspected; the latter is the main menu, and actual player
state is cleared. Planned exit-result capture does not occur after ExitProcess
and is not claimed.

## Verification and limits

Run commands actually executed, with a fresh prepared directory each time:

- `python3 build/w38-gameplay-loop/prepare.py`
- `python3 build/w38-gameplay-loop/prepare.py build/w36-combat-reload/reload-sh4st9x9/frozen/build/state build/w38-gameplay-loop/route2.txt`
- `python3 build/w38-gameplay-loop/prepare.py build/w38-gameplay-loop/run-2-s2koarx1/frozen/build/state build/w36-combat-reload/reload-sh4st9x9/input.txt`
- Each followed once by `python3 build/w38-gameplay-loop/run.py`: clean GCC/Clang
  private probe compilation, runner rc0. Exact nice10 argv retained in each
  command.txt. These are historical mutation/run commands, not replay commands.
- After each completed run, `python3 build/w38-gameplay-loop/inspect.py`,
  `python3 build/w38-gameplay-loop/check_save.py`, and
  `python3 build/w38-gameplay-loop/screenshots.py observe` generated the retained
  observations, independent stats/parser logs, and26/27/7 pixel-exact captures.
  Do not repeat generating commands against sealed runs.

Safe read-only reverify:
`python3 build/w38-gameplay-loop/verify.py`. Full output in
`build/w38-gameplay-loop/verify-final.log`. It checks655/658/618 sealed artifacts,
all three frozen manifests against w36, complete copied state, runner provenance,
no unfrozen dependencies, canonical/seven overlays, accepted parser/table
source equality, actual observations, independent stat bitstreams, parser logs,
and all60 actual captures. Run1/2 input differences and run3's exact source-state
chain are checked explicitly.

Observed semantic output:
```
PASS run1 stayed level1, no active intended target; HP55/55 and XP33 unchanged
PASS run2 level1 ->2; live player HP14080 ->13568 ->12800; save HP12921/14080 XP33; inactive target, six observed monsters full health; no outgoing-hit/kill claim
PASS run3 loaded-world present762 live HP12800/14080 XP33
PASS run3 reload-stable present822 live HP12800/14080 XP33
PASS run3 pause present843 live HP12800/14080 XP33
PASS run3 independent resave HP 12921 -> 12921 XP 33 -> 33
PASS exactly three bounded runs; no further boot; intended outgoing combat remains unproved
```

All three runs rc0, ExitProcess(0), unresolved0, no timeout/blocker in the runner;
strict false solely `status guest-exit` remains unresolved and is not acceptance
of newer exit code. Registry9 unchanged in each run. No audio/cinematic/runtime
activation or broad game completion claim. This verification uses real frozen
gameplay and save evidence, not fixture passes as a proxy for completion.

The genuine gameplay blocker is route/target variability: unchanged w33 inputs
first failed at a town wall; the bounded detour reached Blood Moor but the
attack coordinate had no active target in that session. Player health loss and
its saved/reloaded persistence are proven, but attacker attribution and another
successful outgoing attack/kill are not. The three-run limit is exhausted.

PROPOSALS: No production edits required by these findings. A separately scoped
future boot owner should acquire a currently active target through ordinary
input before holding attack, then validate that same identity's health and
saved XP. Preserve all accepted seals and these authentic failed attempts.
NEXT: Root independently reverify and accept only this partial damaged-state
persistence result; do not label it a second kill or campaign progress.
