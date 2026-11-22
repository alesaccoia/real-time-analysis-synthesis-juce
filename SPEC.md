# SMS Spectral Lab — JUCE Plugin Specification

> This file is the single source of truth for the Claude Code session.
> The session is opened in the **`DSPforSMC/`** (parent) folder; the project code lives in `RTAnalSynth/`. This file is at `RTAnalSynth/SPEC.md`.
> Each phase reads it, implements it, verifies it and commits.
> **Paths:** everything in this document is relative to `DSPforSMC/`, unless noted otherwise (e.g. `RTAnalSynth/build-dev/`). Git, CMake and build commands run inside `RTAnalSynth/`.
> Code and comments are in English (public GitHub repo). Reports to the user are in Turkish.

---

## 0. Goal in one paragraph

Build the **spectrogram + analysis/synthesis part of the sms-tools Models GUI** (sms-tools 1.2 + sms-tools-materials `interface-models/`) as a JUCE plugin/Standalone app. The user loads a sound file (offline input, typically < 5 s). The selected model (STFT, Sine, Harmonic, Stochastic, SPR, SPS, HPR, HPS) analyses and resynthesises it with the **same parameters, labels and defaults** as sms-tools. Every parameter change re-renders the whole file (throttled). The spectrogram and track view update in a **single step** (no progressive drawing). The output audio **plays continuously in a loop** following a time cursor, and the user hears the new result while tweaking parameters (knobs/MIDI). The target is **sinusoidal-type models**. Transformations (time/pitch scaling, morph) are **out of scope**.

---

## 1. Scope

**In scope**
- Models: `STFT` (identity/reference layer), `Sine`, `Harmonic`, `Stochastic`, `SPR`, `SPS`, `HPR`, `HPS`.
- Offline input: Browse + drag & drop. WAV/AIFF/FLAC (via JUCE AudioFormatManager). Stereo is downmixed to mono (sms-tools requires mono; note this in the UI).
- Full re-render on parameter change: throttle + threshold + latest-wins + cancellation + stage cache.
- Loop playback, time cursor, "update sweep" animation (section 8).
- Mix: component gains/solo, dry/wet, A/B (bypass) toggle.
- Standalone + VST3 + AU. Standalone is the main target.
- MIDI Learn (Arturia MiniLab 3 and any CC controller).
- Golden tests against the Python sms-tools reference.

**Out of scope (for now; keep the architecture open to them)**
- Transformations GUI (sineTransformations, hpsMorph, ...).
- Live input stream analysis (processing the host audio input).
- DFT tab as a separate model: later it becomes a "slice view" in the spectrogram (Phase 7, optional).

---

## 2. Project location and reference sources

