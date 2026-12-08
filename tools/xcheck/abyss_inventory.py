#!/usr/bin/env python3
"""Reproducible physical-line census (comments/blanks included), no source export."""
from collections import Counter, defaultdict
import json
from pathlib import Path
import subprocess

ROOT = Path(__file__).resolve().parents[2]


def inventory():
    results = []
    for name, license_name in [("AbyssEngine", "MIT"), ("AbyssEngineOld", "GPL-3.0"), ("OpenDiablo2", "GPL-3.0")]:
        root = ROOT / "reference/prior-art/abyss" / name
        revision = subprocess.check_output(["git", "-C", str(root), "rev-parse", "HEAD"], text=True).strip()
        files = []
        groups = defaultdict(lambda: {"files": 0, "lines": 0, "stems": []})
        extensions = Counter()
        for p in sorted(root.rglob("*")):
            if ".git" in p.parts or p.suffix not in {".c", ".h", ".cpp", ".hpp", ".lua"}:
                continue
            rel = p.relative_to(root)
            lines = len(p.read_text(errors="replace").splitlines())
            files.append({"path": rel.as_posix(), "lines": lines})
            extensions[p.suffix] += lines
            group = groups[str(rel.parent)]
            group["files"] += 1
            group["lines"] += lines
            if p.stem not in group["stems"]: group["stems"].append(p.stem)
        results.append({"name": name, "revision": revision, "license": license_name,
                        "files": files, "groups": dict(groups), "extension_lines": dict(extensions),
                        "total_lines": sum(f["lines"] for f in files)})
    return results


if __name__ == "__main__":
    print(json.dumps(inventory(), indent=2))
