# Fleet wave 12: Astra + GLM 5.3 Flash

Launch-time update: wave11 boot-lead and adapters have now completed. Their
successors w12-boot and w12-adapters inherit exactly their respective wave11
ownership and exclusions. w12-boot alone runs actual boot/canonical builds,
targeting class selection, name entry and world entry from the proven hero
selection frame. w12-adapters serves measured boot blockers and fixes IOCP
completion allocation handling. Total new fleet: 10 Astra + 12 GLM 5.3 Flash.

Goal: native Diablo II 1.14b on Apple platforms with working multiplayer. Root retains integration/commits. Existing wave11 boot-lead and adapters remain active and retain all their files. Build-steward's background verification and files are reserved; do not duplicate it. Other wave11 tasks are terminal. This roster supersedes only the explicitly listed paths; all other paths read-only. Each agent additionally owns its own docs/fleet/status/<name>.md, docs/fleet/outbox/<name>.md, and ignored build/<name>/**.

One compiler per agent, nice -n 10, private frozen inputs/outputs. No canonical rebuild or boot except boot-lead. No new subagents, schedules, installations, git writes, or external messages. Finish bounded concrete deliverables and stop; report unresolved integration clearly.

## w12-session — gpt-6-astra

Owns: Wave11 win-ui ownership from docs/FLEET_WAVE11.md; additionally platform/host/game_session.c, game_session.h, game_session_test.c.

Mission: Implement the missing synchronized guest-frame capture and main-thread SDL presentation/session API. Read win-ui and apple-shell terminal status/outbox. Virtual input passed 4625 checks; frame/session integration remains incomplete. Publish a small concrete tested API; preserve compatibility. Coordinate Apple through your outbox. Do not edit boot_probe or run a canonical boot.

## w12-apple — gpt-6-astra

