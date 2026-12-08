# Live ordinary input for frame-driven exploration

2026-10-11, starting revision72813e4f. Root with waypoint_resume (production
code) and save_state_check (independent authored tests). This closes the host
input limitation discovered when fixed Blood Moor click sequences ended in
different hero-relative positions. It does not resolve simulation determinism.

## Interface

`boot_probe --input-fd FD` accepts an inherited readable pipe/FIFO descriptor;
O_RDONLY and O_RDWR are supported, regular files and write-only pipes rejected.
It sets O_NONBLOCK. An optional `--input FILE` prefix executes first. Only when
queued work drains does the USER32 pump poll the pipe, at most256 bytes per
call. It never blocks under the USER32 lock. Newline-terminated lines use the
existing ordinary keyboard/mouse/wait/shot/log grammar. Partial lines wait for
more bytes. Limits:255 payload bytes per line,4096 cumulative expanded steps
including the initial script. Queue drain does not reset the lifetime limit.

A line is atomic during parsing: a failed click/text expansion rolls back all
steps from that line. Earlier accepted lines are not rolled back if a later
line is invalid. Malformed/oversized/NUL input or incomplete EOF disables the
channel and logs an error; clean EOF logs closure. Existing queued commands
finish before another line is accepted. INPUT-STREAM accepted/error/eof logs
supplement INPUT execution logs. Each `INPUT done` describes queue drain at that
point, not final controller completion. Use INPUT-STATS plus send log at exit.

**Simulation continues while the controller examines frames.** This is not a
pause, deterministic replay, coordinate lock or guest-state injection. Take a
fresh `shot` before a new movement decision and account for moving actors.
Controller writes should be small, newline-terminated, and audited. A late
send after shutdown must be treated as undelivered, not queued progress.

## Verification

Actual production parser/pump tests: `tests/astra_live_input/README.md` gives
exact GCC/Clang plain and ASan/UBSan commands. Agent ran all four variants;
root independently reran both sanitizer variants:11 cases each,0 failures.
Cases cover fragments/EAGAIN, ordered/non-removing peeks, invalid descriptors,
EOF, malformed-line rejection, click rollback, lifetime capacity, initial
script/live ordering, long lines, embedded NUL and bounded blank-line floods.

Root `nice -n 10 make -j1 poc test runtime`:exit0, session49358 completed;
log `/tmp/d2-live-input-gates.log`. Repository guard and whitespace checks pass.

## Real late-input smoke

Before editing, current boot_probe.c matched retained walkfix frozen source.
Root compiled only the changed host probe into a private object, then relinked
the retained objects/archive without modifying them. Full argv and source hash:
`build/live-input-resume/build.json`. This is a bounded mixed build, not a full
current-source reconstruction. Original lifted code and original assets remain.

Command:

```sh
nice -n 10 python3 build/live-input-resume/run.py run1 build/live-input-resume/menu.txt
```

Private runner uses the documented seed11 bundle and named FIFO(control.fifo)
opened O_RDWR|O_NONBLOCK and inherited by the probe. Initial script contains
ONLY wait300/shotlive-menu/logLIVE-READY. Root viewed that menu image, then
sent ordinary click400307/wait60/shotlive-heroes/logLIVE-AFTER-CLICK at
10:33:13UTC. Root and reviewer viewed the resulting FleetHero selection screen.
The command was not in the initial script; live execution began at961 presents,
hero-list shot at1028. A subsequent send after timeout failed ENXIO and delivered
nothing. No second-interaction success claimed.

- Original1.14b PE SHA256 `0680e266b1fbbc8e7815b0a7c4f67267de38fd9063fceeae2da0306389a52178`.
- Private new probe SHA256 `e287a86504262732f79342c79a31ef153d7db58900ae45bdf0771b2052e789bf`.
- Start10:32:28UTC,PID1325566; session60123 completed.
- Guest watchdog4 at90.034s, outer runner0;12/12 steps, final1970 presents,
 unresolved0. Root checked actual executable/image/input hashes against manifest,
 compiled source against working source, and actual four save-file hashes against
 before/after manifest. Saves unchanged. Seed identity: MOOR_BASELINE_RESUME.md.

Evidence under `build/live-input-resume/run1/`:

| File | SHA256 |
|---|---|
| manifest.json | `61de907d1f9d607f663d8c823418ae3f8960d3512a3bbbd1f83176f3074d0cc0` |
| sent.jsonl | `33ec6ae8e75a40129e577a744ca319d51ef71c0119a310f0e01c98ad74034924` |
| menu.png | `b8f7f2b9b903c96f54ad29550cfd73cbb7b0e351eda83fca8b52a66775ca4e9e` |
| heroes.png | `43b25efe9ce5757fbfdb3a2ed2fb422d432f6092fff71194d0827eb8754f80f8` |

No active jobs/agents remain. Next use a NEW private run with this probe, pinned
seed11 bundle and moor baseline prefix, a longer bounded watchdog, and audited
late inputs selected from current-run shots. In-world adaptive movement and
Cold Plains/waypoint travel remain unverified. Target1.14d/native Apple and
full source-build reproducibility remain separate from retained1.14b Linux proof.
