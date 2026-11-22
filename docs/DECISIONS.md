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
