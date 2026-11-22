# Decisions (overnight mode)

Format: date — decision — alternative — reason.

- 2026-11-22 — Build generator: Xcode (`build-dev/`, `-G Xcode`) — Ninja — Ninja is not installed; SPEC says "Ninja if available, otherwise Xcode".
- 2026-11-22 — FFT: vendored pocketfft (header-only, BSD-3) in `core/third_party/pocketfft` — Accelerate vDSP — scipy.fft *is* pocketfft, so results match scipy almost bit-for-bit, and it supports any length (needed by `scipy.signal.resample`).
- 2026-11-22 — `genSpecSines` is ported from the **C** version (`utilFunctions_C/utilFunctions.c::genspecsines_C`, with its 1001-point table and float arithmetic), not the Python fallback — the Python fallback — sms-tools 1.2 uses the compiled C version when it is available (it is in the reference venv), so the golden data comes from the C path. Source taken from `third_party/sms-tools` (git clone, gitignored).
- 2026-11-22 — Golden data is generated, not committed: `tools/gen_golden.py` writes to `build-dev/golden/` (~100 MB) and runs as a CTest fixture (`gen_golden`) before `smscore_tests` — committing `tests/golden/*.bin` — size (frames x 150 tracks x float64 per case); the Python venv is on the machine. Needs `SMS_PYTHON` (auto-detected: `../sms-tools-materials/.venv`).
- 2026-11-22 — Default sounds copied into `resources/sounds/` (5 files, 1.7 MB, CC BY 4.0, LICENSE copied) — reading them from sms-tools-materials at runtime — the plugin and the tests need them independently of that folder.
- 2026-11-22 — Track comparison in tests uses the golden input `x` (float32 → float64) instead of re-reading the wav — reading the wav in C++ — isolates the DSP port from file I/O.
- 2026-11-22 — Rule 3 (M odd) applies to the sinusoidal/harmonic models only; STFT keeps any integer M — odd M everywhere — the sms-tools STFT GUI default is M=1024 (even) and must be reproducible.
- 2026-11-22 — Rule 2 implemented as "N follows M": moving M above N raises N to nextPow2(M); N's dynamic minimum is nextPow2(M) — M_max = N — SPEC lists it as the preferred choice.
- 2026-11-22 — Hard parameter ranges not given by sms-tools: t ∈ [-150, 0] dB, maxnSines ∈ [1, 500], freqDevOffset ∈ [0, 200] Hz, freqDevSlope ∈ [0, 0.1], minSineDur ∈ [0, 1] s, H ∈ [1, M] — unbounded text entry — needed for knobs/MIDI; generous around the defaults.
- 2026-11-22 — Display spectrograms are max-pooled to ≤ 2048 bins; the analysis spectra are cached only when ≤ 4M values per matrix (memory guard for N=16384) — always cache — 225 MB per render at N=16384 otherwise.
- 2026-11-22 — Model parameters are internal (ParamValues per model, saved in plugin state), not host-automatable AudioProcessorParameters — APVTS — per-model schemas with dynamic ranges do not map onto a fixed host parameter list; SPEC does not require automation. MIDI Learn covers hardware control.
- 2026-11-22 — Essentia is no longer linked into the plugin (only `essentia_audit`) until the Phase 7 backend exists — keep linking — nothing in the plugin uses it yet; smaller binary, no static init at load.
- 2026-11-22 — Files longer than 30 s are truncated (status shows it) — no limit — keeps renders interactive; SPEC targets < 5 s.
- 2026-11-22 — Startup model is Sine with bendir.wav — STFT/piano — SPEC Milestone A acceptance.
- 2026-11-22 — UI self-checks run the real Standalone with `--snapshot <dir>` / `--selftest <log>` (CTest `ui_snapshot`, `standalone_selftest`) instead of a separate offscreen target — separate console target — tests the actual app, no duplicate JUCE module build.
- 2026-11-22 — `auval` not run: it needs the AU copied into ~/Library/Audio/Plug-Ins/Components, i.e. writing outside RTAnalSynth/ — run it — working rule (no files outside RTAnalSynth/). Command for the user in MORNING_REPORT.
- 2026-11-22 — Stochastic tab: H hard range [1, N]; soft warning when H > N/2 (hann overlap) — H ≥ N/4 hard limit — sms-tools crashes for N > 4H; we fixed the buffer size instead (deviations.md #3), so the user keeps full freedom.
- 2026-11-22 — HPS uses the short labels of the sms-tools HPS GUI ("M:", "N:", "Threshold (dB):" …) — reuse the long HPR labels — SPEC: labels exactly as in the sms-tools GUI.
- 2026-11-22 — Stochastic tab "Approximation scale" and "Amplitude normalization" are choice parameters ("0: linear"/"1: mel", "0: no"/"1: yes") — integer entry — only 0/1 are valid in sms-tools.
- 2026-11-22 — Golden comparison for stochastic synthesis is sample based (SNR > 60 dB) by replaying numpy's random numbers — envelope-based only — stricter and deterministic; envelope RMS < 0.5 dB is checked too.
- 2026-11-22 — Harmonic models: hard ranges nH ∈ [1,500], minf0 ∈ [0,20000], maxf0 ∈ [1, fs/2), f0et ∈ [0,100], harmDevSlope ∈ [0,0.1].
- 2026-11-22 — Result swap crossfade is equal-power (SPEC) — equal-gain — kept as specified; for nearly identical results it gives a +3 dB bump over 30 ms (measured in rt_tests: slope ×1.41, no click). Revisit if audible.
- 2026-11-22 — Loop seam is not faded — short fade at the loop point — the file's own start/end is played as is (sms-tools sounds start/end near silence); only result swaps are crossfaded.
- 2026-11-22 — "Residual = input − sines" view implemented as a listening mode ("input - output" button, plays dry − wet) — an extra spectrogram — cheap, works for every model, including Sine/Harmonic that have no residual.
- 2026-11-22 — MIDI relative step sizes: int = max(1, range/128), odd M = 2·max(1, range/256), pow2 N = ×2 per tick, float = max(step, range/128), choice = ±1; mix faders 1 % per tick — fixed step 1 quantum — keeps every parameter reachable within about one encoder turn.
- 2026-11-22 — MiniLab profile = "slot:k" targets resolved against the active model at use time; knob slots default to relative 64±n, faders absolute — per-model mappings — one physical layout for all tabs, as SPEC section 11 describes.
- 2026-11-22 — `--selftest`/`--snapshot` end with `resetToDefaults()` — leave the test state — the JUCE Standalone saves its state on quit; the user should find Sine + bendir.wav next time.
