# Performance (Phase 6)

Machine: Apple M2 (4P + 4E cores), macOS, Release build (`build-dev/Release/bench resources/sounds 5`).
Input: each model's default sound looped to exactly 5 s @ 44.1 kHz; default parameters; median of 5.
"cold" = empty stage cache (file just loaded); "warm" = re-render after changing one parameter.
Times are the model render only (the worker additionally builds the display image and the
device-rate playback buffers, a few ms).

SPEC target: SPR at defaults, 5 s, full render < 100 ms → **met (29.8 ms cold, 13.7 ms warm)**.

## Before (Phase 3 code)

| model | sound (5 s) | cold render ms | warm (1 param change) ms | frames | slowest stages (cold) |
|---|---|---|---|---|---|
| stft | piano.wav | 20.2 | 39.8 (H) | 431 | stftAnal 8.9, outputSpec 8.9, stftSynth 4.0 |
| sine | bendir.wav | 76.7 | 8.5 (t) | 1723 | inputImage 67.1, spectra 65.3, sineSynth 5.2 |
| harmonic | vignesh.wav | 89.0 | 24.6 (f0et) | 1723 | inputImage 59.4, spectra 57.6, tracks 13.8 |
| stochastic | ocean.wav | 43.3 | 35.6 (stocf) | 862 | stochastic 26.4, inputImage 8.1, outputImage 8.0 |
| spr | bendir.wav | 152.2 | 84.2 (t) | 1723 | residualImage 67.9, inputImage 66.3, spectra 64.6 |
| sps | bendir.wav | 107.1 | 24.1 (stocf) | 1723 | inputImage 66.3, spectra 64.5, stochastic 23.0 |
| hpr | sax-phrase-short.wav | 79.7 | 47.5 (t) | 1723 | residualImage 29.2, inputImage 28.6, spectra 27.7 |
| hps | sax-phrase-short.wav | 74.5 | 37.3 (minSineDur) | 1723 | inputImage 28.9, spectra 28.0, stochastic 23.1 |

## After

| model | sound (5 s) | cold render ms | warm (1 param change) ms | frames | slowest stages (cold) |
|---|---|---|---|---|---|
| stft | piano.wav | 7.4 | 12.7 (H) | 431 | stftSynth 5.0, stftAnal 2.9, outputSpec 1.2 |
| sine | bendir.wav | 23.2 | 4.9 (t) | 1723 | inputImage 16.2, spectra 14.4, tracks 2.9 |
| harmonic | vignesh.wav | 24.6 | 10.4 (f0et) | 1723 | inputImage 13.4, spectra 11.7, f0 4.2 |
| stochastic | ocean.wav | 10.7 | 9.8 (stocf) | 862 | stochastic 8.1, outputImage 0.9, inputImage 0.9 |
| spr | bendir.wav | 29.8 | 13.7 (t) | 1723 | inputImage 14.8, spectra 13.1, residualImage 6.3 |
| sps | bendir.wav | 31.0 | 7.9 (stocf) | 1723 | inputImage 14.5, spectra 12.8, stochastic 7.4 |
| hpr | sax-phrase-short.wav | 19.8 | 11.8 (t) | 1723 | inputImage 6.4, spectra 5.5, residualImage 3.0 |
| hps | sax-phrase-short.wav | 24.7 | 13.2 (minSineDur) | 1723 | stochastic 7.5, inputImage 6.5, spectra 5.6 |

Note: `inputImage` contains the `spectra` stage (the image is built from the spectra), so they are
not additive. STFT's "warm" H change invalidates every stage (H is part of the STFT key), so it is
a cold render plus noise.

## What changed
1. **`|X|` via `sqrt(re²+im²)`** instead of `std::abs` (hypot) in `dftAnal`.
2. **`unwrap` skips `fmod`** when |Δ| < π (numpy's correction is exactly 0 there).
3. **Magnitude-only STFT** (`stftAnalMag`) for display-only spectrograms (residual image, STFT/Stochastic
   input/output images): no `atan2`, no unwrap.
4. **Chunked parallelism** (`core/dsp/Parallel.h`, ≤ 8 threads): analysis spectra, peak detection,
   `sineModelSynth`, `sineSubtraction`, `stochasticModelAnal/Synth`. Overlap-add goes into per-chunk
   buffers summed in chunk order → deterministic (test "parallel rendering is deterministic").
   Tracking (`sineTracking`, `f0` stable logic, `harmonicDetection` chain) stays sequential, as SPEC says.
   Stochastic random phases are drawn sequentially first (same order as numpy), then frames run in parallel.
5. **`harmonicDetection`**: nearest peak by binary search (peaks are sorted by frequency) instead of a
   linear scan; ties resolve to the lower index like `np.argmin`.

## Stage cache check
Warm renders recompute only the stages after the changed parameter, e.g. SPR `t` change:
`spectra`/`inputImage` cached → peaks → tracks → cleaned → sineSynth → residual → residualImage.
Covered by the test "SPR model render matches sms-tools sprModel and reuses the stage cache".
