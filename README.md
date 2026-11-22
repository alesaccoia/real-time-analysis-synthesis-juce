# RTAnalSynth — SMS Spectral Lab

A JUCE Standalone/VST3/AU app that reproduces the analysis/synthesis part of the
[sms-tools](https://github.com/MTG/sms-tools) models GUI (STFT, Sine, Harmonic, Stochastic, SPR, SPS,
HPR, HPS) with the same parameters and defaults, re-rendering the whole sound on every parameter
change while it plays in a loop. The DSP is a function-by-function C++ port of sms-tools 1.2,
checked against the Python reference with golden tests. Essentia's SMS algorithms are available
as a second backend for comparison.

- Specification: `SPEC.md` · Architecture: `docs/ARCHITECTURE.md` · Port notes: `docs/learning-guide.md`
- Deviations from sms-tools: `docs/deviations.md` · Decisions: `docs/DECISIONS.md` · Performance: `docs/PERFORMANCE.md`

## Build

```
cmake -S . -B build-dev -G Xcode
cmake --build build-dev --config Debug
cd build-dev && ctest -C Debug
open build-dev/RTAnalSynth_artefacts/Debug/Standalone/RTAnalSynth.app
```
Requirements: JUCE in `libs/JUCE`, Essentia static build in `libs/essentia/install` (optional:
`-DRTAS_WITH_ESSENTIA=OFF`), Eigen via pkg-config, a Python venv with `sms-tools==1.2` for the
golden tests (auto-detected at `../sms-tools-materials/.venv`, or `-DSMS_PYTHON=...`).

## License

AGPLv3 (JUCE and Essentia are AGPLv3; sms-tools is AGPLv3). Sounds in `resources/sounds` are CC BY 4.0
(freesound.org, xserra pack 13038).
