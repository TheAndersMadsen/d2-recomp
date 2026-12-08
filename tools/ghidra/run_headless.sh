#!/bin/sh
# run_headless.sh — run a Ghidra headless post-script over one binary.
#
#   run_headless.sh [-k PROJ] [-f] <binary> <out.json>       # legacy: export_meta.py
#   run_headless.sh [-k PROJ] [-f] <binary> script.py [args] # any post-script
#
# Modes:
#   default    throwaway project (/tmp/opencode/ghidra-proj/<name>), wiped
#              before and after: full import + auto-analysis every run.
#   -k PROJ    persistent project /tmp/opencode/ghidra-keep/PROJ: the first run
#              imports and analyzes, the program is SAVED in the project, and
#              every later -k PROJ run against the same binary reuses the
#              analyzed program (Ghidra skips analysis when already marked
#              analyzed). Never pointed at the MCP-owned ~/GhidraProjects.
#   -f         with -k: wipe the persistent project first (force re-analysis).
#
# Environment:
#   MAXMEM     JVM max heap, e.g. MAXMEM=16G (default 4g). Applied via
#              _JAVA_OPTIONS, which the JVM honors regardless of launcher.
#
# Notes:
# - Ghidra refuses project paths containing any '.'-prefixed element, which
#   rules out everything under the .t3 worktree; hence /tmp/opencode.
# - Ghidra 12.x runs Python scripts through PyGhidra (CPython3). Plain
#   analyzeHeadless rejects .py post-scripts ("Ghidra was not started with
#   PyGhidra"), so we launch via the `pyghidra` headless CLI instead.
# - Projects are locked while a JVM has them open: do not run two exports
#   concurrently against the same -k PROJ.
set -eu

KEEP=""
FRESH=""
while getopts k:f opt; do
    case $opt in
        k) KEEP=$OPTARG ;;
        f) FRESH=1 ;;
        *) echo "usage: $0 [-k PROJ] [-f] <binary> {<out.json> | script.py [args...]}" >&2; exit 2 ;;
    esac
done
shift $((OPTIND - 1))

[ $# -ge 2 ] || { echo "usage: $0 [-k PROJ] [-f] <binary> {<out.json> | script.py [args...]}" >&2; exit 2; }

BIN=$(readlink -f "$1"); shift
FIRST=$1
case $FIRST in
    *.py)
        SCRIPT=$(readlink -f "$FIRST"); shift
        set -- "$SCRIPT" "$@"
        ;;
    *)
        set -- "$(dirname "$0")/export_meta.py" "$FIRST"
        ;;
esac

if [ -n "$KEEP" ]; then
    PROJ=/tmp/opencode/ghidra-keep/$KEEP
else
    PROJ=${TMPDIR:-/tmp}/opencode/ghidra-proj/$$
fi

GHIDRA_INSTALL_DIR=${GHIDRA_INSTALL_DIR:-$HOME/.local/share/ghidra-agent/ghidra_12.1.4_PUBLIC}
JAVA_HOME=${JAVA_HOME:-$HOME/.local/share/ghidra-agent/jdk}
VENV=${GHIDRA_VENV:-$HOME/.local/share/ghidra-agent/venv}
export GHIDRA_INSTALL_DIR JAVA_HOME
export PATH="$VENV/bin:$JAVA_HOME/bin:/usr/bin:/bin"
export ANONYMIZED_TELEMETRY=False
export _JAVA_OPTIONS="${_JAVA_OPTIONS:-} -Xmx${MAXMEM:-4g}"

if [ -n "$FRESH" ] || [ -z "$KEEP" ]; then
    rm -rf "$PROJ"
fi
mkdir -p "$PROJ"

# best effort: create parent dirs for path-like script arguments (output files)
for a in "$@"; do
    case $a in
        *.json|*.jsonl|*.txt|*.log) mkdir -p "$(dirname "$a")" ;;
    esac
done

START=$(date +%s)
# --verbose: without it Ghidra suppresses ALL console logging including script
# tracebacks, and the pyghidra CLI exits 0 even when the post-script raised.
"$VENV/bin/pyghidra" --project-path "$PROJ" --project-name d2r --verbose \
    "$BIN" "$@"
rc=$?
WALL=$(( $(date +%s) - START ))

if [ -z "$KEEP" ]; then
    rm -rf "$PROJ"
fi
echo "run_headless: wall ${WALL}s"
[ "$rc" -eq 0 ] || exit "$rc"
