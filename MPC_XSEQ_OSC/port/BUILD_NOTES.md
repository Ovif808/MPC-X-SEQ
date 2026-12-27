# MPC X-SEQ port adapter — experimental

This directory contains the first Open MPC wrapper port definition and the `mpc_engine_t` adapter.

- `vst.json` enables `HAS_SONG_POS` and links ALSA.
- `params.json` exposes selected-track controls and a 64-step on/off grid.
- `../src/mpc_plugin.cpp` creates an ALSA sequencer client/port and schedules events against host PPQ.
- `../third_party/open_mpc_wrapper/engine.h` is copied from Open MPC's wrapper ABI.

**Not yet device-ready.** This adapter has not been built with the ARM toolchain, and it has not been tested on an MPC One. The current sender uses a worker thread with monotonic deadlines; MIDI jitter/latency and MPC host callback timing must be measured on hardware. The engine state is serialized through the wrapper's special `state` chunk key (not exposed as a user control). The selected-track step grid uses the wrapper's `mpc_engine_changed` callback to refresh its 64 tiles when the track changes. Loop-boundary handling and real device validation remain pending; pattern banks are included in the serialized state and the first multi-page OSC layout is included. Do not install this as a release plugin yet.

Build and package using the included helpers after cloning Open MPC:
```bash
git clone https://github.com/open-mpc/mpc-vst-plugins
export MPC_VST="$PWD/mpc-vst-plugins"
./port/build.sh
./port/package.sh
```

## ARMv7 build helper

On a Linux/Windows WSL2 machine with Docker Desktop and ARM binfmt/QEMU enabled:

```bash
git clone https://github.com/open-mpc/mpc-vst-plugins
export MPC_VST="$PWD/mpc-vst-plugins"
./port/build.sh
```

The helper creates a dedicated ARMv7 build image with `libasound2-dev`, then calls the upstream Open MPC builder with that image. Output should appear in `port/build/` (including `mpc_xseq.so` and the generated OSC skin). This is a build recipe, not evidence that an ARM binary has already been produced or tested.

## Manual installation after package creation

Extract the generated `MPC-X-SEQ-0.1.0-mpc-armv7.zip` and copy the folder `portable/OSC - VST - MPC X-SEQ` into the root-level `VST2 Plugins` folder on the MPC's internal drive, SD card or USB drive. Enable External Plugin Support in Preferences and restart MPC. Then enable the `X-SEQ MIDI` ALSA input in MIDI preferences and route a destination MIDI track to the desired DIN or USB output.

## OSC logo asset

The supplied circular OSC emblem is included at `port/images/osc_logo.png` and placed in the header area of all five skin tabs. `vst.json` enables the Open MPC HTML art renderer (`"art": "html"`), which is required for placed image assets. The asset remains inside the port folder so the Open MPC Docker builder can package it with the skin.

## Build script safety and versioning

`build.sh` now creates a temporary copy of Open MPC's `build_port.sh` with only the ARM compiler image substituted, then removes that temporary file on exit. It leaves the user's upstream checkout unchanged. The VST version field and release ZIP version are aligned at 1.0.0.

`package.sh` checks that the ARM `.so`, generated skin and plugin-list entry exist before invoking `tools/release.py`. The Open MPC release package's installer targets the MPC `Synths` directory; follow the generated `INSTALL.md` rather than copying the source ZIP into `VST2 Plugins`.

## GitHub Actions build route (preferred)

The repository-root `.github/workflows/build.yml` calls the current Open MPC reusable `vst-release.yml` workflow with `vst_dir: port`, `build: port/build.sh`, the Open MPC host test and `dry_run: true`. It is intentionally a dry run: it builds, tests, previews and exposes artifacts without publishing a release. The workflow must be run from a GitHub repository with Actions enabled. The connected GitHub account available in this session currently exposes no writable user repositories, so the workflow cannot be triggered from here.