**Folder layout (on the user's machine; verified):**
```
/Users/furkan.ersoz/Educations/DSPforSMC/
├── RTAnalSynth/                 ← PROJECT (code, git, CMake here; SPEC.md here)
│   ├── CMakeLists.txt           ← existing: juce_add_plugin(RTAnalSynth, FORMATS AU VST3 Standalone), C++17
│   ├── Source/                  ← existing JUCE template (PluginProcessor/Editor, Essentia smoke test)
│   ├── libs/JUCE/               ← JUCE (git clone, add_subdirectory)
│   ├── libs/essentia/install/   ← Essentia static lib + headers ("lightweight build"), Eigen via pkg-config, Accelerate
│   └── build/                   ← the user's existing Xcode build (CMake Xcode generator). DO NOT TOUCH.
├── sms-tools-materials/         ← GUI code (interface-models/), sounds/ and .venv (sms-tools installed)
└── my-notes/                    ← the user's notes; do not touch
```

Python reference (for golden tests only; never in the plugin):
- First check `sms-tools-materials/.venv/bin/python -c "import smstools, importlib.metadata as m; print(m.version('sms-tools'))"`. If it is 1.2, use this venv.
- Otherwise: `python3 -m venv RTAnalSynth/tools/.venv && RTAnalSynth/tools/.venv/bin/pip install "sms-tools==1.2" numpy scipy`.
- Sounds: `sms-tools-materials/sounds/`. GUI reference: `sms-tools-materials/interface-models/`.
- **Using sms-tools-materials:** read freely. When needed, **copying** from it into the project is allowed: e.g. the 8 default sounds into `RTAnalSynth/resources/sounds/` (needed for the plugin's "Load example" and the golden tests; check licence/size, under 10 MB in total), or a helper Python function into `RTAnalSynth/tools/` with a source note. Never modify the original folder.
- Python source to port: the `smstools/` package in the venv's site-packages (or `git clone --depth 1 https://github.com/MTG/sms-tools.git third_party/sms-tools`, gitignored).
Files to port (function by function; every C++ function's comment cites its Python counterpart):
- `smstools/models/utilFunctions.py`: `peakDetection`, `peakInterp`, `genBhLobe`, `genSpecSines`, `f0Twm`, `TWM_p` (+ the C version `utilFunctions_C/utilFunctions.c`), `sineSubtraction`, `stochasticResidualAnal`, `cleaningTrack`
- `smstools/models/dftModel.py`, `stft.py`, `sineModel.py` (`sineTracking`, `cleaningSineTracks`, `sineModelAnal/Synth`), `harmonicModel.py` (`f0Detection`, `harmonicDetection`, `harmonicModelAnal`), `stochasticModel.py`, `sprModel.py`, `spsModel.py`, `hprModel.py`, `hpsModel.py`
- GUI behaviour: `sms-tools-materials/interface-models/*_GUI_frame.py` and `*_function.py`

**Details that are easy to get wrong for a 1:1 port (verified):**
- The analysis window comes from `scipy.signal.get_window(window, M)` → **periodic** (`fftbins=True`). But direct calls such as `blackmanharris(N)`, `triang(2H)` and `hann(N)` are **symmetric**.
- The window is normalised as `w / sum(w)`. dftAnal uses zero-phase buffering (`hM1=(M+1)//2`, `hM2=M//2`).
- The stochastic model uses `scipy.signal.resample` (FFT-based) and `splrep/splev` (s=0 cubic interpolating spline = not-a-knot). Both must be ported faithfully.
- The models use **analysis phases** in synthesis (`tphase` is passed). Phase propagation is not used.
- `sineModelAnal` loops with `pin < pend`, `harmonicModelAnal` with `pin <= pend`. Their frame counts can differ by 1 (when the length is an exact multiple of H). Preserve each function's frame count, and align safely (pad/truncate) when combining.
- In SPS/HPS, `stochasticModelAnal/Synth` is called **without fs** → mel mapping uses 44100. **Decision:** the plugin passes the real fs (an intentional deviation; documented in `docs/deviations.md`). Golden tests run at 44.1 kHz, so the difference does not show there.
- Stochastic synthesis uses random phase → the plugin uses a **fixed seed** (deterministic). Golden comparison for this component is spectral-envelope based, not sample based.

---

## 3. Essentia decision (verified)

Essentia (`src/algorithms/synthesis/`) has: `SineModelAnal/Synth`, `SprModelAnal/Synth`, `SpsModelAnal/Synth`, `HarmonicModelAnal`, `HprModelAnal`, `HpsModelAnal`, `SineSubtraction`, `StochasticModelAnal/Synth`, plus `SpectralPeaks`, `HarmonicPeaks`, `PitchYinFFT`. **But it is not a 1:1 match of sms-tools:**
- Harmonic models take **external pitch** as input. There is no TWM f0 detection.
- In `SineModelAnal` the `minSineDur` parameter is commented out → no track cleaning.
- There are no `HprModelSynth` / `HpsModelSynth` algorithms.

**Therefore:**
1. **The reference engine is our own C++ port** (the `core/` library). The plugin uses it by default.
2. Essentia runs as a **second backend** behind the same `IModel` interface: `backend = smsPort | essentia`. Only for Sine/SPR/SPS (and Harmonic with PitchYinFFT, marked "experimental"). A UI toggle switches between them, which also gives the user an instructive comparison.
3. Essentia is already statically built and linked in `libs/essentia/install` (the CMake `essentia` IMPORTED target). This is a "lightweight build", so some algorithms may be missing. In Phase 0, write the output of `essentia::standard::AlgorithmFactory::keys()` to `docs/essentia-audit.md` with a small CLI target, and check which algorithms in the list above actually exist. Do not rebuild Essentia. Remove the existing smoke test from the `PluginProcessor` constructor (it must not create algorithms during plugin load) and move it into this CLI. If something is missing or does not link, defer the backend and do not block the project.
4. Licence: Essentia AGPLv3, JUCE (open source) AGPLv3 → the repo is **AGPLv3**.

---

## 4. Models, parameters, defaults (exactly as the sms-tools GUI)

Label texts are the same as in the sms-tools GUI. Default sounds come from `sms-tools-materials/sounds/` (offered as "Load example" when switching models).

| Model | Default sound | Window | M | N | Other parameters |
|---|---|---|---|---|---|
| STFT | piano.wav | hamming | 1024 | 1024 | H=512 |
| Sine | bendir.wav | hamming | 2001 | 2048 | t=-80, minSineDur=0.02, maxnSines=150, freqDevOffset=10, freqDevSlope=0.001 |
| Harmonic | vignesh.wav | blackman | 1201 | 2048 | t=-90, minSineDur=0.1, nH=100, minf0=130, maxf0=300, f0et=7, harmDevSlope=0.01 |
| Stochastic | ocean.wav | — | — | 512 | H=256, stocf=0.1, melScale=1, normalization=1 |
| SPR | bendir.wav | hamming | 2001 | 2048 | same as Sine |
| SPS | bendir.wav | hamming | 2001 | 2048 | same as Sine + stocf=0.2 |
| HPR | sax-phrase-short.wav | blackman | 601 | 1024 | t=-100, minSineDur=0.1, nH=100, minf0=350, maxf0=700, f0et=5, harmDevSlope=0.01 |
| HPS | sax-phrase-short.wav | blackman | 601 | 1024 | same as HPR + stocf=0.2 |

Window options: `rectangular, hann, hamming, blackman, blackmanharris`.

**Fixed internal values (as in sms-tools; not shown in the UI, but defined as constants):**
- Sine/Harmonic/SPR/SPS/HPR/HPS: `H = 128`, synthesis `Ns = 512` (Ns = 4H).
- Stochastic part of SPS/HPS: `N_stoc = 2H = 256`.
- Residual subtraction: Blackman-Harris window of size Ns. Synthesis window: `triang(2H) / bh`.
- (Later) "Advanced" panel: H exposed with Ns = 4H tied to it. Default stays off.

**Component outputs (separate buffers):**
- Sine/Harmonic: `sines`
- SPR/HPR: `sines`, `residual`
- SPS/HPS: `sines`, `stochastic`
- Stochastic: `stochastic`
- STFT: `output`

Every model also produces `output = sum of components`.

---

## 5. Parameter constraints → dynamic ranges (no invalid value can ever form)

Every parameter is a `ParamSpec`: `{id, label, unit, type(int/float/choice/bool), default, step/quantizer, hardMin/hardMax, dynamicRange(fn of other params + fs + file length), tier}`. A knob or MIDI CC **snaps** to the dynamic range. Text entry is clamped the same way.

| # | Rule | Effect |
|---|---|---|
| 1 | N is a power of 2 (512…16384) | N moves in power-of-2 steps |
| 2 | M ≤ N | M_max = N (or N_min follows M upward; choose "N follows M") |
| 3 | M is odd | M steps by 2 |
| 4 | M ≥ Bs·fs/minf0 (Bs: rect 2, hann 4, hamming 4, blackman 6, blackmanharris 8) | **soft limit**: if violated, show a warning (yellow) but allow it |
| 5 | 0 < H; H ≤ M/(Bs/2) (overlap) | STFT/Stochastic only. Violation = soft warning |
| 6 | 0 ≤ minf0 < maxf0 | the two clamp each other |
| 7 | maxf0 < fs/2 | depends on fs |
| 8 | nH ≤ floor((fs/2)/minf0) | soft limit |
| 9 | stocf ≤ 1 and (N_stoc/2+1)·stocf ≥ 3 → SPS/HPS: stocf ≥ 0.0233; Stochastic tab: stocf ≥ 3/(N/2+1) | stocf_min is computed dynamically |
| 10 | minSineDur ≥ 0 | |
| 11 | M ≤ file length | depends on the file |
| 12 | Display maxFreq ≤ fs/2 | (sms-tools crashes when fs < 2×maxplotfreq; we do not repeat that bug) |

Evaluation order: `fs → (window, minf0) → M → N → H → stocf → f0 bounds`.
`int`-type parameters (M, N, H, t, maxnSines, freqDevOffset, nH, minf0, maxf0, f0et) are integers, as in sms-tools.

**Tier (what a change triggers):**
- `display`: dB range, colormap, maxFreq, view mode → redraw only.
- `mix`: component gains, solo, dry/wet, A/B → audio thread only (instant).
- `analysis`: everything else → render (section 7).

---

## 6. Architecture

**Fit with the existing project:** extend the existing `RTAnalSynth/CMakeLists.txt`; do not start a new project. Keep the `RTAnalSynth` target name, codes (`Dsms`/`Rtas`) and formats. Add these targets:
- `smscore` (STATIC, no JUCE; C++17 as in the project)
- `smscore_tests` (Catch2 v3 via FetchContent) and `smsrender` (CLI)
- `essentia_audit` (CLI, links `essentia`)

Plugin settings (`juce_add_plugin`):
- `IS_SYNTH TRUE`, `NEEDS_MIDI_INPUT TRUE`, `EDITOR_WANTS_KEYBOARD_FOCUS TRUE`
- `MICROPHONE_PERMISSION_ENABLED FALSE`

Buses: **output only (stereo), no input bus**. Reason: the app plays a file. An input bus means a microphone permission prompt and a "feedback" warning in Standalone. The mono model output goes to both channels.

**Standalone is the first-class target:**
- Everything (file drop, playback, MIDI device selection from the JUCE standalone "Options → Audio/MIDI Settings" window) must work in Standalone first.
- The window is resizable, with a minimum of 1100×700.
- VST3/AU must build and open in a DAW. Validate AU with `auval -v aumu Rtas Dsms`.

```
/core            # pure C++17, no JUCE dependency; testable
  dsp/           # fft wrapper, windows (periodic/symmetric), resample, spline
  sms/           # 1:1 port of sms-tools functions (dft, stft, sine, harmonic, stochastic, spr, sps, hpr, hps)
  models/        # IModel interface + implementations + ModelRegistry
  params/        # ParamSpec, ParameterSchema, ConstraintSolver
  render/        # RenderJob, StageCache, RenderResult
/backends/essentia   # optional IModel implementations (behind a CMake option)
/Source          # (existing) JUCE: PluginProcessor, Editor, Transport, Mixer, MidiLearn
/Source/ui       # SpectrogramView, WaveformLane, ParamPanel (generated from schema), ModelTabs
/tools           # smsrender CLI, golden generation script (python), benchmark
/tests           # Catch2/GoogleTest: unit + golden
/docs            # ARCHITECTURE.md, learning-guide.md, deviations.md
```

`IModel`:
```cpp
struct ModelInput  { const float* x; int numSamples; double fs; };
struct ModelParams { /* snapshot of key/value pairs */ };
struct RenderResult {                    // immutable; shared via std::shared_ptr<const RenderResult>
  double fs; int H;
  std::vector<std::vector<float>> trackFreq, trackMag;   // frames x tracks (0 = empty)
  SpectrogramData background;            // what is drawn: input / residual / stochastic env
  std::map<Component, std::vector<float>> components;    // sines, residual, stochastic, output
  RenderStats stats;                     // ms per stage, frame count
};
class IModel {
  virtual const ParameterSchema& schema() const = 0;
  virtual RenderResult render(const ModelInput&, const ModelParams&, StageCache&, CancelToken&) = 0;
};
```

**Threads (if the user provides their own thread flow, this section is updated with it):**
1. **Audio thread**: plays the active `RenderResult` from the loop position, applies the mix. Lock-free, no allocation, no I/O. Reads the result via an atomic pointer swap. Keeps the old result alive until it is released safely: a "release" queue frees it on the message thread.
2. **Message/UI thread**: parameter changes → `RenderScheduler`. Draws the ready result at 60 fps (cursor + sweep).
3. **Render worker** (1 coordinator + optional `juce::ThreadPool`): runs the job and builds the spectrogram `juce::Image` on the worker too (SoftwareImageType). The UI only swaps the image.

---

## 7. Render scheduling (threshold + time window + latest-wins)

- **Threshold:** an `analysis`-tier change creates a render request only if the parameter has moved at least `commitThreshold` from the last committed value. Default: 1 quantum step for integer/choice/power-of-2 values, and max(1 step, 1% of range) for float values.
- **Time window (coalescing):** the first qualifying change opens a `coalesceWindowMs = 120` window. Changes inside the window overwrite each other. When the window closes, only the **latest snapshot** is committed (one update).
- **Latest-wins + cancellation:** at most 1 running and 1 pending job. A new commit cancels the running job via `CancelToken`. The token is checked once per frame and at stage boundaries.
- **Stage cache:** every stage is keyed by a hash of only the parameters it depends on:
  `spectra(window,M,N,H,file) → peaks(t) → tracks(maxnSines, freqDev*, f0 params, nH, harmDev) → cleaned(minSineDur) → residual/stochastic(stocf) → synth`.
  For example, when `t` changes, the FFTs are not recomputed.
- **Performance target:** 5 s @ 44.1 kHz, SPR at defaults, Apple Silicon: full render < 100 ms. Show the stats in the UI status bar (ms per stage).
- Parallelism: only in Phase 6, after measurement. DFT/peak and synthesis stages use per-frame-chunk `parallel_for`. Tracking stays sequential.

---

## 8. Playback, time cursor and "update sweep"

**Audio:**
- The file loops continuously (Play/Stop, Loop always on). The cursor advances in real time. The sample rate is converted: render at file fs, resample in playback to device fs (e.g. `juce::LagrangeInterpolator`, or resample the buffer when the result is committed).
- When a new result arrives, audio **does not jump**. It continues from the same position, with a ~30 ms equal-power crossfade from the old buffers to the new ones.

**Visual (the "update sweep"; the user's request is interpreted like this):**
- When a new result is committed, a second, distinctly coloured **sweep line** starts at the current playback cursor position.
- The sweep line moves **faster than time** (default: one full loop lap in `sweepLapMs = 600`). It passes the loop end, wraps to the start and completes **one full lap**.
- The area the line passes over shows the **new** spectrogram over the old one (overlay; old and new can be faintly crossfaded at the edge). At the end of the lap, the screen is entirely the new result.
- If a newer result arrives before the lap finishes, the sweep **restarts immediately** from the current cursor position, with the newest result.
- The sweep is only an image transition. The image data is ready in one piece (double buffer). Option: `sweep = on/off` (off = instant whole-screen swap).
- The cursor is drawn over both the waveform lane and the spectrogram.

---

## 9. Mix and listening

- Component faders: `Sines`, `Residual` / `Stochastic` (whichever the model has), each with gain + Solo + Mute. These replace sms-tools' separate Play buttons.
- `Dry/Wet` (original ↔ resynthesis), equal-power.
- `A/B` button: instant toggle between the original and the resynthesis (preserves the Dry/Wet position).
- Output level meter. Optional: a `Residual = input − sines` view (difference), so you can hear "what the model misses".

---

## 10. UI

- Top: model tabs (`STFT | Sine | Harmonic | Stochastic | SPR | SPS | HPR | HPS`), file field + Browse + drop target + "Load example" + backend toggle (smsPort / Essentia).
- Left: parameter panel generated automatically from `ParameterSchema` (labels as in sms-tools, units, dynamic ranges, soft-limit warnings, double-click = default).
- Centre: `WaveformLane` (input and output, small) + `SpectrogramView` (large).
- SpectrogramView modes (as in the sms-tools plot logic, with a background choice):
  - STFT: input magnitude spectrogram | output magnitude spectrogram
  - Sine/Harmonic: tracks over the input STFT spectrogram (sms-tools shows only the tracks; ours is an improvement)
  - SPR/HPR: residual spectrogram + tracks (sms-tools default)
  - SPS/HPS: stochastic envelope + tracks (sms-tools default)
  - Stochastic: input | output spectrogram
- Fixed dB range (default -120…0 dB, adjustable). The "auto (sms-tools behaviour)" option is off by default, because a changing colour scale breaks comparison.
- Colormap viridis (the matplotlib default). Tracks black/white (selectable). maxFreq default 5 kHz, capped at fs/2.
- Bottom: Play/Stop, Mix section, status bar (render ms, frames, active tracks, warnings).
- Errors never crash the app. The model shows them as a short message in the status bar.

---

## 11. MIDI

- Every parameter can be bound via MIDI Learn: right-click → "Learn" → move a CC. Absolute and relative (endless encoder) modes; Arturia MiniLab 3 encoders may send relative values, so support both.
- Mapping and state are saved and restored with plugin state (`getStateInformation`).
- Standalone: MIDI input device selection is enabled. Default MiniLab profile: knobs 1–8 → the 8 most important analysis parameters of the active model, faders → mix. CC numbers are taken from Learn, not assumed.
- MIDI → parameter change goes through the same `RenderScheduler` (threshold/window apply).

---

## 12. Tests and validation

- `tools/gen_golden.py`: for each model, writes the outputs of the sms-tools default sound + defaults, plus 2 extra parameter sets, to `tests/golden/*.npz|.bin`: frames, tfreq/tmag/tphase, stocEnv, y components.
- C++ golden tests (tolerances):
  - `dftAnal`, `stft`: max abs error < 1e-4 (dB / rad)
  - peak/interp: frequency < 0.01 Hz, magnitude < 0.01 dB
  - tracks: identical number of active tracks per frame; frequency < 0.05 Hz
  - f0 (TWM): equal in ≥ 99% of frames (allowing for C/Python TWM differences)
  - deterministic components (sines, residual): SNR > 60 dB vs Python
  - stochastic: envelope RMS difference < 0.5 dB
- Constraint unit tests: the 12 rules, plus the sms-tools error scenarios (N=1000, M>N, stocf=0.02, maxf0 ≥ fs/2, stereo, 8 kHz file) must **never** reach the audio path in the plugin.
- RT safety: the audio thread is allocation-free (a debug-build allocation guard).
- `tools/smsrender` CLI: `smsrender --model sps --in file.wav --out dir/ --param t=-80 ...` → component wavs + csv; used for quick checks.

---

## 13. Phases — unattended overnight mode (NO STOPPING)

The user started the session and went to sleep. **Do not stop, ask questions or wait for approval.** At points of uncertainty, pick the most reasonable default, write a one-line entry in `docs/DECISIONS.md` (date, decision, alternative, reason) and continue. The order is set by **"get a working vertical slice first, then widen"**: if the session ends partway (usage limit, error), the most valuable thing should already exist.

**Phase 0 — Discovery and setup (short)**
- Initialise git in `RTAnalSynth/`. `.gitignore`: `build/`, `build-*/`, `libs/`, `tools/.venv/`, `third_party/`, `.DS_Store`. Write the JUCE and Essentia commit hashes to `docs/DEPENDENCIES.md` (do not commit the libs).
- First commit: the existing state (`phase 0: baseline`).
- Build directory: **`build-dev/`** (the user's `build/` is not touched). Use `-G Ninja` if available, otherwise Xcode. Configuration: Debug for tests, Release for performance measurement.
- Python reference environment (section 2), `essentia_audit` CLI, `docs/ARCHITECTURE.md` draft.

**Phase 1 — Core: STFT + Sine + SPR (golden)**
- `core/dsp` (fft, windows, resample, spline), `core/sms` dft/stft/sine/spr. `tools/gen_golden.py`, `smsrender`, golden tests.

**Phase 2 — Vertical slice: running Standalone (MILESTONE A)**
- Minimal `ParameterSchema` + `ConstraintSolver` + `RenderScheduler` (section 7) + `RenderResult`.
- Plugin: file load/drop, loop playback, cursor, crossfade swap, Sines/Residual mix + Dry/Wet + A/B.
- UI: model tabs (only STFT/Sine/SPR active, the rest marked "coming soon"), parameter panel, spectrogram + tracks, waveform lane, status bar.
- Acceptance: Standalone opens; bendir.wav loads automatically; parameter changes re-render and update the image and sound; tests pass. Commit: `milestone A`.

**Phase 3 — Remaining models: Harmonic, HPR, Stochastic, SPS, HPS**
- f0Twm/TWM, harmonicDetection, harmonicModelAnal, stochastic (resample + spline), sps/hpr/hps. Golden tests. Add to the UI.

**Phase 4 — Full UI and listening behaviour**
- Section 8 sweep, section 9 full mix (solo/mute), section 10 view modes, fixed dB range, dynamic ranges + soft-limit warnings, "Load example", stats.

**Phase 5 — MIDI Learn + state save/restore**

**Phase 6 — Performance**
- Benchmark (`tools/bench`, 5 s files, 8 models, Release). Stage cache check. Chunked parallelism if needed. Before/after table in `docs/PERFORMANCE.md`.

**Phase 7 — Essentia backend (if the audit allows) + docs**
- `docs/learning-guide.md`: for each C++ function, the Python counterpart (file::function), the formula, the "why".

**Fallback rules:**
- If the same problem has not been solved after 3 serious attempts: write it to `docs/DECISIONS.md` with the reason, apply the simplest working fallback (e.g. a golden test tolerance with an explanation, or turning the feature off) and move on to the next phase. Do not spend the night in one place.
- Never fake a test, never delete a test, never "pass" one with a hard-coded result.
- You cannot see the UI, so self-check it. Add a `ui_snapshot` test target: it renders the Editor offscreen (`createComponentSnapshot`) for each model with its default sound and parameters, and writes PNGs to `docs/screenshots/`. Look at these PNGs yourself and fix obvious errors (empty spectrogram, overflowing labels, wrong axis).

**At the end of every phase:**
1. Build (Debug) + `ctest` + (from phase 2 on) a Standalone launch smoke test: start the app, close it after 5 s, check that it did not crash.
2. Commit: `phase N: <summary>`.
3. Update `docs/PROGRESS.md`: completed phases, test summary, next step. A new session starts from here: if this file exists, the session **continues from where it left off**.

**At the end of the night (or when work finishes):** write `docs/MORNING_REPORT.md` **in Turkish**:
- what was done
- how to run it (the Standalone `.app` path, the build command)
- test results
- screenshots
- open decisions (summary of DECISIONS.md)
- things that need the user's eye

---

## 14. Working rules

- Keep it simple; do not add abstraction we do not need. Do not modify files you do not need to change. **Never modify** `RTAnalSynth/libs/`, `RTAnalSynth/build/`, `sms-tools-materials/` or `my-notes/` (sms-tools-materials can be read and copied from; my-notes is never touched). Do not create files outside `RTAnalSynth/` (there is no git at the `DSPforSMC/` level).
- Every non-trivial function has a short English comment + `// sms-tools: <file>.py::<function>` reference.
- Never allocate, lock, log or do I/O in `processBlock`.
- Never call a phase done while something is failing.
- Long explanations go in `docs/`. Code and comments are in English. User reports (`MORNING_REPORT.md`) are in Turkish.
