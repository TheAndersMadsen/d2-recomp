#!/usr/bin/env python3
"""Authored CRT routing proof; freezes bounded inputs and runs serial compilers.

Run: nice -n 10 python3 tools/recomp/test_pcodelift_crt.py
No game input required. Gate unit tests mock only image identity/PE parsing for
positive cases; emitted tests use authored P-code and real CRT predicates.
"""
from __future__ import annotations
import copy
import hashlib
import json
import os
from pathlib import Path
import subprocess
import sys
import tempfile
from unittest.mock import patch

ROOT = Path(__file__).resolve().parents[2]
INPUTS = ["tools/recomp/" + n for n in
          ("pcodelift.py", "crt_match.py", "pe.py", "test_pcodelift_crt.py")]
INPUTS += ["runtime/src/" + n + ".c" for n in
           ("cpu", "address_space", "crt_native")]
INPUTS += ["runtime/include/d2r/" + n + ".h" for n in
           ("cpu", "address_space", "crt_native", "fp80")]
INPUTS += ["metadata/crt/overrides.json", "metadata/crt/crt_functions.toml"]
SPRINTF = 0x684f6a
MEMSET = 0x684ef0


def vn(space, offset, size=4):
    return dict(space=space, offset=offset, size=size)


def fixture(pl, rows):
    m = pl.Module()
    m.image_base = 0x400000
    m.language_id = "x86:LE:32:default"
    m.spaces = {417: "ram"}
    reg = lambda x: vn("register", x)
    const = lambda x: vn("const", x)
    ram = lambda x: vn("ram", x)
    def fn(entry, instructions):
        ops = []
        for pc, operations in instructions:
            for name, inputs, out in operations:
                ops.append(dict(pc=pc, next=pc+1, seq=len(ops), op=name,
                                inputs=inputs, out=[] if out is None else [out]))
        m.functions[entry] = dict(entry=entry, name="authored", size=32, ops=ops)
    def ret():
        return [("LOAD", [const(417), reg(16)], reg(644)),
                ("INT_ADD", [reg(16), const(4)], reg(16)),
                ("RETURN", [reg(644)], None)]
    for row in rows:
        entry = int(row["va"], 16)
        instructions = [(entry, [("COPY", [const(0xdead)], reg(0))]),
                        (entry+1, ret())]
        if entry == SPRINTF:
            instructions += [(entry+8, [("COPY", [const(0xcafe)], reg(0))]),
                             (entry+9, ret())]
        fn(entry, instructions)
    m.alt_seeds.add(SPRINTF+8)
    for entry, indirect in [(0x1000, False), (0x1100, True)]:
        fn(entry, [(entry, [
            ("INT_SUB", [reg(16), const(4)], reg(16)),
            ("STORE", [const(417), reg(16), const(entry+1)], None),
            ("COPY", [const(SPRINTF)], reg(8)),
            ("CALLIND" if indirect else "CALL",
             [reg(8) if indirect else ram(SPRINTF)], None)]),
            (entry+1, [("COPY", [const(0x1234)], reg(0x300)),
                       ("RETURN", [reg(644)], None)])])
    for entry, dest, kind in [(0x1200, SPRINTF, "BRANCH"),
                               (0x1300, SPRINTF+8, "BRANCH"),
                               (0x1400, SPRINTF, "BRANCHIND")]:
        fn(entry, [(entry, [(kind, [ram(dest) if kind == "BRANCH" else
                                  const(dest)], None)])])
    m.compute_alt_entries()
    return m


