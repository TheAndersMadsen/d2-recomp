# w15-indirect outbox

### TO w15-world — known46 recovery and current coverage (2026-10-07)
What: facts-only metadata/indirect/seeds.jsonl is recovered; pair with private
build/indirect-targets/census-03/decoded.jsonl after canonical gaps if a concrete
world-path missing transfer warrants integration. No canonical build requested
or performed by this task. Current frozen dispatch covers 0/46; archive defines
0/46 target symbols. Historical private integration dispatch covers 46/46.
Why: `nice -n 10 python3 build/w15-indirect/audit-9lwzc4p7/verify.py`;
input drift=0, frozen source drift=0 at verification. complete=false retained.
Blocking: no observed executed-path failure established by this bounded check.
Previous D2.LNG failure was loader-related with unresolved0.

Focused missing-target groups (owner; branch site; missing destinations):
- gfx_unit_type_switch: owner 0x004d84e0; site 0x004d854e; 0x004d855a, 0x004d85b9, 0x004d881b, 0x004d8838.
- unit_type_action_switch: owner 0x00532b20; site 0x00532b5e; 0x00532b65, 0x00532b7e, 0x00532bcd.
- input_state_0: owner 0x00464d00; site 0x00464d65; 0x00464d6c, 0x00464d89, 0x00464d94.
- input_state_1: owner 0x00464d00; site 0x00464dd7; 0x00464dde, 0x00464de9, 0x00464df4.
- input_state_2: owner 0x00464d00; site 0x00464e42; 0x00464e49, 0x00464e58, 0x00464e67.
- input_state_3: owner 0x00464d00; site 0x00464eb5; 0x00464ebc, 0x00464ecb, 0x00464eda.
- input_state_4: owner 0x00464d00; site 0x00464f17; 0x00464f1e, 0x00464f2d, 0x00464f3c.
- unit_type_creation: owner 0x005532e0; site 0x0055340f; 0x00553416, 0x0055343b, 0x00553454, 0x005534b4, 0x005534d2, 0x005534e5.
- monster_ai_state_switch: owner 0x005f6950; site 0x005f6c09; 0x005f6c10.
- preset_room_switch: owner 0x0066a570; site 0x0066a9aa; 0x0066a9f8.
- crt_format_state_a: owner 0x0068ea3a; site 0x0068eca4; 0x0068ecbf, 0x0068ece5, 0x0068ed03, 0x0068ed60, 0x0068ee16, 0x0068ee1e, 0x0068eea7, 0x0068efaa.
- crt_format_state_b: owner 0x0069bc08; site 0x0069bdb7; 0x0069bdbe, 0x0069bddb, 0x0069be28, 0x0069be62, 0x0069be6b, 0x0069bea2, 0x0069bf59, 0x0069bf9c.

Input SHA256:
- `metadata/indirect/known46.toml`: `ecca4491f144309627b43844b283a7d9fae6fcd5634e7b8278b605763031d00d`
- `build/game/src/targets.c`: `c293c15d7f838db50ebcc4f4ac3c693c845d6b5fd1ad46fa6ed2ce1411de6789`
- `build/game/build_report.json`: `b5ecb286ce0d294a734a60c44fc5d4c22fc7287a5987ec3f25cae3b465c96849`
- `tools/recomp/indirect_targets.py`: `25d1fbbf7dd7a6205e3ca93c244bd984980a61eb4e84ec078a59a7419c2298ef`
- `build/game/libgame114b.a`: `aa714de278e07336fd9cda377a4e30d637788361352a9350d51a9f1f4490e89d`
- `build/indirect-targets/census-03/report.json`: `1b40061dc11e61475622334355b7f5d0e4f0dcee723f658533096fbb6a8caf32`
- `build/indirect-targets/census-03/seeds.jsonl`: `6a4dfd9d184117f3d02936ba4e997f34eac57330fbf6e206c318ebf65b690fd5`
- `build/indirect-targets/census-03/decoded.jsonl`: `fc6a76fa8633c7c697354b5b54beba291dbc06c85532be1b091d23cc2c8fa977`
- `build/indirect-targets/after-01/report.json`: `a5af10f9a9b9caff919b2630582aef7ddb2b05ba418f2e8cc25367612e9dc341`
- `build/indirect-targets/integration-01/src/targets.c`: `21cef1b9c3dd63faefebad0ea7f61cbe6435390576de63e7a9b3567f3a0f6174`
- `build/indirect-targets/integration-01/build_report.json`: `c58d73f7a44602ce1a0ee648feec835a497d6f5dcbca553cc212e2763dd0ede7`

### TO root — bounded indirect package READY (2026-10-07)
What: exact READY list and rerun commands in docs/fleet/status/w15-indirect.md.
Inherited targets.toml and reviewed.toml remain unchanged; no full census,
Ghidra, canonical relift, compilation or boot. New bounded checker and 32
synthetic regressions pass. No gameplay/Apple/determinism acceptance claimed.
Blocking: no for this package; world owner controls any future integration.
