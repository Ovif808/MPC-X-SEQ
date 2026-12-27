#!/usr/bin/env bash
# Build script called by Open MPC's reusable vst-release workflow.
# The workflow runs this script from the checked-out repository root (working-directory: port).
set -euo pipefail

: "${MPC_VST:?Open MPC workflow must set MPC_VST}"

SCRIPT_DIR="$(cd -- "$(dirname -- "${BASH_SOURCE[0]}")" && pwd)"
VST_JSON="$SCRIPT_DIR/vst.json"
BUILD_DIR="$SCRIPT_DIR/build"

test -f "$VST_JSON"
test -x "$MPC_VST/tools/build_port.sh"

"$MPC_VST/tools/build_port.sh" "$VST_JSON" armv7

test -s "$BUILD_DIR/mpc_xseq.so"
test -f "$BUILD_DIR/pluginlist-entry.xml"
test -f "$BUILD_DIR/skin/OSC - VST - MPC X-SEQ/Plugin Skins/TUI.json"

echo "[X-SEQ] ARMv7 plugin and OSC skin generated."