def gates(pl, m, rows, directory):
    import crt_match
    table = directory / "table.json"
    image = directory / "fake-image"
    image.write_bytes(b"authored gate fixture, not a PE")
    def load(candidate, module=None):
        table.write_text(json.dumps(candidate))
        (module or m).enable_crt_overrides(str(table), str(image))
    def rejected(action):
        before = dict(m.crt_overrides)
        try:
            action()
        except pl.LiftError:
            assert m.crt_overrides == before
        else:
            raise AssertionError("bad gate accepted")
    rejected(lambda: load(rows))  # actual hash rejection, no mocks
    with patch("pcodelift.hashlib.sha256") as digest, patch("pe.PEImage") as pe:
        digest.return_value.hexdigest.return_value = crt_match.IMAGE_SHA256
        pe.return_value.image_base = 0x400000
        load(rows)
        assert len(m.crt_overrides) == 33 and 0x68a788 not in m.crt_overrides
        for key, value in [("abi", "stdcall"), ("try_symbol", "bad();"),
                           ("enabled", 1), ("services", ["call_guest"]),
                           ("image_sha256", "0"*64), ("review_status", "unreviewed")]:
            bad = copy.deepcopy(rows); bad[0][key] = value
            rejected(lambda: load(bad))
        rejected(lambda: load(rows[:-1]))
        rejected(lambda: load(rows + [rows[0]]))
        bad = copy.deepcopy(rows)
        next(r for r in bad if r["operation"] == "D2R_CRT_BSEARCH")["enabled"] = True
        rejected(lambda: load(bad))
        wrong = copy.deepcopy(m); wrong.image_base += 0x10000
        rejected(lambda: load(rows, wrong))
        wrong = copy.deepcopy(m); wrong.language_id = "x86:LE:64:default"
        rejected(lambda: load(rows, wrong))
        wrong = copy.deepcopy(m); wrong.functions[SPRINTF]["ops"] = []
        rejected(lambda: load(rows, wrong))
        subset = copy.deepcopy(m)
        table.write_text(json.dumps(rows))
        subset.enable_crt_overrides(str(table), str(image), {MEMSET})
        assert subset.crt_overrides == {MEMSET: "d2r_crtn_memset"}
        disabled = copy.deepcopy(rows)
        for row in disabled: row["enabled"] = False
        load(disabled)
        assert not m.crt_overrides
        load(rows)
    # Exercise public CLI plumbing without requiring private game bytes.
    source = directory / "authored.json"
    source.write_text(json.dumps(dict(language_id=m.language_id, image_base=m.image_base,
        functions=list(m.functions.values()), spaces={"417":"ram"}, alt_seeds=[SPRINTF+8])))
    import contextlib
    import io
    with contextlib.redirect_stdout(io.StringIO()), contextlib.redirect_stderr(io.StringIO()):
        assert pl.main([str(source), "-o", str(directory/"rejected.c"),
                        "--crt-overrides", str(table)]) == 2
        assert not (directory/"rejected.c").exists()
        with patch("pcodelift.hashlib.sha256") as digest, patch("pe.PEImage") as pe:
            digest.return_value.hexdigest.return_value = crt_match.IMAGE_SHA256
            pe.return_value.image_base = 0x400000
            for output, extra in [(directory/"cli.c", []), (directory/"cli-chunks", ["--chunk","8"])]:
                assert pl.main([str(source), "-o", str(output), "--crt-overrides", str(table),
                                "--image", str(image), *extra]) == 0
            assert "if (!d2r_crtn_sprintf(c)) l_00684f6a(c);" in (directory/"cli.c").read_text()
            assert "f_00684f6a" in (directory/"cli-chunks/targets.c").read_text()
    print("CRT gates: PASS (identity, base, architecture, ABI, metadata, service, fallback, selection)")


