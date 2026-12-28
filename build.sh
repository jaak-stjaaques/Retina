#!/bin/sh
# SPDX-License-Identifier: GPL-3.0-only
# Build SYMPATHY: app/build/sympathy.fwsc (see base/README.md for the toolchain and the SDK)
set -e
cd "$(dirname "$0")"
export JIELI_TOOLCHAIN="${JIELI_TOOLCHAIN:-$HOME/.jieli/toolchain}"
export AC79_SDK="${AC79_SDK:-$HOME/fw-AC79_AIoT_SDK}"
exec "${PYTHON:-python3}" base/tools/build.py app "$@"
