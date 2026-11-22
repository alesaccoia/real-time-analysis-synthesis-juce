# Decisions (overnight mode)

Format: date — decision — alternative — reason.

- 2026-11-22 — Build generator: Xcode (`build-dev/`, `-G Xcode`) — Ninja — Ninja is not installed; SPEC says "Ninja if available, otherwise Xcode".
- 2026-11-22 — FFT: vendored pocketfft (header-only, BSD-3) in `core/third_party/pocketfft` — Accelerate vDSP — scipy.fft *is* pocketfft, so results match scipy almost bit-for-bit, and it supports any length (needed by `scipy.signal.resample`).
- 2026-11-22 — `genSpecSines` is ported from the **C** version (`utilFunctions_C/utilFunctions.c::genspecsines_C`, with its 1001-point table and float arithmetic), not the Python fallback — the Python fallback — sms-tools 1.2 uses the compiled C version when it is available (it is in the reference venv), so the golden data comes from the C path. Source taken from `third_party/sms-tools` (git clone, gitignored).
- 2026-11-22 — Golden data is generated, not committed: `tools/gen_golden.py` writes to `build-dev/golden/` (~100 MB) and runs as a CTest fixture (`gen_golden`) before `smscore_tests` — committing `tests/golden/*.bin` — size (frames x 150 tracks x float64 per case); the Python venv is on the machine. Needs `SMS_PYTHON` (auto-detected: `../sms-tools-materials/.venv`).
- 2026-11-22 — Default sounds copied into `resources/sounds/` (5 files, 1.7 MB, CC BY 4.0, LICENSE copied) — reading them from sms-tools-materials at runtime — the plugin and the tests need them independently of that folder.
- 2026-11-22 — Track comparison in tests uses the golden input `x` (float32 → float64) instead of re-reading the wav — reading the wav in C++ — isolates the DSP port from file I/O.
