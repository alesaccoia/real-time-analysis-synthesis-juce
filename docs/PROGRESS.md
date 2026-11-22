# Progress

## Completed
- **Phase 0** — git, .gitignore, DEPENDENCIES.md, `build-dev/` (Xcode generator), essentia audit (`docs/essentia-audit.md`: all needed algorithms present), smoke test moved out of the processor.
- **Phase 1** — `core/` (smscore): windows, FFT (pocketfft), dftAnal/Synth, stftAnal/Synth, peakDetection/Interp, genSpecSines (C port), sineTracking, cleaningSineTracks, sineModelAnal/Synth, sineSubtraction, SPR. Parameter schema + constraint solver, IModel + StageCache, STFT/Sine/SPR models. `tools/gen_golden.py`, `smsrender` CLI. Golden tests all pass.

- **Phase 2 / MILESTONE A** — Standalone opens, bendir.wav loads automatically (embedded BinaryData), Sine/SPR/STFT render; parameter changes go through threshold + 120 ms coalescing + latest-wins/cancel (RenderScheduler), spectrogram image + playback buffers built on the worker, lock-free player with 30 ms crossfade, Sines/Residual gain + S/M, Dry/Wet, A/B, meter, status bar with per-stage ms. Display bar (background, max freq, colormap, dB min, auto dB, track colour, sweep). `--snapshot` and `--selftest` modes for unattended UI checks.

## Tests
`cd build-dev && ctest -C Debug` → standalone_smoke, standalone_selftest (async end-to-end), ui_snapshot, gen_golden, smscore_tests — all pass.

## Next step
Phase 3: Harmonic (f0Twm/TWM, harmonicDetection), Stochastic (resample + spline), SPS, HPR, HPS + golden tests + UI tabs.

## How to build
```
cmake -S RTAnalSynth -B RTAnalSynth/build-dev -G Xcode
cmake --build RTAnalSynth/build-dev --config Debug
cd RTAnalSynth/build-dev && ctest -C Debug
```
