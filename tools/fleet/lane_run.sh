#!/usr/bin/env bash
# lane_run.sh — the w82-run3 one-command lane runner (the consolidation
# protocol, LANE-CLAIM-lane-consolidation). Replaces the per-run driver
# scripts (run27_driver.sh / run28_driver.sh / ad-hoc nohup boots):
#
#   boot via run3.py  ->  attach gamectl concurrently  ->  postmortem
#   on exit  ->  archive the session records + the save, delete the
#   sandbox and artifacts.
#
# Usage:
#   lane_run.sh [OPTIONS] RUN_NAME INPUT_SCRIPT [-- GAMECTL_ARGS...]
#
# Options:
#   --dry-run      validate everything and print the plan; no run dir,
#                  no guest boot (the argument/structure test)
#   --guest-s N    guest watchdog seconds, exported as W82_GUEST_S
#                  (default: run3.py's own 3000)
#   --no-gamectl   boot only; skip the gamectl attach (postmortem and
#                  archive still run)
#   --keep         skip the archive step (records stay in the run dir;
#                  debugging)
#   -h|--help
#   -- GAMECTL_ARGS  passed to gamectl.py verbatim, e.g.
#                  -- --wx 5499 --wy 4689 --correct --no-tail
#
# Examples:
#   lane_run.sh run56 build/w82-run3/input-run18.txt -- \
#       --wx 5499 --wy 4689 --correct --no-tail
#   lane_run.sh --dry-run --guest-s 600 run56 build/w82-run3/input-run18.txt
#
# Canonical copy: tools/fleet/lane_run.sh (tracked; build/ is
# gitignored). Runnable copy: build/w82-run3/lane_run.sh.
# Single-writer: one lane_run at a time (flock); gamectl's own
# competing-drivers audit still applies.

set -uo pipefail

usage() { sed -n '2,/^set -uo/p' "$0" | sed '/^set -uo/d; s/^# \{0,1\}//'; }

# ---- resolve the repo root (works from tools/fleet/ AND build/w82-run3/)
SELF_DIR="$(cd "$(dirname "$0")" && pwd)"
ROOT="$(cd "$SELF_DIR/../.." && pwd)"
LANE="$ROOT/build/w82-run3"
RUN3="$LANE/run3.py"
GCTL="$LANE/gamectl.py"
POSTMORTEM="$ROOT/tools/recomp/difftest/run_postmortem.py"
LOCK="$LANE/.lane_run.lock"

GUEST_S=""          # empty -> inherit run3.py's default (3000)
DRY_RUN=0
NO_GAMECTL=0
KEEP=0
NAME=""
SCRIPT=""

# ---- argument parsing ----------------------------------------------------
while [ $# -gt 0 ]; do
  case "$1" in
    --dry-run)    DRY_RUN=1 ;;
    --guest-s)    [ $# -ge 2 ] || { echo "lane_run: --guest-s needs a value" >&2; exit 2; }
                  GUEST_S="$2"; shift ;;
    --guest-s=*)  GUEST_S="${1#*=}" ;;
    --no-gamectl) NO_GAMECTL=1 ;;
    --keep)       KEEP=1 ;;
    -h|--help)    usage; exit 0 ;;
    --)           shift; break ;;
    -*)           echo "lane_run: unknown option $1" >&2; usage >&2; exit 2 ;;
    *)
      if [ -z "$NAME" ]; then NAME="$1"
      elif [ -z "$SCRIPT" ]; then SCRIPT="$1"
      else echo "lane_run: unexpected argument $1" >&2; usage >&2; exit 2; fi
      ;;
  esac
  shift
done
GAMECTL_ARGS=("$@")   # whatever followed --

fail() { echo "lane_run: $*" >&2; exit 2; }

[ -n "$NAME" ]   || fail "RUN_NAME required (see --help)"
[ -n "$SCRIPT" ] || fail "INPUT_SCRIPT required (see --help)"
case "$NAME" in
  [A-Za-z0-9]*) : ;;
  *) fail "RUN_NAME must be a single safe path component (got '$NAME')" ;;
