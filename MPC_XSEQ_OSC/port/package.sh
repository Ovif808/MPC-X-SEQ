#!/usr/bin/env bash
# Package the built ARMv7 plugin using Open MPC's official release helper.
set -euo pipefail
HERE="$(cd "$(dirname "$0")" && pwd)"
MPC_VST="${MPC_VST:-}"
VERSION="${VERSION:-1.0.0}"
if [ -z "$MPC_VST" ] || [ ! -f "$MPC_VST/tools/release.py" ]; then
  echo "Set MPC_VST to a checkout of https://github.com/open-mpc/mpc-vst-plugins" >&2
  exit 2
fi
MPC_VST="$(cd "$MPC_VST" && pwd)"
SO="$HERE/build/mpc_xseq.so"
SKIN="$HERE/build/skin/OSC - VST - MPC X-SEQ"
ENTRY="$HERE/build/pluginlist-entry.xml"
test -s "$SO" || { echo "Missing ARMv7 plugin: $SO (run build.sh first)" >&2; exit 2; }
test -f "$SKIN/Plugin Skins/TUI.json" || { echo "Missing generated MPC skin: $SKIN" >&2; exit 2; }
test -f "$ENTRY" || { echo "Missing plugin-list entry: $ENTRY" >&2; exit 2; }

python3 "$MPC_VST/tools/release.py" \
  --so "$SO" \
  --skin "$SKIN" \
  --entry "$ENTRY" \
  --version "$VERSION" \
  --min-os 3.10.1 \
  --requires "Akai MPC One Gen1, MPC OS 3.10.1 or later" \
  --about "Eight-track MIDI sequencer with Turing, Euclidean and scale generation." \
  -o "$HERE/dist"
echo "[X-SEQ] Release package created in: $HERE/dist/"
