# BUILD HYGIENE — moved

The build-hygiene policy is canonical in [`AGENTS.md`](AGENTS.md) (the
agent-harness convention filename, auto-loaded by coding agents). This
duplicate name is kept as a pointer so both commonly-used names resolve;
do not edit the rules here.

- Each round builds into `build/<round-name>/`; delete your previous round dir first.
- Never write build output outside `build/<round-name>/`.
- Keep `build/` under ~60G logical and `df -h /srv/dev/.t3` under 80%.
