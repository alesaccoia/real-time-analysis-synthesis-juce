# Learning guide: the C++ port, function by function

Every C++ function below is a port of an sms-tools 1.2 function (the comment in the code says
`// sms-tools: <file>.py::<function>`). For each one: the Python counterpart, the formula, and
*why* it is done that way. Notation: `x` input signal, `fs` sample rate, `w` window of size `M`,
`N` FFT size, `H` hop size, `hN = N/2+1` positive-frequency bins.

---

## 1. Windows — `core/dsp/Windows.cpp`

| C++ | Python | Notes |
|---|---|---|
| `getWindow(type, M)` | `scipy.signal.get_window(name, M)` | **periodic** (`fftbins=True`): a symmetric window of `M+1` points with the last one dropped. |
| `generalCosine(M, a, sym)` | `scipy.signal.windows.general_cosine` | `w[n] = Σ_k a_k cos(k·φ_n)`, `φ = linspace(-π, π, M')`. Hann `[.5,.5]`, Hamming `[.54,.46]`, Blackman `[.42,.5,.08]`, Blackman-Harris `[.35875,.48829,.14128,.01168]`. |
| `blackmanharrisSym`, `hannSym`, `triangSym` | `blackmanharris(N)`, `hann(N)`, `triang(2H)` | **symmetric** — sms-tools calls these directly in the synthesis/subtraction code. |

*Why periodic vs symmetric matters:* the analysis window comes from `get_window` (periodic), the
synthesis windows from direct calls (symmetric). Mixing them up shifts magnitudes by ~1e-3 dB and
breaks the golden tests.

`windowMainLobeBins()` gives `Bs` (rect 2, hann/hamming 4, blackman 6, blackman-harris 8): the main
lobe width in bins, used by the rule `M ≥ Bs·fs/f0` — two harmonics `f0` apart are only resolved
when the window's main lobe (`Bs·fs/M` Hz wide) is narrower than `f0`.

## 2. FFT — `core/dsp/Fft.cpp`

pocketfft, the library inside `scipy.fft`. `rfft`/`irfft`/`fft`/`ifft` follow scipy's "backward"
normalisation (inverse scaled by `1/N`). Plans are cached per thread and size.

## 3. DFT model — `core/sms/Dft.cpp`

### `DftAnalyzer::analyze` ← `dftModel.py::dftAnal`
1. `w ← w / Σw` (normalised so a full-scale sinusoid reads ≈ −6 dB, i.e. amplitude/2).
2. **Zero-phase buffering**: `hM1 = ⌊(M+1)/2⌋`, `hM2 = ⌊M/2⌋`; `buf[0:hM1] = xw[hM2:]`, `buf[N-hM2:] = xw[:hM2]`.
   The window centre goes to sample 0, so a symmetric frame has a real (zero-phase) spectrum and
   the measured phase is the phase *at the frame centre*.
3. `X = rfft(buf)`; `mX = 20·log10(max(|X|, eps))`; tiny real/imag parts (<1e-14) zeroed; `pX = unwrap(angle(X))`.

`unwrapPhase` ← `numpy.unwrap`: add multiples of 2π whenever consecutive phases jump by more than π.

### `dftSynth` ← `dftModel.py::dftSynth`
`Y = 10^(mX/20)·e^{j pX}` → `irfft` → undo the zero-phase buffering.

### `stftAnal` / `stftSynth` ← `stft.py`
Pad `hM2` zeros on both sides, frames at `pin = hM1, hM1+H, …` while `pin ≤ pend`.
Synthesis: overlap-add `H·dftSynth(...)` (the `H` compensates the `1/Σw` normalisation for a
window that sums to 1 per hop at the right overlap).

## 4. Peaks — `core/sms/UtilFunctions.cpp`

### `peakDetection` ← `utilFunctions.py::peakDetection`
Bin `k` is a peak if `mX[k] > t` and it is larger than both neighbours.

### `peakInterp` ← `utilFunctions.py::peakInterp`
Parabolic interpolation through the three dB values around the peak:
`iploc = k + ½·(l − r)/(l − 2v + r)`, `ipmag = v − ¼·(l − r)·(iploc − k)`.
Phase: linear interpolation of the unwrapped phase at `iploc` (`np.interp`).
*Why dB:* the main lobe of most windows is close to a parabola in dB, so this estimate of the true
frequency is accurate to a small fraction of a bin.

