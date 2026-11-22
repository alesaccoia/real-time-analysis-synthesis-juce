# Intentional deviations from sms-tools 1.2

| # | Where | sms-tools | This project | Why |
|---|---|---|---|---|
| 1 | SPS/HPS stochastic part | `stochasticModelAnal/Synth` called without `fs` → mel mapping assumes 44100 Hz | the real file `fs` is passed | correct mel axis for non-44.1 kHz files (SPEC section 2). Golden tests run at 44.1 kHz, so no difference there. |
| 2 | Stochastic synthesis | `np.random.rand` (non-deterministic) | fixed-seed `std::mt19937_64` per render | the same parameters always give the same sound; golden tests inject numpy's recorded random numbers instead. |
| 3 | `stochasticModelSynth` | output buffer `H*(L+3)` → crashes (broadcast error) when `N > 4H` | buffer sized `max(H*(L+3), (L-1)H+N)`, trimmed the same way | the Stochastic tab lets N and H move independently; sms-tools crashes, we don't. |
| 4 | `f0Twm` errors | raises on `minf0 < 0`, `maxf0 <= minf0`, `maxf0 >= fs/2` | returns 0 (no f0) | the constraint solver never lets these values through; this is a second safety net. |
| 5 | SPS/HPS display | `stocEnv` plotted on a linear axis (the env is on a mel grid when melScale=1) | the per-frame synthesis magnitude `mY` (linear frequency, N_stoc/2+1 bins) is drawn | the picture matches the sound and the frequency axis. |
| 6 | Sine/Harmonic display | tracks only | tracks over the input STFT spectrogram | SPEC section 10 (an improvement). |
| 7 | Plot max frequency | fixed per GUI; crashes when fs < 2*maxplotfreq | per-model default (5/10/15 kHz), capped at fs/2 | SPEC rule 12. |
| 8 | Output length | `sineModelSynth` etc. return slightly shorter/longer buffers | all components padded/truncated to the input length | needed for looping and mixing; the `*Model()` wrappers of sms-tools do the same. |
