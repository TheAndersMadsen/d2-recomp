#!/usr/bin/env python3
"""show.py — local triage view of one function (terminal only).

    python3 tools/recomp/difftest/show.py 0x689d70 [--around 0x689d72] [--n 6]

Prints each instruction (capstone mnemonic, if installed in build/venv) with
its raw p-code ops. Output contains disassembly of the user's binary: keep it
in the terminal / build/, never paste it into tracked files (FLEET.md rule 3).
"""
from __future__ import annotations

import argparse
import json
import os
import sys
from pathlib import Path

HERE = Path(__file__).resolve().parent
ROOT = HERE.parents[2]
VENV_PY = ROOT / "build" / "venv" / "bin" / "python"
try:
    import capstone
except ImportError:
    if VENV_PY.exists() and not os.environ.get("D2R_DIFFTEST_REEXEC"):
        os.environ["D2R_DIFFTEST_REEXEC"] = "1"
        os.execv(str(VENV_PY), [str(VENV_PY), __file__] + sys.argv[1:])
    capstone = None

sys.path.insert(0, str(HERE))
sys.path.insert(0, str(HERE.parent))
import index as fnindex                                     # noqa: E402
from compare import fmt_op                                  # noqa: E402
from pe import PEImage                                      # noqa: E402


def main() -> int:
    ap = argparse.ArgumentParser()
    ap.add_argument("entry", type=lambda v: int(v, 0))
    ap.add_argument("--around", type=lambda v: int(v, 0))
    ap.add_argument("--n", type=int, default=4)
    ap.add_argument("--no-pcode", action="store_true")
    ap.add_argument("--pcode", default="build/ghidra/game114b_pcode.jsonl")
    ap.add_argument("--pe", default="priv/game/1.14b/PC/Game.exe")
    a = ap.parse_args()
    os.chdir(ROOT)
    ix = fnindex.load(a.pcode, a.pe)
    rec = ix["functions"][str(a.entry)]
    func = fnindex.read_function(ix["jsonl"], rec)
    pe = PEImage.from_file(a.pe)
    cs = (capstone.Cs(capstone.CS_ARCH_X86, capstone.CS_MODE_32)
          if capstone else None)
    pcs = sorted({o["pc"] for o in func["ops"]})
    if a.around is not None:
        i = pcs.index(a.around) if a.around in pcs else 0
        pcs = pcs[max(0, i - a.n):i + a.n + 1]
    print(f"{rec['name']} @ {a.entry:#x}: {rec['size']} B, {rec['ops']} ops, "
          f"leaf={rec['leaf']}")
    for pc in pcs:
        text = "?"
        if cs:
            for ins in cs.disasm(pe.read(pc - pe.image_base, 16), pc):
                text = f"{ins.mnemonic} {ins.op_str}"
                break
        print(f"{pc:#010x}  {text}")
        if not a.no_pcode:
            for o in func["ops"]:
                if o["pc"] == pc:
                    print(f"      {o['seq']:4d}  {fmt_op(o)}")
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
