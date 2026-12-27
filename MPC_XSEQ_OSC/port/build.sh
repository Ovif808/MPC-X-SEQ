#!/usr/bin/env bash
# MPC X-SEQ OSC - ARMv7 build script
set -euo pipefail

: "${MPC_VST:?Open MPC workflow must set MPC_VST}"

SCRIPT_DIR="$(cd -- "$(dirname -- "${BASH_SOURCE[0]}")" && pwd)"
VST_JSON="$SCRIPT_DIR/vst.json"
BUILD_DIR="$SCRIPT_DIR/build"

test -f "$VST_JSON"
test -x "$MPC_VST/tools/build_port.sh"

# Prepare ARM compiler image with ALSA development headers.
DOCKERFILE="$(mktemp)"
trap 'rm -f "$DOCKERFILE"' EXIT

cat > "$DOCKERFILE" <<'EOF'
FROM arm32v7/gcc:11-bullseye

# Use Debian's official historical archive for Bullseye.
RUN set -eux; \
    printf '%s\n' \
      'deb http://archive.debian.org/debian-security bullseye-security main' \
      > /etc/apt/sources.list; \
    rm -rf /etc/apt/sources.list.d/*; \
    apt-get clean; \
    apt-get -o Acquire::Check-Valid-Until=false update; \
    apt-get install -y --no-install-recommends libasound2-dev; \
    rm -rf /var/lib/apt/lists/*
EOF

docker build \
    --platform linux/arm/v7 \
    -t arm32v7/gcc:11-bullseye \
    -f "$DOCKERFILE" .

# Generate and compile the MPC VST2 plugin.
"$MPC_VST/tools/build_port.sh" "$VST_JSON" armv7

# Verify generated files.
test -s "$BUILD_DIR/mpc_xseq.so"
test -f "$BUILD_DIR/pluginlist-entry.xml"
test -f "$BUILD_DIR/skin/OSC - VST - MPC X-SEQ/Plugin Skins/TUI.json"

echo "[X-SEQ] ARMv7 plugin and OSC skin generated successfully."