# Architecture

See `SPEC.md` section 6 for the target; this file records what exists.

```
core/                       smscore — pure C++17, no JUCE (unit/golden tested)
  dsp/                      Matrix, Fft (pocketfft), Windows, Resample (+ not-a-knot spline), Parallel
  sms/                      1:1 port of sms-tools: Dft, UtilFunctions, SineModel, SprModel,
                            HarmonicModel, StochasticModel (+ BhLobeTable from utilFunctions.c)
  params/                   ParamSpec / ParameterSchema / ConstraintSolver (12 rules), MidiMap
  models/                   IModel, StageCache, RenderResult; STFT, Stochastic, Sinusoidal
                            (Sine/Harmonic/SPR/SPS/HPR/HPS) models; createModel()
  third_party/pocketfft     BSD-3
backends/essentia/          optional Essentia IModels (Sine/SPR/SPS), CMake option RTAS_WITH_ESSENTIA
Source/                     JUCE plugin
  PluginProcessor           state, file loading, params → RenderScheduler, MIDI FIFO, Player
  RenderScheduler           worker thread, 120 ms coalescing, latest-wins + cancel, model factory
  Player                    lock-free loop player, 30 ms equal-power crossfade, mix
  AudioLoader               JUCE formats → mono doubles (stereo downmix, 30 s cap), embedded examples
  PluginEditor              layout, tabs, file/drop, display bar, MIDI menus, --snapshot/--selftest
  ui/                       SpectrogramImage (worker-built image), SpectrogramView (+sweep),
                            WaveformLane, ParamPanel (schema-generated), MixPanel, Colormaps
tools/                      gen_golden.py, smsrender, bench, essentia_audit, run_standalone_test.sh
tests/                      Catch2 unit + golden (smscore_tests), essentia_tests, rt/rt_tests
resources/sounds/           default sounds (CC BY 4.0), embedded as BinaryData
```

## Data flow

file → mono double vector (`ModelInput`, with a `fileId`) → `IModel::render(input, params, cache, cancel)`
→ immutable `RenderResult` (tracks, spectrograms, component buffers, stats)
→ on the worker: composite image (`buildSpectrogramImage`) + device-rate `PlaybackData`
→ message thread: `Player::publish` (atomic hand-over) + editor image swap with sweep.

## Threads

1. **Audio thread** — `Player::render`: takes a new `PlaybackData*` with an atomic exchange,
   crossfades 30 ms from the old one at the same position, applies gains/solo/mute/dry-wet/A-B,
   retires old buffers through a lock-free FIFO. No allocation (verified by `rt_tests` with a
   counting `operator new`), no locks, no I/O. MIDI CCs are pushed into a lock-free FIFO.
2. **Message thread** — parameter changes → `ConstraintSolver` → threshold check → coalescing
   window (120 ms) → `RenderScheduler::submit`. 60 Hz editor timer: cursor, sweep, meter.
   Processor timer: drains the MIDI FIFO, frees retired buffers, rebuilds buffers on device-rate change.
3. **Render worker** — one thread; at most one running and one pending job; a new job cancels the
   running one (`CancelToken`, checked per frame chunk and at stage boundaries). Inside a stage,
   frame chunks run in parallel (`core/dsp/Parallel.h`).

## Stage cache keys

`spectra(file, window, M, N, loop kind) → peaks(t) → tracks(maxnSines, freqDev*) | f0(minf0, maxf0, f0et)
→ tracks(nH, harmDevSlope) → cleaned(minSineDur) → synthesis, residual → stochastic(stocf)`.
STFT: `stftAnal(file, window, M, N, H)`. Stochastic: `(file, N, H) → (stocf, melScale) → (normalization)`.
