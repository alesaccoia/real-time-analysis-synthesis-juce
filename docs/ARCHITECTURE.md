# Architecture (draft)

See `SPEC.md` section 6 for the target. This file records what actually exists.

```
core/                 smscore static library, pure C++17, no JUCE
  dsp/                Matrix, Fft (pocketfft), Windows (scipy get_window / symmetric windows)
  sms/                1:1 port of sms-tools functions (Dft, UtilFunctions, SineModel, SprModel, ...)
  models/             IModel + model implementations + StageCache (Phase 2)
  params/             ParamSpec / ParameterSchema / ConstraintSolver (Phase 2)
  third_party/        pocketfft
tests/                Catch2 v3 unit + golden tests (golden data from tools/gen_golden.py)
tools/                gen_golden.py, essentia_audit.cpp, smsrender (CLI)
Source/               JUCE plugin (processor, editor, UI)
resources/sounds/     default sounds (CC BY 4.0)
```

## Data flow

file → mono float → `IModel::render(input, params, cache, cancel)` → `RenderResult`
(tracks, background spectrogram, component buffers) → shared_ptr swap to the audio
thread (crossfade) and to the UI (image swap + sweep).

## Threads

1. Audio thread: plays the active result, lock-free (atomic shared pointer exchange through a
   pre-allocated slot; old results released on the message thread).
2. Message thread: parameter changes → RenderScheduler (threshold + 120 ms window).
3. Render worker: one background thread, latest-wins with cancellation.
