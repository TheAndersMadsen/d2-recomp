#!/usr/bin/env python3
"""Convert the newest N shots of a role to PNG and print its log tail.

    look.py RUN ROLE [N] [--grep REGEX]
"""
import argparse
import re
import sys
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
from ppm2png import convert  # noqa: E402

LANE = Path(__file__).resolve().parents[2] / "build/w80-tcpip"


def main(argv=None) -> int:
    ap = argparse.ArgumentParser(description=__doc__.splitlines()[0])
    ap.add_argument("run")
    ap.add_argument("role", choices=("host", "join"))
    ap.add_argument("n", type=int, nargs="?", default=1)
    ap.add_argument("--grep", default=r"^(INPUT-SHOT|INPUT-STREAM|BLOCKER|RESULT|EXIT|"
                    r"STOP|TEARDOWN|WINSOCK|FAIL|LATE)")
    ap.add_argument("--tail", type=int, default=6)
    args = ap.parse_args(argv)
    run = Path(args.run)
    if not run.is_absolute() and not run.exists():
        run = LANE / args.run
    out = run / args.role
    shots = sorted((out / "shots").glob("*.ppm"))
    for shot in shots[-args.n:] if args.n else []:
        png = shot.with_suffix(".png")
        if not png.exists():
            try:
                convert(shot, png)
            except (ValueError, OSError) as e:
                print(f"{shot}: {e}")
                continue
        print(png)
    pat = re.compile(args.grep)
    lines = (out / "stdout.txt").read_text(errors="replace").splitlines()
    hits = [ln for ln in lines if pat.search(ln)]
    for ln in hits[-args.tail:]:
        print(ln[:220])
    return 0


if __name__ == "__main__":
    sys.exit(main())
