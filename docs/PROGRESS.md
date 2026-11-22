# Progress

## Completed
- **Phase 0** — git, .gitignore, DEPENDENCIES.md, `build-dev/` (Xcode generator), essentia audit (`docs/essentia-audit.md`: all needed algorithms present), smoke test moved out of the processor.
- **Phase 1** — `core/` (smscore): windows, FFT (pocketfft), dftAnal/Synth, stftAnal/Synth, peakDetection/Interp, genSpecSines (C port), sineTracking, cleaningSineTracks, sineModelAnal/Synth, sineSubtraction, SPR. Parameter schema + constraint solver, IModel + StageCache, STFT/Sine/SPR models. `tools/gen_golden.py`, `smsrender` CLI. Golden tests all pass.

- **Phase 2 / MILESTONE A** — Standalone opens, bendir.wav loads automatically (embedded BinaryData), Sine/SPR/STFT render; parameter changes go through threshold + 120 ms coalescing + latest-wins/cancel (RenderScheduler), spectrogram image + playback buffers built on the worker, lock-free player with 30 ms crossfade, Sines/Residual gain + S/M, Dry/Wet, A/B, meter, status bar with per-stage ms. Display bar (background, max freq, colormap, dB min, auto dB, track colour, sweep). `--snapshot` and `--selftest` modes for unattended UI checks.

- **Phase 3** — Harmonic (TWM_C port, f0Twm, f0Detection, harmonicDetection, harmonicModelAnal), Stochastic (scipy resample + not-a-knot spline = splrep/splev, mel grids, analysis/synthesis), SPS, HPR, HPS. All 8 tabs active. Golden tests for every model (f0 ≥ 99 % equal, tracks identical, SNR > 60 dB, env RMS < 0.5 dB). `docs/deviations.md`.

- **Phase 4** — sweep with soft edge (restarts on newer results, on/off toggle), per-model plot range, "input - output" difference listening, RT test target (`rt_tests`: allocation guard on Player::render, click-free swaps, mix/solo/mute/A-B/dry-wet checks).

- **Phase 5** — MIDI Learn: right-click any parameter or mix fader → learn (absolute, relative 64±n, relative two's complement), forget; "MIDI" menu with the MiniLab profile (knob slots 1–8 → the 8 most important parameters of the active model, faders → Sines/Residual/Stochastic gain + Dry/Wet; CCs learned, never assumed). CCs travel from processBlock through a lock-free FIFO to the message thread and go through the same scheduler path. Mappings + parameters + mix saved/restored with the plugin state. Unit tests (`[midi]`) + self-test steps.

- **Phase 6** — `bench` tool, `docs/PERFORMANCE.md` (before/after). SPR 5 s cold render 152 → 30 ms; all models < 35 ms cold. Micro-optimisations + chunked parallelism (deterministic).

- **Phase 7** — Essentia backend (`backends/essentia`, CMake option `RTAS_WITH_ESSENTIA`, default ON): Sine/SPR/SPS via Essentia's SprModelAnal/Synth and SpsModelAnal/Synth, selectable in the UI (shares parameter values with smsPort). `essentia_tests`: Essentia sines correlate 0.997 with ours at lag 0. Harmonic via PitchYinFFT deferred (DECISIONS). Docs: learning-guide.md, ARCHITECTURE.md, README.md.

## Tests
`cd build-dev && ctest -C Debug` → standalone_smoke, standalone_selftest (async end-to-end), ui_snapshot, gen_golden, smscore_tests, rt_tests, essentia_tests — all pass.

## Next step
All phases done. Open items: see MORNING_REPORT.md ("needs your eye") — auval in a DAW, Essentia Harmonic (PitchYinFFT), DFT slice view (optional), Advanced panel (H exposed).

## How to build
```
cmake -S RTAnalSynth -B RTAnalSynth/build-dev -G Xcode
cmake --build RTAnalSynth/build-dev --config Debug
cd RTAnalSynth/build-dev && ctest -C Debug
```
