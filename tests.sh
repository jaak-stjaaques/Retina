#!/bin/sh
# SPDX-License-Identifier: GPL-3.0-only
# The app in the host simulator. Its simulated partner speaks Ableton Link only, so this test build (never the
# firmware) has Link in it.
set -e
cd "$(dirname "$0")"
T=$(mktemp -d)
cp -r app "$T/app"
echo 'link = true' >> "$T/app/fm1.toml"
sed 's/plat_net_join(SY_MCAST);/& plat_link_enable(1);/' app/app.c > "$T/app/app.c"
grep -q 'plat_link_enable(1)' "$T/app/app.c"
python3 base/tools/build.py "$T/app" --host 2>/dev/null
"$T/app/build/host/sympathy_host" app/tests/signal.txt "$T"