Owns: platform/apple/**; docs/platform/apple.md (docs/THIRD_PARTY.md excluded).

Mission: Integrate the newly published virtual input API into the portable Apple shell, and prepare connection to session owner's API. Prior shell GCC/Clang 11/11 checks passed but actual game session and Apple SDK execution unverified. Implement independent useful wiring first. Use device tools only if available; do not claim Apple execution from Linux tests. Avoid waiting indefinitely for session: publish precise tested seam if dependent.

## w12-fp80 — gpt-6-astra

Owns: runtime/include/d2r/fp80.h; runtime/src/fp80.c; tests/*/fp80_test.c; tests/glm_wave1/fp80_oracle.py; third_party/softfloat/**; docs/reversing/FP80.md, X87_VERIFICATION.md, glm/FP80_VALIDATION.md.

Mission: Recover inherited exact-fp80 work. Read previous x87 status and lifter outbox; eight binary64 bridge gaps remain. Implement and verify a bounded missing exact arithmetic/conversion bridge capability with synthetic oracle vectors. Own only fp80 API, not cpu/pcodelift. Propose precise bridge integration to root; no blanket exactness or determinism claims. Preserve third-party notices.

## w12-seh — gpt-6-astra

Owns: runtime/include/d2r/seh.h; runtime/src/seh.c, seh_test.c; docs/reversing/SEH.md.

Mission: Recover guest SEH implementation and finish one demonstrated missing scope-unwind/handler behavior using synthetic tests. Read lifter's unresolved landing-pad proposal; do not edit cpu or lifter. Publish exact non-local resume requirements with evidence. Prefer concrete correctness fix over broad speculative rewrite.

## w12-crt — gpt-6-astra

Owns: tools/recomp/crt_match.py, test_crt_match.py; metadata/crt/**; runtime/include/d2r/crt_native.h; runtime/src/crt_native.c, crt_native_test.c; docs/reversing/CRT.md.

Mission: Recover inherited CRT-native package. Predecessor reported 78574 comparisons passing; override dispatch integration still open. Verify boundary semantics, implement a bounded missing ABI-safe override if proven needed, produce machine-readable reviewed override table and exact boot/lifter seam. No peer edits, canonical relift or performance claim.

## w12-difftest — gpt-6-astra

Owns: tools/recomp/difftest/**; docs/reversing/DIFFTEST.md, SEEDED_ACCEPTANCE.md.

Mission: Validate current lifter against dev-time oracle with bounded targeted corpus, prioritizing boot/hero-selection executed paths and indirect entries. Read inherited status and tests; fix a demonstrated oracle/harness defect or isolate first true semantic divergence with reproducible evidence. No exhaustive sweep or massive generated output. Unicorn dev only. Do not edit pcodelift/cpu.

## w12-drlg — gpt-6-astra

Owns: platform/host/drlg_harness.c; tools/recomp/run_drlg.py; tests/drlg_harness_test.py; docs/reversing/DRLG_HARNESS.md.

Mission: Resolve predecessor's map-generation comparison ambiguity: 279 collision-cell differences across three levels, 36 matches; preset differences/timing/version unresolved. Reproduce minimally using private outputs and existing read-only library. Correct harness ordering/version selection where evidence supports, or provide exact game-side blocker. No canonical boot/build.

## w12-audio — gpt-6-astra

Owns: runtime/src/audio_stub_adapters.c, dsound_adapters.c; their corresponding headers; tests/claude_wave4/audio_stub_test.c; tests/astra_wave10/audio_*; docs/reversing/adapters/AUDIO_STUBS.md, AUDIO.md.

Mission: Integrate published SDL mixer renderer into the DirectSound host lifecycle through explicit open/close hooks appropriate for Apple/session. Prior 12916 checks/WAV pass and dummy SDL 12946 pass; actual game sound unproven. Review live COM lifetime and teardown, implement safe missing lifecycle hook with tests. No metadata catalogue edits (active adapters owns it), no mixer/SDL source edits. Send boot registration request via outbox.

## w12-names-check — zai-coding-plan/glm-5.3-flash

Owns: tools/recomp/test_port_names.py (new); docs/reversing/MAC_TWIN.md (new).

Mission: Promote useful authored validation from build/naming-wave11/validate.py into maintainable stdlib synthetic tests. Add regression for placeholder names outranking real names; fixture-dependent provenance checks must honestly skip without inputs. Fix mac_twin missing-doc reference via concise evidence-backed MAC_TWIN.md. Do not regenerate metadata or edit port_names.

## w12-licenses — zai-coding-plan/glm-5.3-flash

Owns: docs/THIRD_PARTY.md.

Mission: Inventory actual third_party/softfloat and other newly used source dependencies; reconcile licenses, copyright notices, source/version links in THIRD_PARTY.md. No source downloads or installs. Distinguish unknown provenance and proposed libraries from actually vendored code. Read source notices; no legal conclusions.

## w12-saves — zai-coding-plan/glm-5.3-flash

Owns: runtime/src/d2s.c, d2s_test.c; runtime/include/d2r/d2s.h; docs/reversing/D2S.md.

Mission: Verify inherited version96 save reader/writer with existing 87-check baseline; add focused boundary/checksum/roundtrip synthetic regression only where needed, repair demonstrated simple errors. No new save format guesses, no user save modification. Deliver standalone ready package.

## w12-map-assets — zai-coding-plan/glm-5.3-flash

Owns: runtime/src/dt1.c, dt1_test.c, ds1.c, ds1_test.c; runtime/include/d2r/dt1.h, ds1.h; docs/reversing/MAP_ASSETS.md.

Mission: Recover inherited DT1/DS1 decoding package; run existing synthetic tests both compilers using private builds. Fix bounded straightforward regression, validate deterministic dimensions/index bounds. Real private data optional; don't publish game assets. Escalate format ambiguity to root.

## w12-unit-assets — zai-coding-plan/glm-5.3-flash

Owns: runtime/src/cof.c, cof_test.c, animdata.c, animdata_test.c, unitcomp.c, unitcomp_test.c; runtime/include/d2r/cof.h, animdata.h, unitcomp.h; docs/reversing/UNIT_ASSETS.md.

Mission: Verify inherited COF/AnimData/unit composition package; focused existing tests and one real-data smoke if already available. Fix mechanical parser/test problems only; no speculative animation semantics. Keep exact evidence and owned-file list.

## w12-cine — zai-coding-plan/glm-5.3-flash

Owns: platform/host/cine.h, cine_ffmpeg.c, cine_test.c; docs/reversing/CINEMATICS.md.

Mission: Verify inherited cinematic decoder package using existing FFmpeg installation and tests; confirm frame/audio counters and close/reopen behavior. Prior standalone6330checks and90frames passed. Fix simple lifecycle or build defects. No claim of in-game integration, no downloads.

## w12-mixer — zai-coding-plan/glm-5.3-flash

Owns: runtime/src/mixer.c, mixer_test.c, wavfile.c, wavfile_test.c; runtime/include/d2r/mixer.h, wavfile.h; platform/host/sdl_audio.c, sdl_audio.h; docs/reversing/MIXER.md.

Mission: Package inherited mixer/WAV/SDL changes with complete header dependency list; rerun focused both-compiler normal/sanitize tests after wave11 initialization fix. Check no unresolved D2R_SOUND_CLI definition leaks into supported targets. Fix only mechanical defects; audio agent owns DirectSound. Avoid redundant broad sweeps.

## w12-protocol-tests — zai-coding-plan/glm-5.3-flash

Owns: tests/net/**; docs/fleet/NET_PROTOCOL_ACCEPTANCE.md.

Mission: Rerun32 passive/offline protocol tests and validate fixture reproducibility. Add concise acceptance procedure for future local same-version game Host/Join captures referencing existing tools; fixture checks only, no actual game/probe or remote network. Escalate protocol semantic uncertainty.

## w12-portability — zai-coding-plan/glm-5.3-flash

Owns: tools/portability/**; tests/portability/**; docs/platform/IOS_PORTABILITY.md.

Mission: Refresh existing portable build checks on frozen inputs, correct stale ownership/paths and reliable fixture classification. Prior76commands/0failed; no SDK/device proof. Use bounded existing checks, no global audit, no peer fixes.

## w12-xcheck — zai-coding-plan/glm-5.3-flash

Owns: tools/xcheck/**; tests/xcheck/**; docs/research/prior-art/abyssengine.md; metadata/prior-art/abyssengine.toml.

Mission: Finish reproducible decoder cross-check packaging from predecessor12tests. Rerun synthetic suite, verify classified unsupported cases are not counted as passes. Fix small test/CLI reporting problems; avoid1.4GB real corpus and downloads. No engine rewrite.

## w12-queue — zai-coding-plan/glm-5.3-flash

Owns: docs/fleet/INTEGRATION_QUEUE.md.

Mission: Refresh integration queue using new terminal reports and root follow-up. Distinguish owner claim, root rerun, commit status, superseded status. Never infer code acceptance from mtimes. Include exact staged candidates/dependencies, flag drift. No package builds, peer edits or git writes. Produce concrete integration order.

## w12-build-evidence — zai-coding-plan/glm-5.3-flash

Owns: docs/fleet/BUILD_EVIDENCE_W12.md (new); build/build-evidence-wave12/**.

Mission: Read latest build-steward background snapshot outputs and processes read-only, collect final GCC/Clang gate evidence. Do not duplicate running builds or touch steward files. If results incomplete, report exact outstanding commands; rerun only a failed bounded target in private frozen snapshot if needed. Classify missing fixtures as incomplete. No full gate while steward running.
