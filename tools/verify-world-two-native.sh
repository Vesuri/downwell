#!/usr/bin/env bash
set -euo pipefail

root=$(cd "$(dirname "$0")/.." && pwd)
route=${1:-world-two}
case "$route" in
  world-two|world-two-hard) ;;
  *) echo "usage: $0 [world-two|world-two-hard]" >&2; exit 2 ;;
esac
if (( $# > 1 )); then echo "usage: $0 [world-two|world-two-hard]" >&2; exit 2; fi

export DOWNWELL_ROUTE_TAPE="$root/tmp/world-two-routes/$route"
for extension in inputs states end unowned.sounds; do
  if [[ ! -s $DOWNWELL_ROUTE_TAPE.$extension ]]; then
    echo "Run make test-world-two-ownership to prepare $route." >&2
    exit 1
  fi
done

out=${DOWNWELL_AMIGA_OUT:-$root/amiga/out}
out=$(cd "$out" && pwd)
work=$(mktemp -d "$root/tmp/verify-$route.XXXXXX")
mkdir "$work/amiga" "$work/tmp"
cp "$root/amiga/"{env.sh,machine.sh,verify_startup.sh,verify_startup.gdb} "$work/amiga/"
if [[ ${DOWNWELL_ROUTE_CENSUS:-0} == 1 ]]; then
  cp "$root/amiga/census_dump.gdb" "$work/amiga/"
fi
ln -s "$out" "$work/amiga/out"
echo "Native replay evidence in $work"

unset VERIFY_SAVE
if [[ $route == world-two-hard ]]; then
  export VERIFY_SAVE="$work/save.ini"
  printf '[stats]\nhardUnlocked="1.000000"\n[option]\nhardMode="1.000000"\n' > "$VERIFY_SAVE"
fi

export GDB="$root/tools/verify-world-one-native.py" DOWNWELL_ROUTE_WORLD_TWO=1
export READY_MARKER=DOWNWELL_WORLD_TWO_READY READY_DESCRIPTION="$route replay to the aquifer"
if [[ ${DOWNWELL_ROUTE_TRACE:-0} != 0 ]]; then
  export READY_MARKER=DOWNWELL_WORLD_ONE_TRACE_READY READY_DESCRIPTION="$route instruction trace"
fi
export MACHINE=${MACHINE:-a1200-4m} FSUAE_CLAIM_STRICT=1
export VERIFY_TIMEOUT_SECONDS=${VERIFY_TIMEOUT_SECONDS:-2500}
export DOWNWELL_ROUTE_SECONDS=$VERIFY_TIMEOUT_SECONDS
exec "$work/amiga/verify_startup.sh"
