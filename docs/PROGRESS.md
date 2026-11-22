# Progress

## Completed
- **Phase 0** — git, .gitignore, DEPENDENCIES.md, `build-dev/` (Xcode generator), essentia audit (`docs/essentia-audit.md`: all needed algorithms present), smoke test moved out of the processor.
- **Phase 1** — `core/` (smscore): windows, FFT (pocketfft), dftAnal/Synth, stftAnal/Synth, peakDetection/Interp, genSpecSines (C port), sineTracking, cleaningSineTracks, sineModelAnal/Synth, sineSubtraction, SPR. Parameter schema + constraint solver, IModel + StageCache, STFT/Sine/SPR models. `tools/gen_golden.py`, `smsrender` CLI. Golden tests all pass.

## Tests
`cd build-dev && ctest -C Debug` → gen_golden + smscore_tests (19 cases, 156 assertions) — all pass.

## Next step
Phase 2 (Milestone A): RenderScheduler, plugin processor (file load, loop playback, crossfade), editor UI.

## How to build
```
cmake -S RTAnalSynth -B RTAnalSynth/build-dev -G Xcode
cmake --build RTAnalSynth/build-dev --config Debug
cd RTAnalSynth/build-dev && ctest -C Debug
```
