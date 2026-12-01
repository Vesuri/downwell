#!/usr/bin/env bash
set -euo pipefail
cd "$(dirname "$0")"
. ./env.sh
mkdir -p .run
restore() {
    make clean > .run/shop-restore.log 2>&1
    make -j4 SKIP_INTRO=0 SKIP_TO_GAME=0 SKIP_LEVEL=0 SHOP_VERIFY=0 SCENE_VERIFY=0 >> .run/shop-restore.log 2>&1
}
trap restore EXIT
make clean
make -j4 SKIP_TO_GAME=1 SHOP_VERIFY=1
# SHOP_VERIFY builds the scene verifier too and outgrows 4 MB Fast, like
# the other scene-verify targets: verify on 8 MB.
export MACHINE="${MACHINE:-a1200-fast}"
VERIFY_TIMEOUT_SECONDS="${VERIFY_TIMEOUT_SECONDS:-120}" \
GDB_SOURCE=verify_gameplay_shop.gdb READY_MARKER=DOWNWELL_GAMEPLAY_SHOP_READY \
READY_DESCRIPTION="live shop purchase and retained overlay" bash verify_startup.sh
