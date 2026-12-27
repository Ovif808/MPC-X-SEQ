#!/usr/bin/env bash
# Called by Open MPC's reusable vst-release workflow from the repository root.
set -euo pipefail
: "${MPC_VST:?Open MPC workflow must set MPC_VST}"
test -x "$MPC_VST/tools/build_port.sh"
"$MPC_VST/tools/build_port.sh" port/vst.json armv7
test -s port/build/mpc_xseq.so
test -f port/build/pluginlist-entry.xml
test -f "port/build/skin/OSC - VST - MPC X-SEQ/Plugin Skins/TUI.json"
echo "[X-SEQ] ARMv7 plugin and OSC skin generated."
