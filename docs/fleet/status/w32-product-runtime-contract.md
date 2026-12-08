# w32-product-runtime-contract

STATUS: DONE — implementation-ready source-backed startup/ownership design.
Product execution remains gated; no implementation or product acceptance claimed.

READY TO COMMIT (only these files):
- docs/fleet/PRODUCT_RUNTIME_STARTUP.md
- docs/fleet/status/w32-product-runtime-contract.md
- docs/fleet/outbox/w32-product-runtime-contract.md

FILES: Design specifies concrete game_runtime prepare/run/retire owner and Apple
composition, accepted launch/lane inventory, one output owner, failure unwinds,
nonreturning process-exit and detached-child requirements, finalization/retry,
exact missing dependencies and one bounded next extraction/adoption task.

VERIFY: Executed from repository root:

```sh
python3 build/w32-product-runtime-contract/audit.py
python3 tools/repo_guard.py tree
```

Actual final output:

```text
PASS source/evidence observations: 12/12 (not runtime tests)
Frozen inputs: 97; live drift: ['platform/apple/apple_input_sdl.c', 'platform/apple/apple_input_sdl.h']
Accepted-to-live differences among reviewed counterpart files: 8
Different paths: platform/host/boot_probe.c, runtime/include/d2r/address_space.h, runtime/include/d2r/audio_stub_adapters.h, runtime/include/d2r/cpu.h, runtime/include/d2r/seh_activation.h, runtime/include/d2r/video_driver.h, runtime/include/d2r/winshim.h, runtime/src/winshim.c
Local documentation links: 2/2 exist
Evidence: /srv/dev/.t3/worktrees/d2-recomp/t3code-0a611284/build/w32-product-runtime-contract/review-8knvt43w
repo_guard: clean — no Blizzard binaries/assets tracked (0 violations)
```

Rerun commands above; audit depends on this workspace's private frozen evidence,
not a fresh checkout. inputs.json hashes 97 original snapshot inputs and the
verifier checks frozen-byte integrity. audit.json contains observations/drift.
The initial audit stopped on concurrent input-SDL drift; final audit explicitly
reports it without updating/relabeling the frozen evidence. Those two files do
not support design claims. Eight accepted-to-current differences are documented;
no claim that live runtime is the accepted boot closure. w31-town-exit status and
outbox were absent; available accepted predecessor is w29-world-gameplay's
exit-route-i23f2vv6. No newest w31 boot evidence inferred.

LIMITATIONS: Source assertions are neither a C parser nor behavioral tests.
Prior audio fixture/boot results were read, not rerun. No compiler, boot process,
canonical rebuild, aggregate, SDK/device, installation, git write, nested agent,
schedule or production edit. Fleet make aggregate not run under explicit task
prohibition; inherited dirty work stayed untouched. No Blizzard content added to
tracked files; evidence stays under build/w32-product-runtime-contract.

PROPOSALS: Assign new game_runtime.c/.h to the sole boot owner for concrete
prepare/retire extraction and adoption. Apple app/resources composition and
build/check registration require their actual owners; keep launch and audio
ordinal gates. Decoderbridge is w31-cine-bridge's dependency, not this task's edit.

NEXT: w31-town-exit implements/adopts the accepted loaded-PE preparation and
retirement transaction; validates actual rollback paths before any Apple launch
or audio activation. Full task and retained blockers are in the design.
