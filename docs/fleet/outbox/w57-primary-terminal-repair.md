### TO root — terminal primary cleanup ready for independent review (2026-10-08)

What: review game_primary.c/h exclusive take_arena + checked release transition,
focused fixture/recipe, and docs/fleet/W57_PRIMARY_TERMINAL_REPAIR.md before any
activation. No changes needed in address-space/runtime/runtime-session sources.
Why: all 34 focused scenarios pass GCC/Clang/ASan+UBSan; original private witness
now retains two failed destroys then completes cleanup with leak checking. Owned
and borrowed guest sessions and subsequent process-token acquisition are covered.
Final frozen evidence: build/w57-primary-terminal-repair/verify-phjerijt/ and
private-0wi2eq1a/; both LIVE_DRIFT=[]. Commands and exact hashes in report/status.
Blocking: yes, independent acceptance is required before primary integration.

Authority is explicit transfer of the exclusive destruction handle, not a boolean
claim that memory was destroyed. C alias authority and native join proof remain
external host contracts; shared arenas require aggregate-owner consolidation.
Persistent OS destruction failure retains all dependencies for retry. No guest
resume, arbitrary media terminal cleanup, cancellation or nonlocal unwind claim.