### `genSpecSinesLoc` ← `utilFunctions_C/utilFunctions.c::genspecsines_C`
Builds the spectrum of a sum of sinusoids directly in the frequency domain: for each peak, add
9 bins of the **Blackman-Harris main lobe** (`bh_92_1001`, 100 points per bin) centred at the
fractional bin, scaled by `10^(mag/20)` with phase `e^{jφ}`; then mirror to negative frequencies.
Peaks near DC/Nyquist fold back with conjugated phase.
*Why the C version:* sms-tools uses the compiled C function when available (and it is in the
reference venv), so we copied its table and its float arithmetic to match the golden data.
*Why Blackman-Harris:* its sidelobes are < −92 dB, so 9 bins capture the whole sinusoid.

### `sineSubtraction` ← `utilFunctions.py::sineSubtraction`
Per frame (`Ns = 512`, hop `H`): window the input with Blackman-Harris, FFT, subtract
`genSpecSines(tracks)`, IFFT, multiply by the synthesis window `triang(2H)/bh`, overlap-add.
The result is the **residual**: everything the sinusoids do not explain.

### `stochasticResidualAnal` ← `utilFunctions.py::stochasticResidualAnal`
Same subtraction but keeps only the residual magnitude envelope (resampled to `stocf·hN` points).

## 5. Sinusoidal model — `core/sms/SineModel.cpp`

### `analysisSpectra` + `detectPeaks` ← loop body of `sineModel.py::sineModelAnal`
Split out so the stage cache can keep the spectra when only `t` changes. Sine loops `pin < pend`,
harmonic loops `pin ≤ pend` (frame counts may differ by one — preserved).

### `sineTracking` ← `sineModel.py::sineTracking`
Peak continuation, greedy by magnitude:
1. visit the current peaks from loudest to quietest;
2. each takes the closest still-free incoming track if `|f_peak − f_track| < freqDevOffset + freqDevSlope·f_peak`;
3. unmatched peaks start new tracks in empty slots (loudest first), and beyond the existing
   slots they are appended.
*Why the frequency-dependent tolerance:* vibrato and glides scale with frequency.

### `trackSines`
Runs `sineTracking` over all frames and keeps the first `maxnSines` slots per frame (the internal
track list keeps growing, exactly like sms-tools 1.2).

### `cleaningSineTracks` ← `sineModel.py::cleaningSineTracks`
Removes tracks shorter than `round(fs·minSineDur/H)` frames. Quirk preserved: a track that ends
before the last frame is counted one frame longer (the end index points at the first zero).

### `synthesisWindow` / `sineModelSynth` ← `sineModel.py::_build_synthesis_window` / `sineModelSynth`
Per frame: `genSpecSines` with `Ns = 512` and the **analysis phases** (`tphase`), IFFT, `fftshift`,
multiply by `sw = triang(2H)/bh` (undoes the Blackman-Harris lobe shape and cross-fades frames with
a triangle), overlap-add with hop `H`. Output length `H·(L−1)`.

## 6. Harmonic model — `core/sms/HarmonicModel.cpp`

### `twmC` ← `utilFunctions_C/utilFunctions.c::TWM_C`
**Two-way mismatch** (Maher & Beauchamp). For each candidate `f0`:
- predicted→measured: for the first `min(10, #peaks)` harmonics `n·f0`, distance to the nearest
  measured peak, weighted `Δf·f^{−p} + A·(q·Δf·f^{−p} − r)` (`p=0.5, q=1.4, r=0.5`, `A` = peak
  amplitude relative to the loudest);
- measured→predicted: for the first 10 peaks, distance to the nearest harmonic, weighted by `A`;
- total = `(PM + ρ·MP)/n`, `ρ = 0.33`. The candidate with the smallest error wins.

### `f0Twm` ← `utilFunctions.py::f0Twm`
Candidates = peaks in `(minf0, maxf0)`. If an `f0t` (stable previous f0) exists, keep only
candidates within `f0t/2` of it (plus the loudest peak if it is far from a multiple of `f0t`).
Returns `f0` only if its error `< f0et`.

