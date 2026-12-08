#!/usr/bin/env python3
"""Compare standalone codec stages on sectors of the real member sweep.
Raw sectors stay under build/abyss-harvest; no reference bytes are tracked.
"""
import argparse
from collections import Counter, defaultdict
import importlib.util
import json
from pathlib import Path
import struct
import subprocess
import sys
import tempfile

sys.dont_write_bytecode = True  # Keep imported reference/tool caches out of shared paths.

from abyss_xcheck import ROOT, BUILD, UPSTREAM


def build_stages(out, cc):
    paths = [ROOT / "tools/xcheck/abyss_stages.c"] + [UPSTREAM / "src" / p for p in
        ["util/Huffman.c", "util/WavDecompress.c", "util/BitReader.c", "util/Implode.c", "common/MemoryStream.c"]]
    objects = []
    with (out / "compile.log").open("w") as log:
        for i, path in enumerate(paths):
            obj = out / f"{i}.o"
            subprocess.run(["nice", "-n", "10", cc, "-std=c11", "-O1", "-Wall", "-Wextra",
                            *(["-Werror"] if i == 0 else []), "-I" + str(ROOT / "runtime/include"),
                            "-I" + str(UPSTREAM / "src"), "-c", str(path), "-o", str(obj)],
                           stdout=log, stderr=log, check=True)
            objects.append(str(obj))
        binary = out / "abyss_stages"
        subprocess.run([cc, *objects, "-lz", "-lbz2", "-o", str(binary)], stdout=log, stderr=log, check=True)
    return binary


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("members", type=Path)
    parser.add_argument("--cc", choices=["gcc", "clang"], default="gcc")
    args = parser.parse_args()
    out = Path(tempfile.mkdtemp(prefix="stages-", dir=BUILD))
    print("output:", out, flush=True)
    spec = importlib.util.spec_from_file_location("mpq", ROOT / "tools/mpq.py")
    mpq = importlib.util.module_from_spec(spec)
    spec.loader.exec_module(mpq)
    binary = build_stages(out, args.cc)
    groups = defaultdict(list)
    for line in args.members.read_text().splitlines():
        row = json.loads(line)
        groups[row["archive"]].append(row["member"])
    totals = Counter()
    failures = []
    masks = Counter()
    with (out / "sectors.jsonl").open("w") as log:
        for archive, names in groups.items():
            data = Path(archive).read_bytes()
            a = mpq.MpqArchive(data)
            for name in names:
                entry = a.find_hash(name)
                if entry is None: continue
                b = a.blocks[entry.block_index]
                if not b.flags & mpq.FLAG_COMPRESS or b.flags & (mpq.FLAG_SINGLE_UNIT | mpq.FLAG_PATCH_FILE): continue
                nsector = (b.fsize + a.sector_size - 1) // a.sector_size
                start = a.header_offset + b.offset
                offsets = data[start:start + (nsector + 1) * 4]
                key = a.file_key(b, name)
                if b.flags & mpq.FLAG_ENCRYPTED: offsets = mpq._decrypt_bytes(offsets, (key - 1) & mpq.U32)
                offsets = struct.unpack("<" + "I" * (nsector + 1), offsets)
                for i in sorted(set([0, nsector // 2, nsector - 1])):
                    if i < 0: continue
                    expected = min(a.sector_size, b.fsize - i * a.sector_size)
                    chunk = data[start + offsets[i]: start + offsets[i+1]]
                    if len(chunk) == expected: continue
                    if b.flags & mpq.FLAG_ENCRYPTED: chunk = mpq._decrypt_bytes(chunk, (key + i) & mpq.U32)
                    if not chunk or chunk[0] not in [1, 8, 0x40, 0x80, 0x41, 0x81]: continue
                    mask = chunk[0]
                    path = out / "sector.bin"
                    path.write_bytes(chunk[1:])
                    command = [str(binary), str(path), str(mask), str(expected)]
                    p = subprocess.run(command, capture_output=True, text=True, timeout=15)
                    row = {"archive": archive, "member": name, "sector": i, "mask": mask,
                           "returncode": p.returncode, "stderr": p.stderr}
                    masks[hex(mask)] += 1
                    if p.returncode:
                        retained = out / f"failure-{len(failures)}.bin"
                        retained.write_bytes(chunk[1:])
                        row["repro"] = [str(binary), str(retained), str(mask), str(expected)]
                        failures.append(row)
                    else:
                        row["measurements"] = json.loads(p.stdout)
                        totals.update(row["measurements"])
                        totals["sectors"] += 1
                    log.write(json.dumps(row) + "\n")
            del a, data
    result = {"totals": dict(totals), "masks": dict(masks), "failures": failures}
    (out / "summary.json").write_text(json.dumps(result, indent=2) + "\n")
    print(json.dumps({"totals": dict(totals), "masks": dict(masks), "failure_count": len(failures)}), flush=True)
    return int(bool(failures))


if __name__ == "__main__":
    raise SystemExit(main())
