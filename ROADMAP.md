# Roadmap to the MPC One plugin

## Completed in this source milestone
- [x] Standalone C++ sequence core.
- [x] Eight independent track data models, up to 64 steps.
- [x] Per-track sequence length and independent Turing length.
- [x] Probability, velocity/accent, gate, ratchet and microtiming event generation.
- [x] Swing calculation.
- [x] Turing freeze and pattern lock data capture.
- [x] Forward, reverse, pendulum and random direction modes.
- [x] Scale quantizer and 15 scale sets.
- [x] Euclidean pattern generation.
- [x] A/B/C/D pattern snapshots and configurable bar-based pattern chain.
- [x] Deterministic host-side tests, adapter state round-trip and selected-track UI refresh callback.

## Required before a usable MPC release
- [x] First VST2 host adapter source using Open MPC `mpc_engine_t` / `HAS_SONG_POS`.
- [x] ALSA sequencer client/port source and worker-thread MIDI sender prototype.
- [ ] VST2 host adapter compiled and tested against the Open MPC / Akai plugin ABI.
- [x] ALSA sequencer output port source, bounded SPSC queue and dedicated sender thread (real ALSA/hardware verification pending).
- [x] Initial absolute-PPQ scheduler, start/stop and large-position re-anchor.
- [ ] Full loop-boundary, locate, tempo-jump and MIDI jitter validation on the MPC.
- [x] First multi-page MPC touchscreen layout (`vst.json`, `layout.conf`, OSC text lockup; visual preview/device validation pending).
- [x] Save/restore engine state through the wrapper's `state` chunk key (local round-trip test passes; real host test pending).
- [ ] ARMv7 / glibc-compatible build for MPC One Gen1 (Docker/QEMU toolchain unavailable in this environment).
- [ ] Device test on MPC OS 3.10.1 with MIDI DIN and USB routing.
- [ ] Verify no stuck notes on stop, mute, pattern changes, project load or plugin unload on real hardware.
- [ ] CPU and long-run timing tests on physical MPC One.

## Critical correctness note
This milestone is an engine prototype, not a finished sequencer. The host scheduler must call the engine at absolute song-step positions; it must not use a self-counted MIDI clock as the master. ALSA output must not block the audio callback. A production build needs a bounded queue and a dedicated sender thread or another verified non-blocking design.
