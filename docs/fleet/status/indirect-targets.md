# indirect-targets — wave 10

State: in progress. Streaming whole-image census implemented; 23 synthetic PE
and P-code regression tests pass. Reviewing semantic families and seed integration.

Verified commands:
- `nice -n 10 python3 tools/recomp/test_indirect_targets.py`: Ran 23 tests; OK.
- `nice -n 10 python3 tools/recomp/indirect_targets.py --out build/indirect-targets/census-01`:
  13,433 functions; 841,424 instruction starts; 5,074 indirect sites;
  201 two-level switches; 33 RTTI-supported vtable candidates.
  60 resolved callback sites, all targets already in dispatch.

Found and reviewed two incomplete exported switch-target lists:
- PC 0x4d854e, table 0x4d888c, missing target 0x4d85b9 (case 5).
- PC 0x532b5e, table 0x532bdc, missing target 0x532bcd (case 3).
Facts in metadata/indirect/reviewed.toml; integration supplement under construction.
Client packet handlers: 0x710f70, 175 x 12, +0 primary / +8 secondary.
Server gameplay handlers: 0x6e2010, 103 x 8, accepted opcodes 1..0x66.
Evidence sent to net-protocol and boot-lead via outbox.

READY TO COMMIT: none yet (metadata, docs and final checks pending).
