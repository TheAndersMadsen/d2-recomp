# Wave 45 boot-tail diagnostic handoff

Owner: w45-boot_tail. HEAD at inspection: `1e0de941da75b57d03be87720b611b05223a385f`.
Status: **blocked before boot: accepted generated archive unavailable**.
Zero diagnostic boots consumed; neither version was executed. No compiler,
shared rebuild, runtime patch, injected memory, git write or aggregate gate.
Inherited dirty files were preserved.

## Recovered instructions and acceptance boundary

Read `docs/FLEET.md`, `docs/fleet/README.md`,
`docs/reversing/BOOT_RUNNER.md`, `docs/reversing/glm/BOOT_TAIL_RECOVERY.md`,
`docs/fleet/GAMEPLAY_TARGET_W41.md`, and
`docs/fleet/ENCODEPOINTER_FLS_DESIGN.md`.

The original 1.14b report stopped after 58 imports at
`0x0068c9c9 -> 0x0068c9fa`. The design handoff identifies finite initialization,
identity fallback for absent EncodePointer/DecodePointer, and separate getter-cache
and PTD TLS indexes. It does not justify an XOR shim or FLS behavior change.
The proposed winshim comment correction is outside this lane's ownership and
was not applied. Future observations must read wrapper input/output, PC/ESP,
index words and TEB slots without changing them; none were newly observed here.

The later accepted gameplay closure is the frozen w22 runtime plus canonical
archive and seven overlays, used with w36 saved state by wave41. It is not
interchangeable with current HEAD. The exact historical command remains in
`build/w41-targeted-gameplay/run-3-h8x8pmez/command.txt`; it invokes that run's
frozen runner, `--plan entry --timeout 180`, its own archive, install directory,
input script and state directory. Do not replay into its original output path.
The canonical archive hash recorded both by that manifest and the retained
current build report is:
`7fcfcedf741c1ac26b278a61d83b9517713ce12e7cb77abda3bdb7428dd0e495`.
The 1.14b image hash is:
`0680e266b1fbbc8e7815b0a7c4f67267de38fd9063fceeae2da0306389a52178`.

Current `build/game/src/targets.c` registers `0x0068c9fa`. This is static evidence
only. The accepted historical report records guest-exit with no blocker; its
retained command, executable, report, stdout and final frame were checked against
five original artifact-seal entries. No original seal was regenerated. This
supports historical progress beyond the old CRT failure, not a fresh assertion
that today's runtime/library combination resolves the exact transfer.

## Executed preflight and blocker

Unique evidence root: `build/w45-boot_tail/preflight-xwg2ltj6/`.

```sh
nice -n 10 python3 -B tools/recomp/run_boot.py --plan entry --timeout 180 --no-run --out /srv/dev/.t3/worktrees/d2-recomp/t3code-0a611284/build/w45-boot_tail/preflight-xwg2ltj6/probe
```

Actual exit code: **2**. Actual output:

```text
run_boot: MISSING INPUTS (nothing run):
  /srv/dev/.t3/worktrees/d2-recomp/t3code-0a611284/build/game/libgame114b.a
```

A complete `rg --files --hidden --no-ignore build priv` inventory found no
`libgame*.a` files. The retained sources, reports and historical executables
cannot substitute for a sealed current link dependency. No 1.14d boot was
attempted; its separate archive and version-specific entry/annotation closure
must be established independently. No library was reconstructed or promoted.

The evidence directory retains exact command/return code/stdout/stderr,
runner missing-input report, input hashes, historical verified hashes and
`accepted-live-drift.json`. Of 389 accepted manifest paths, 44 differ from live,
including 2 missing. The eight explicitly hashed preflight inputs had zero drift
during preflight. This limited stability result does not certify all live files.
The accepted-vs-live differences are not all newly introduced regressions.

There are **no new screenshots or gameplay captures**. The original historical
frame stays in its owner's evidence directory. Exit0 would not itself prove
menu, gameplay, encoding correctness or project completion.

## Verification and next owner action

```sh
python3 build/w45-boot_tail/verify.py
python3 tools/repo_guard.py tree
```

The verifier checks the new immutable evidence seal, the missing-input outcome,
and the five retained historical artifact hashes; it does not boot or compile.
Global gates belong exclusively to w45-build_audit.

Root/lift owner should supply a sealed accepted archive with the recorded hash,
or explicitly accept a privately rebuilt replacement with renewed provenance.
Then the boot owner can freeze the chosen runtime, image, archive, overlays and
install assets, run 1.14b first in a unique directory with a 180-second bound,
and report the actual blocker and authentic captures. Keep 1.14d separate.
Current-lift resolution of `0x0068c9c9 -> 0x0068c9fa` remains **unverified**.