esac
case "$NAME" in */*|*.py|*.sh) fail "RUN_NAME '$NAME' looks like a path/script, not a run name" ;; esac

# ---- validations (shared by dry-run and the real run) ---------------------
[ -f "$RUN3" ]        || fail "runner missing: $RUN3"
[ -f "$GCTL" ]        || fail "driver missing: $GCTL"
[ -f "$POSTMORTEM" ]  || fail "postmortem missing: $POSTMORTEM"
[ -f "$SCRIPT" ]      || fail "input script not readable: $SCRIPT"
[ -e "$LANE/$NAME" ]  && fail "run dir already exists: $LANE/$NAME (run3.py mkdir would fail; pick a fresh name)"
if [ -n "$GUEST_S" ]; then
  case "$GUEST_S" in ''|*[!0-9]*) fail "--guest-s must be an integer (got '$GUEST_S')" ;; esac
fi

RUNDIR="$LANE/$NAME"
ARCH="$LANE/archive/runs/$NAME"

# ---- the plan (printed by dry-run; echoed before the real run) -----------
plan() {
  echo "lane_run plan:"
  echo "  run name        : $NAME"
  echo "  input script    : $SCRIPT"
  echo "  run dir         : $RUNDIR"
  echo "  guest watchdog  : ${GUEST_S:-<run3.py default 3000>} s (W82_GUEST_S)"
  if [ "$NO_GAMECTL" = 1 ]; then
    echo "  gamectl         : SKIPPED (--no-gamectl)"
  else
    echo "  gamectl         : python3 $GCTL $RUNDIR ${GAMECTL_ARGS[*]:-<defaults>}"
  fi
  echo "  postmortem      : python3 $POSTMORTEM $RUNDIR"
  if [ "$KEEP" = 1 ]; then
    echo "  archive         : SKIPPED (--keep)"
  else
    echo "  archive         : $ARCH (records + save; sandbox and shots deleted)"
  fi
}

if [ "$DRY_RUN" = 1 ]; then
  echo "lane_run: DRY RUN (no guest boot, no dirs created)"
  plan
  echo "lane_run: dry-run OK — arguments parse, all lane components present"
  exit 0
fi

# ---- real run --------------------------------------------------------------
cd "$ROOT"

exec 9>"$LOCK"
flock -n 9 || fail "another lane_run holds $LOCK — one lane run at a time"
echo $$ > "$LOCK"

RUNNER_PID=""
GCTL_PID=""
cleanup() {
  [ -n "$GCTL_PID" ]  && kill "$GCTL_PID"  2>/dev/null
  [ -n "$RUNNER_PID" ] && kill "$RUNNER_PID" 2>/dev/null
}
trap cleanup INT TERM

echo "lane_run: booting guest for '$NAME' ..."
if [ -n "$GUEST_S" ]; then
  W82_GUEST_S="$GUEST_S" python3 "$RUN3" "$NAME" "$SCRIPT" \
    > "$RUNDIR.runner.log" 2>&1 &
else
  python3 "$RUN3" "$NAME" "$SCRIPT" > "$RUNDIR.runner.log" 2>&1 &
fi
RUNNER_PID=$!

if [ "$NO_GAMECTL" = 0 ]; then
  # the run27-proven attach: wait for the guest's manifest pid + the
  # control fifo (run3.py writes the manifest before the fifo is
  # consumed; gamectl's open() retries cover the rest), then launch
  # gamectl so it drives while the prefix plays.
  fifo_ok=0
  for i in $(seq 1 120); do
    if [ -p "$RUNDIR/control.fifo" ] && grep -q '"pid"' "$RUNDIR/manifest.json" 2>/dev/null; then
      fifo_ok=1; break
    fi
    kill -0 "$RUNNER_PID" 2>/dev/null || break
    sleep 1
  done
  if [ "$fifo_ok" = 1 ]; then
    echo "lane_run: fifo ready at T+${i}s — attaching gamectl"
    python3 "$GCTL" "$RUNDIR" ${GAMECTL_ARGS+"${GAMECTL_ARGS[@]}"} \
      > "$RUNDIR.gamectl-driver.log" 2>&1 &
    GCTL_PID=$!
  else
    echo "lane_run: WARNING — control fifo never appeared; skipping gamectl (see $RUNDIR.runner.log)"
  fi
fi

RUNNER_RC=0
wait "$RUNNER_PID" || RUNNER_RC=$?
RUNNER_PID=""
GCTL_RC=""
if [ -n "$GCTL_PID" ]; then
  GCTL_RC=0
  wait "$GCTL_PID" || GCTL_RC=$?
  GCTL_PID=""
fi
trap - INT TERM
rm -f "$LOCK"

echo "lane_run: guest exited (runner rc $RUNNER_RC, gamectl rc ${GCTL_RC:-skipped})"
plan

# ---- postmortem (a report, not a gate; always rc 0) -----------------------
if [ -f "$RUNDIR/manifest.json" ]; then
  python3 "$POSTMORTEM" "$RUNDIR" 2>&1 | tee "$RUNDIR.postmortem.txt"
else
  echo "lane_run: WARNING — no manifest.json (boot failed early); postmortem skipped" \
    | tee "$RUNDIR.postmortem.txt"
fi

# ---- archive: records + save; then the sandbox/artifacts go ---------------
if [ "$KEEP" = 0 ]; then
  mkdir -p "$ARCH"
  # records inside the run dir ...
  for f in manifest.json input.txt sent.jsonl steer.jsonl \
           gamectl.sent.jsonl gamectl.log stdout.txt stderr.txt; do
    [ -f "$RUNDIR/$f" ] && mv "$RUNDIR/$f" "$ARCH/" || true
  done
  # ... and the lane-root $NAME.* logs this script wrote
  for f in "$RUNDIR.runner.log" "$RUNDIR.gamectl-driver.log" \
           "$RUNDIR.postmortem.txt"; do
    [ -f "$f" ] && mv "$f" "$ARCH/" || true
  done
  # the save is the one artifact worth keeping (the consolidation rule:
  # archive saves + session records; sandboxes are deleted)
  if [ -d "$RUNDIR/sandbox/Diablo II/Save" ]; then
    mkdir -p "$ARCH/save"
    cp -a "$RUNDIR/sandbox/Diablo II/Save/." "$ARCH/save/"
  fi
  [ -d "$RUNDIR/shots" ] && ls "$RUNDIR/shots" > "$ARCH/shots.list"
  rm -rf "$RUNDIR"
  echo "lane_run: archived to $ARCH (sandbox and artifacts deleted)"
fi

echo "lane_run: done — $NAME"
exit "$RUNNER_RC"
