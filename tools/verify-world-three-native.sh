#!/usr/bin/env bash
set -euo pipefail

root=$(cd "$(dirname "$0")/.." && pwd)
route=${1:-world-three}
case "$route" in
  world-three|world-three-hard|aquifer-drown|aquifer-shop|aquifer-reward|aquifer-timeout) ;;
  *) echo "usage: $0 [world-three|world-three-hard|aquifer-drown|aquifer-shop|aquifer-reward|aquifer-timeout]" >&2; exit 2 ;;
esac
if (( $# > 1 )); then echo "Expected one route." >&2; exit 2; fi
export DOWNWELL_ROUTE_TAPE="$root/tmp/world-three-routes/$route"
for extension in inputs states aquifer end; do
  if [[ ! -f $DOWNWELL_ROUTE_TAPE.$extension ]]; then
    echo "Run make test-world-three-ownership to prepare $route." >&2
    exit 1
  fi
done

out=$(cd "${DOWNWELL_AMIGA_OUT:-$root/amiga/out}" && pwd)
defines="$out/Downwell.defines"
# DOWNWELL_ROUTE_BOB_ORACLE=1 replays a ROUTE_BOB_VERIFY=1 build.
admitted='^$'
[[ ${DOWNWELL_ROUTE_BOB_ORACLE:-0} == 1 ]] && admitted='^-DDOWNWELL_ROUTE_BOB_VERIFY$'
if [[ ! -f $defines ]] || grep -Ev -- "$admitted" "$defines" |
    grep -Eq -- '^-DDOWNWELL_(COLLISION_OWNER|SCENE_COLLISION_BACKEND|SKIP_|.*_VERIFY)'; then
  echo "Build the ordinary game with COLLISION_OWNER=0 before replaying." >&2
  exit 1
fi
if [[ $route == aquifer-reward ]]; then
  grep -qx -- '-DDOWNWELL_START_AREA=3' "$defines" ||
    { echo "aquifer-reward uses the START_AREA=3 development build." >&2; exit 1; }
elif grep -q -- '^-DDOWNWELL_START_AREA=' "$defines"; then
  echo "$route uses START_AREA=1." >&2
  exit 1
fi

work=$(mktemp -d "$root/tmp/verify-$route.XXXXXX")
mkdir "$work/amiga"
cp "$root/amiga/"{env.sh,machine.sh,verify_startup.sh,verify_startup.gdb} "$work/amiga/"
if [[ ${DOWNWELL_ROUTE_CENSUS:-0} == 1 ]]; then
  cp "$root/amiga/census_dump.gdb" "$work/amiga/"
fi
ln -s "$out" "$work/amiga/out"
echo "Native replay evidence in $work"
unset VERIFY_SAVE
if [[ $route == world-three-hard || $route == aquifer-reward ]]; then
  export VERIFY_SAVE="$work/save.ini"
  printf '[stats]\nhardUnlocked="1.000000"\n[option]\nhardMode="1.000000"\n' > "$VERIFY_SAVE"
fi

export GDB="$root/tools/verify-world-three-native.py"
export READY_MARKER=DOWNWELL_WORLD_THREE_READY READY_DESCRIPTION="$route input replay"
export MACHINE=${MACHINE:-a1200-4m} FSUAE_CLAIM_STRICT=1
export VERIFY_TIMEOUT_SECONDS=${VERIFY_TIMEOUT_SECONDS:-2500}
exec "$work/amiga/verify_startup.sh"