### `f0Track`
The `f0stable` logic of `harmonicModelAnal`: the previous f0 is used as a hint only when the
current one is close to it (`|f0 − f0stable| < f0et`).

### `f0Detection` ← `harmonicModel.py::f0Detection`
Same, with its own padding (used by the golden f0 test).

### `harmonicDetection` ← `harmonicModel.py::harmonicDetection`
For harmonic `h·f0` (below Nyquist): the nearest peak is accepted if it is within
`f0/3 + harmDevSlope·f` of either the ideal harmonic or the same harmonic of the previous frame.

### `harmonicModelAnal`, `cleanHarmonicTracks` ← `harmonicModel.py::harmonicModelAnal`
Track `h` *is* harmonic `h` (no tracking needed); short tracks are cleaned and their magnitude and
phase zeroed.

## 7. Stochastic model — `core/sms/StochasticModel.cpp`, `core/dsp/Resample.cpp`

### `resampleFft` ← `scipy.signal.resample`
FFT, keep/zero-pad the lowest `num/2+1` bins (the shared Nyquist bin ×2 when shrinking, ×½ when
growing), inverse FFT of length `num`, scale by `num/n`.

### `CubicSplineNaK` ← `scipy.interpolate.splrep(s=0)` + `splev`
An interpolating cubic spline with **not-a-knot** ends (third derivative continuous at the 2nd and
second-to-last points). Built like `scipy.interpolate.CubicSpline`: a tridiagonal system for the
slopes, then Hermite coefficients. Checked against `splrep/splev`: max difference ~1e-11.

### `stochasticModelAnal` ← `stochasticModel.py::stochasticModelAnal`
Per frame (`hann(N)`, hop `H`): `mX` in dB clipped at −200; with mel scale, `mX` is re-sampled onto a
uniform mel grid (spline), then **decimated** to `stocf·hN` points (`resample`). The result is a
smooth spectral envelope: noise is described only by its shape, not by individual bins.

### `stochasticModelSynth` ← `stochasticModel.py::stochasticModelSynth`
Envelope → `resample` back to `hN` points → (mel) spline back to the linear grid → magnitudes with
**random phases** → IFFT → `2·hann(N)` → overlap-add.
Here the random numbers come from a fixed-seed generator (deterministic sound); tests replay
numpy's numbers instead.

## 8. Compositions (the models)

| Model | sms-tools | Pipeline |
|---|---|---|
| SPR | `sprModel.py` | sine analysis → `sineSubtraction` → `y = ys + xr` |
| SPS | `spsModel.py` | sine analysis → `sineSubtraction` → `stochasticModelAnal(xr, H, 2H, stocf)` → `y = ys + yst` |
| HPR | `hprModel.py` | harmonic analysis → `sineSubtraction` |
| HPS | `hpsModel.py` | harmonic analysis → `sineSubtraction` → stochastic of the residual |

The model layer (`core/models/`) splits these into **stages** (spectra → peaks → tracks/f0 →
cleaned → synthesis → residual/stochastic), each cached under a hash of only the parameters it
depends on. Changing `t` reuses the FFTs; changing `minSineDur` reuses peaks and tracks.

## 9. Parameter constraints — `core/params/ParamSpec.cpp`

`ConstraintSolver` implements the 12 rules of SPEC section 5 so that no invalid combination can
reach the DSP (each of them makes sms-tools raise or crash): `N` power of two ≥ `M`, odd `M`
(sinusoidal models), `M ≤` file length, `minf0 < maxf0 < fs/2`, `stocf ≥ 3/(N_stoc/2+1)`, …
Soft limits (`M ≥ Bs·fs/minf0`, overlap, `nH ≤ (fs/2)/minf0`) are allowed but shown in yellow.

## 10. Essentia backend — `backends/essentia/EssentiaModels.cpp`

Essentia's `SprModelAnal/Synth` and `SpsModelAnal/Synth` behind the same interface, for comparison.
Differences you can hear/see: fixed Blackman-Harris-92 window with frame = `N` (no `M`), magnitude
threshold fixed at −74 dB (the composite algorithm does not forward `t`), no `minSineDur` in
Essentia (we clean the tracks between analysis and synthesis), residual computed from uncleaned
peaks. On bendir.wav its sines correlate 0.997 with ours at lag 0.
