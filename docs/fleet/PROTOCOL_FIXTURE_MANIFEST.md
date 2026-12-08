# Protocol fixture manifest (synthetic, frozen) — wave 15

Owner: w15-protocol-fixtures. This file freezes the verified identity of the
passive protocol fixtures and their dissection under the **current frozen
parser** (`tools/net/dissect.py`), and pins that identity with a regression
test. Machine pins live in `tests/net/fixture_manifest.json`; they are
enforced by `tests/net/test_fixture_repro.py` (new this wave).

## Scope: synthetic evidence, not game Host/Join

Every artifact here is **entirely invented synthetic traffic** produced by
`tests/net/make_synthetic.py`, dissected with a synthetic identity Huffman
table (`synthetic-lengths.json`, deliberately unrelated to the game table).
No game ran, no `boot_probe`, no loopback capture, no remote network. A green
run proves parser/fixture reproducibility **only**.

It is **not** evidence that any server accepted a session, and **not** a
Host/Join result. Actual-game Host/Join acceptance is defined in
`docs/fleet/NET_PROTOCOL_ACCEPTANCE.md` (owned by w15-network) and only
w15-world executes actual game sessions. No such capture exists as of
2026-10-07; the "game" rows below are static image facts read from the
private executable, not traffic.

## Frozen input snapshots (SHA256, 2026-10-07)

| Input | SHA256 |
| --- | --- |
| `tools/net/dissect.py` | `b31dc6af1395fdfda9385db3ba8bd190f8c5ed47a43fde3700377f16efef8efd` |
| `tools/net/verify_image.py` | `af26a1585ba18692a57ca684c97199c4571bd7cf646bc06aad5acb804ee8e8d9` |
| `tools/net/README.md` | `3c38afc5f9766d3c9bc8f408b1668efb69243bc152aea2018d3b943b75cca945` |
| `tests/net/make_synthetic.py` | `c729151aa67bfb8c572a8e7c05ae2e3383ac2fbe0720322196200c132331de25` |
| `tests/net/test_dissect.py` | `4657ee3991d39070b6b354b4b8dd22ee45b6ca02f9ea1b0e327660d557ed47e1` |
| `metadata/net/packet_sizes_114b.json` | `a6c301bbaea81a1f0379d27b441440ff8ac8662b9810b0c9aae347d0926fbeef` |
| `metadata/net/functions_114b.json` | `a0b4f36ac10d9012845273fec8af5028c3d9bd07d446b190ca4887103e45ee8b` |

Full log: `build/w15-protocol-fixtures/run1/source-hashes.txt` (ignored).

## Generated fixture hashes (synthetic)

Two independent generations into unique dirs (`repro/a`, `repro/b`) — all
files byte-identical; hashes identical to the w12-protocol-tests predecessor
run (`build/w12-protocol-tests/run1/repro/`): **no drift**.

| File | SHA256 |
| --- | --- |
| `synthetic.pcap` | `b8a202b4eb8b7a7f34b36221eb72fb34ed0ff9f40a42d8e5a45e86ff88d5636d` |
| `synthetic.cs` | `bbf6c30ab0d22bc5148144cec09907e50b8b433966e8c3f944e76a9e4fc0e095` |
| `synthetic.sc` | `b8c00c6e3e8f676fc59c724a62863785014802a29339b939b9849965adae339b` |
| `synthetic-lengths.json` | `34677836b55cade7b2c40752e1d1ab71c6f394ac0b493c77abc06d901d98d978` |

## Dissection under the frozen parser (synthetic)

`python3 tools/net/dissect.py synthetic.pcap --format pcap --code-lengths
synthetic-lengths.json` → exit 0, 8 JSON records, byte-identical for both
generations (`diff -q` clean) and identical to the predecessor's recorded
dissection: **no drift**.

JSONL SHA256: `777fbd2234705c2cdffae40142a0193319fbae4ff2b58660d8097e01d1a623cc`

Record structure (direction, kind, opcode, size, decoded, game_version):

1. cs packet 0x68 size 37 (JoinGame, game_version 14)
2. cs packet 0x6b size 1
3. cs packet 0x03 size 5
4. cs packet 0x6d size 13
5. sc packet 0xaf size 2 (compression greeting)
6. sc frame size 10, decoded true (synthetic table)
7. sc packet 0x02 size 1
8. sc packet 0x01 size 8

## Static image facts (measured from private images — not traffic)

`nice -n 10 python3 tools/net/verify_image.py priv/game/1.14b/PC/Game.exe
--compare-114d priv/game/1.14d/Game.exe` → PASS; identical to predecessor
records: **no drift**.

- 1.14b image SHA256 `0680e266b1fbbc8e7815b0a7c4f67267de38fd9063fceeae2da0306389a52178`
- cs: 113 packet sizes match at 0x72ec30; sc: 181 at 0x72e958
- Huffman: 256 private lengths form a complete canonical tree at 0x707778
- handler tables: sc 174/175 nonnull at 0x710f70; cs 91/103 nonnull at 0x6e2010
- comparison 1.14d image SHA256 `631066c1649c4ea9ffe48bf97e24c00bca1f7a6759c21150f1a79982589adaaf`;
  S>C sizes, C>S sizes and Huffman lengths byte-identical between 1.14b/1.14d

## New reproducibility regression (this wave)

`tests/net/test_fixture_repro.py` + `tests/net/fixture_manifest.json` — the
previously manual reproducibility check is now automatic: (1) two independent
generations are byte-identical, (2) all four fixture files match the frozen
pins, (3) dissection is reproducible across generations with the pinned 8-record
structure and JSONL hash. Failure message directs re-pinning to
w15-protocol-fixtures. If `make_synthetic.py`, the parser or
`metadata/net/**` change intentionally, regenerate the pins with the commands
above and update this file — the pins intentionally fail on drift.

## Reproduce (unique output dirs)

```sh
run=$(mktemp -d build/w15-protocol-fixtures/verify-XXXXXX)
mkdir -p "$run/a" "$run/b"
python3 tests/net/make_synthetic.py "$run/a"
python3 tests/net/make_synthetic.py "$run/b"
python3 tools/net/dissect.py "$run/a/synthetic.pcap" --format pcap \
  --code-lengths "$run/a/synthetic-lengths.json" > "$run/events.jsonl"
sha256sum "$run"/a/* "$run"/b/* "$run"/events.jsonl
nice -n 10 make test-net   # 35 tests: 32 parser + 3 fixture-repro
```

## Provenance

- 2026-10-07, aarch64 Linux, Python 3.14.7, worktree run dir
  `build/w15-protocol-fixtures/run1/` (ignored evidence: `test-net.log`,
  `image-facts.log`, `hashes.txt`, `source-hashes.txt`, `repro/{a,b}/`).
- Predecessor comparison baseline: `build/w12-protocol-tests/run1/`.
- Aggregate suite note: `make test-net` now reports **35** tests (32
  inherited parser tests unchanged + 3 new fixture-repro tests). The
  "Ran 32 tests" line quoted in `NET_PROTOCOL_ACCEPTANCE.md` Step 1 is the
  wave-12 baseline; its gate is "all tests pass", not a fixed count.
