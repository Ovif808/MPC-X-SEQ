# MPC X-SEQ — OSC / Oscillating Sequence Collective

Experimental native VST2 MIDI sequencer project for Akai MPC One Gen1 / MPC OS 3.10.1.

**Current state: the C++ engine and Open MPC adapter source exist and pass local logic/state tests. There is no ARM `.so` or installable release ZIP yet.**

## Included
- 8 independent tracks, each with a 64-step grid and variable length.
- Step editing: note, velocity, probability, ratchet, gate, microtiming and accent.
- Turing Machine: independent length, mutation, density, freeze, lock and four directions.
- Scale quantizer: 15 scales, C–B root, octave range, transpose and quantize amount.
- Euclidean generation.
- A/B/C/D pattern snapshots, bar-based pattern chain and held fill.
- MPC wrapper adapter using `mpc_engine_t` / `HAS_SONG_POS`.
- ALSA sequencer output client with a dedicated sender thread and bounded event queue.
- Multi-page OSC skin definition with the supplied circular OSC logo on every page, plus project-state serialization.

## MIDI route
`MPC X-SEQ ALSA port -> MPC MIDI track input -> track output DIN/USB -> external synthesizer`

MPC's normal VST2 MIDI output is not the path used by this generator. X-SEQ creates an ALSA sequencer port for MPC to receive as a MIDI input.

## Build for MPC One Gen1

The preferred route is GitHub Actions, so the ARMv7 build runs on Open MPC's supported build environment rather than this chat's x86 container. The workflow `.github/workflows/build.yml` calls Open MPC's reusable `vst-release.yml`, builds the plugin, runs its host test, previews the skin and uploads dry-run artifacts. It does not publish a release.

After importing this project into a GitHub repository with Actions enabled, open **Actions → MPC X-SEQ ARMv7 build → Run workflow**. Choose a build label and download the resulting artifacts from the run.

For a local build, clone `https://github.com/open-mpc/mpc-vst-plugins`, set `MPC_VST` to that checkout, then run `./port/build.sh`. The upstream toolchain supplies its own ARMv7 Docker image and ALSA-compatible build environment.

**This workflow has been prepared but not executed: this ChatGPT session has no writable repository in the connected GitHub account, and no Actions runner can be started until the project exists in a GitHub repository.**

## Install after a successful ARM build
1. Run `./port/package.sh` to create the Open MPC release ZIP in `port/dist/`.
2. Transfer that release ZIP to your computer and follow the generated `INSTALL.md` and installer workflow inside it.
3. The Open MPC release installer places the portable plugin folder under the MPC `Synths` directory and registers its plugin-list entry. Do not copy this source project ZIP into `VST2 Plugins`.
4. On the MPC enable `Preferences > Enhancements > Enable Enhancements > External Plugin Support`, then restart the MPC if required.
5. Enable the `X-SEQ MIDI` ALSA port in MIDI preferences, select it as the input of a destination MIDI track, and route that track to the desired DIN or USB output.

Do not install the current source ZIP directly on the MPC. It is not an installable plugin.

## Tests and limitations
- Engine tests: compile and pass on the local x86 host.
- Adapter syntax and state round-trip: compile and pass against a local ALSA test double.
- Not yet verified: linking against real ALSA, ARMv7 compilation, Open MPC skin rendering, real MPC transport timing, MIDI port enumeration, DIN/USB routing, CPU use and long-run stability.

See `docs/ROADMAP.md`, `port/BUILD_NOTES.md` and `TEST_RESULTS.txt`.
