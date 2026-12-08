# RESEARCH: browser D2 LoD implementations (d2o.quest + diablo.red)

User-flagged 2026-10-14. Both are JS/WASM browser hosts for D2 LoD —
prior art for running LoD without Windows (our platform goal) and, for
d2o, WITH an online realm (our multiplayer scope).

Downloaded (build/research/, untracked): d2o main.js 156KB + 5 chunks;
diablo.red index.js 503KB + games-catalog.json + deployment.json (it
is a game-catalog LAUNCHER — the D2 engine loads via those manifests;
the WASM chunks are the next fetch target).

Initial findings: d2o's main.js references bnet-connect +
gateway-dialog + opfs-writer (an OPFS filesystem layer — how it hosts
the MPQs in-browser) + a block-worker. diablo.red's launcher fetches
/games-catalog.json + /deployment.json (the engine/wasm manifest) and
has localhost health-check fetches (a local companion service?).

NEXT SESSION: fetch the manifest-referenced wasm/engine chunks, map
the module structure (whose D2 reimplementation — self-built, a vendored
open-source core like OpenDiablo2, or a compiled original), the realm
protocol (d2o's bnet-connect), and the save format. Then assess: what
transfers to our recomp (the realm protocol for our multiplayer scope;
the browser hosting model vs our ARM64 loader).

## THE FULL GAME DOWNLOADED (2026-10-14)

diablo.red's games-catalog points at
/apps/d2_lod.d44333f2d8255b109cea.wgb — downloaded complete:
build/research/diablored/d2_lod.wgb = **2,013,771,845 bytes (2.0 GB),
a standard ZIP archive (method=store — uncompressed entries)**. This
is the full browser D2 LoD: the engine + assets container. NEXT
SESSION: unzip -l the inventory (the engine wasm/JS vs the MPQ assets
split), extract, and reverse-engineer the engine layer — the user's
directive: fully download these recomps and get OUR recomp fully
working against the same layer.

## D2 Survivors (d2survivors.lol) — a THIRD browser D2, different class (2026-10-14)

NOT a recomp: an original Vampire-Survivors-style roguelite using D2's
presentation (Pixi/WebGPU chunks, "HOR-NNN" issue-numbered private
build, noindex). Downloaded: index.js (the engine + the game logic).
Value: possibly the D2 data-format readers (the .txt tables, the sprite
format, the .d2s references) as prior art for our asset pipeline; the
game rules are the author's, not Blizzard's — no original-game logic
to learn from. Analysis staged for the next session.