HARNESS = r'''#include "d2r/cpu.h"
#include <assert.h>
#include <stdio.h>
extern const d2r_target g_d2r_targets[];
extern const uint32_t g_d2r_target_count;
void f_00001000(d2r_cpu *c);
void f_00001100(d2r_cpu *c);
void f_00001200(d2r_cpu *c);
void f_00001300(d2r_cpu *c);
void f_00001400(d2r_cpu *c);
void l_00684f6a(d2r_cpu *c);
void l_00684ef0(d2r_cpu *c);
static void put(d2r_cpu *c, uint32_t at, uint32_t val) {
    d2r_store(c->mem, at, 4, val, 0);
}
static void setup(d2r_cpu *c, int unsupported, int caller) {
    d2r_cpu_init(c, c->mem);
    d2r_reg_put(c, 16, 4, caller ? 0x8000 : 0x7ffc);
    put(c, 0x7ffc, 0xabcdef);
    put(c, 0x8000, 0x9000); put(c, 0x8004, 0xa000); put(c, 0x8008, 7);
    put(c, 0x966024, 0);
    put(c, 0xa000, unsupported ? 0x6625 : 0x6425); /* %f / %d */
    put(c, 0x9000, 0x55555555);
    for (unsigned r=12; r<=28; r+=4) if(r!=16) d2r_reg_put(c,r,4,0x99990000+r);
}
static void check(d2r_cpu *c, unsigned result, unsigned eip) {
    assert(d2r_reg_get(c, 0, 4)==result);
    assert(d2r_reg_get(c, 16, 4)==0x8000);
    assert(d2r_reg_get(c, 644, 4)==eip);
    for(unsigned r=12;r<=28;r+=4) if(r!=16) assert(d2r_reg_get(c,r,4)==0x99990000+r);
    assert(d2r_load(c->mem,0x8000,4,0)==0x9000);
    assert(d2r_load(c->mem,0x8004,4,0)==0xa000);
    assert(d2r_load(c->mem,0x8008,4,0)==7);
}
int main(void) {
    d2r_cpu c = {0}; c.mem=d2r_mem_create(0x1000000); assert(c.mem);
    d2r_set_targets(g_d2r_targets,g_d2r_target_count);
    for(int unsupported=0;unsupported<2;++unsupported) {
        for(int route=0;route<5;++route) {
            setup(&c,unsupported,route<2);
            switch(route) {
            case 0: f_00001000(&c); break;
            case 1: f_00001100(&c); break;
            case 2: f_00001200(&c); break;
            case 3: f_00001400(&c); break;
            default: d2r_dispatch(&c,0x684f6a,0); break;
            }
            check(&c,unsupported ? 0xdead : 1,route<2 ? 0x1001+route*0x100 : 0xabcdef);
            if(route<2) assert(d2r_reg_get(&c,0x300,4)==0x1234);
            assert(d2r_load(c.mem,0x9000,4,0)==(unsupported ? 0x55555555 : 0x55550037));
        }
    }
    setup(&c,0,0); f_00001300(&c); check(&c,0xcafe,0xabcdef);
    setup(&c,0,0); d2r_dispatch(&c,0x684f72,0); check(&c,0xcafe,0xabcdef);
    setup(&c,0,0); l_00684f6a(&c); check(&c,0xdead,0xabcdef);
    setup(&c,0,0); l_00684ef0(&c); check(&c,0xdead,0xabcdef);
    setup(&c,0,0); put(&c,0x8004,0x41); put(&c,0x8008,3);
    d2r_dispatch(&c,0x684ef0,0);
    assert(d2r_reg_get(&c,0,4)==0x9000 && d2r_reg_get(&c,16,4)==0x8000);
    assert(d2r_load(c.mem,0x9000,4,0)==0x55414141);
    setup(&c,0,0); d2r_dispatch(&c,0x68a788,0); check(&c,0xdead,0xabcdef);
    d2r_mem_destroy(c.mem);
    puts("CRT routing: PASS (16 authored routes; real predicates; cdecl frames; preserved GPRs)");
    return 0;
}
'''


