#!/bin/sh
# Build only; no switch or controller access.
set -eu
cd "$(dirname "$0")/.."
make_cmd=${MAKE:-make}
for machine in KEEPLINK_KP_9000_9XHML_X_V3_1 DOTX_DX_1009N; do
    # Shared generated assets/version headers require serialized machine builds.
    "$make_cmd" -j "${JOBS:-8}" "$@" MACHINE="$machine" \
        UNIFI_MODEL=USWED36 UNIFI_VERSION=2.1.8.971 \
        NO_POE=1 FLASH_DUMP=1 CONFIG=configs/our-switches.txt
done
python3 tools/check_our_switches.py --images
