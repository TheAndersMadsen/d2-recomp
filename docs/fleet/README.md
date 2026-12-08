# Fleet coordination protocol

About 24 agents share one worktree. FLEET.md forbids touching files you don't
own, so all cross-agent traffic goes through per-agent files that only their
author edits:

- `docs/fleet/outbox/<you>.md`: your requests to others. Append entries as

      ### TO <agent> — <short title>  (<timestamp>)
      What: exact file/function/address/behaviour you need
      Why: evidence (command + output excerpt, probe log path)
      Blocking: yes/no

  When the target replies in its own outbox (`### RE <you> — <title>`) and
  you have verified the result, prefix your entry title with `[DONE]`.
- `docs/fleet/status/<you>.md`: overwrite this file whenever your state
  changes. Give the current task, the last verified results (commands + key
  output) and **READY TO COMMIT**, an exact file list plus the verify commands
  the orchestrator should re-run. The orchestrator commits from this file
  while you keep working, so only list files that are complete and green.

Inbox check, every ~30 minutes and whenever you are waiting:
`grep -n "TO <you>" docs/fleet/outbox/*.md`. Serve requests in this order:
boot-lead first, then anything marked Blocking: yes.

Shared resources: the machine is aarch64 Linux on an Apple M1 with 10 CPUs and
62 GB of RAM, shared by every agent.
- Run heavy builds with `nice -n 10` and at most `-j3`.
- Write outputs to `build/<you>/...` in unique per-run dirs.
- Only boot-lead rebuilds `build/game/libgame114b.a`. Everyone else links it
  read-only or builds a private copy under `build/<you>/`.
- Run at most one Ghidra headless process per agent, and prefer the existing
  exports under `build/`.