def child(directory):
    import pcodelift as pl
    rows = json.loads((ROOT / "metadata/crt/overrides.json").read_text())
    m = fixture(pl, rows)
    selected = set(m.functions)
    default = pl.emit_tu(m, selected, {e: pl.FuncLifter(m.functions[e], m, selected)
                                     for e in selected})
    assert "crt_native.h" not in default and "void l_" not in default
    gates(pl, m, rows, directory)
    # Both ordinary and cross-chunk prototypes, combined with opt-in fp80.
    sources = []
    for mode in ("whole", "chunk"):
        groups = [sorted(selected)] if mode == "whole" else [[e] for e in sorted(selected)]
        paths = []
        for i, group in enumerate(groups):
            path = directory / f"{mode}-{i}.c"
            path.write_text(pl.emit_tu(m, set(group),
                {e: pl.FuncLifter(m.functions[e], m, selected, x87="fp80") for e in group},
                proto_entries=selected))
            paths.append(path)
        sources.append((mode, paths))
    targets = directory / "targets.c"; targets.write_text(pl.emit_targets_tu(m,selected))
    harness = directory / "harness.c"; harness.write_text(HARNESS)
    results = []
    for cc in ("gcc", "clang"):
        for mode, paths in sources:
            exe = directory / f"{mode}-{cc}"
            cmd = ["nice", "-n", "10", cc, "-std=c11", "-O1", "-Wall", "-Wextra", "-Werror",
                   "-fsanitize=undefined", "-fno-sanitize-recover=all", "-I"+str(ROOT/"runtime/include"),
                   *map(str,paths), str(targets), str(harness),
                   *[str(ROOT/"runtime/src"/(n+".c")) for n in ("cpu","address_space","crt_native")],
                   "-lm", "-o", str(exe)]
            run = subprocess.run(cmd, text=True, stdout=subprocess.PIPE, stderr=subprocess.STDOUT)
            (directory/f"{mode}-{cc}-build.log").write_text(run.stdout)
            results.append(dict(command=cmd, returncode=run.returncode))
            (directory/"commands.json").write_text(json.dumps(results,indent=2))
            if run.returncode: raise RuntimeError(run.stdout)
            run = subprocess.run([str(exe)],text=True,stdout=subprocess.PIPE,stderr=subprocess.STDOUT)
            (directory/f"{mode}-{cc}-run.log").write_text(run.stdout)
            assert run.returncode == 0, run.stdout
            print(cc, mode, run.stdout.strip(), flush=True)


def main():
    if len(sys.argv)==3 and sys.argv[1]=="--frozen":
        child(Path(sys.argv[2])); return
    parent=ROOT/"build/w16-crt-routing"; parent.mkdir(parents=True,exist_ok=True)
    directory=Path(tempfile.mkdtemp(prefix="proof-",dir=parent))
    snapshot=directory/"snapshot"; hashes={}
    for name in INPUTS:
        data=(ROOT/name).read_bytes(); hashes[name]=hashlib.sha256(data).hexdigest()
        dest=snapshot/name; dest.parent.mkdir(parents=True,exist_ok=True); dest.write_bytes(data)
    (directory/"input-hashes.json").write_text(json.dumps(hashes,indent=2)+"\n")
    cmd=[sys.executable,str(snapshot/"tools/recomp/test_pcodelift_crt.py"),"--frozen",str(directory)]
    run=subprocess.run(cmd,text=True,stdout=subprocess.PIPE,stderr=subprocess.STDOUT,
                       env={**os.environ,"PYTHONDONTWRITEBYTECODE":"1"})
    (directory/"verify.log").write_text(run.stdout); print(run.stdout,end="")
    drift=[n for n,h in hashes.items() if hashlib.sha256((ROOT/n).read_bytes()).hexdigest()!=h]
    (directory/"report.json").write_text(json.dumps(dict(command=cmd,returncode=run.returncode,
                          live_dependency_drift=drift,input_sha256=hashes),indent=2)+"\n")
    print("Evidence:",directory)
    print("live_dependency_drift:",drift)
    if run.returncode or drift: raise SystemExit(1)


if __name__ == "__main__":
    main()
