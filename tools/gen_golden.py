#!/usr/bin/env python3
"""Generate golden reference data from the Python sms-tools (1.2) package.

Usage: gen_golden.py <sounds_dir> <out_dir> [phase]

Every array is written as a small binary file: b"GLD1", int32 ndim,
int64 shape[ndim], float64 data (C order). One directory per case.
The files are generated, not committed (see docs/DECISIONS.md).
"""
import os
import sys

import numpy as np
from scipy.signal import get_window

from smstools.models import utilFunctions as UF
from smstools.models import stft as STFT
from smstools.models import dftModel as DFT
from smstools.models import sineModel as SM
from smstools.models import sprModel as SPR
from smstools.models import harmonicModel as HM
from smstools.models import stochasticModel as STM
from smstools.models import spsModel as SPS
from smstools.models import hprModel as HPR
from smstools.models import hpsModel as HPS


def save(d, name, arr):
    os.makedirs(d, exist_ok=True)
    a = np.ascontiguousarray(np.asarray(arr, dtype=np.float64))
    with open(os.path.join(d, name + ".bin"), "wb") as f:
        f.write(b"GLD1")
        f.write(np.int32(a.ndim).tobytes())
        f.write(np.asarray(a.shape, dtype=np.int64).tobytes())
        f.write(a.tobytes(order="C"))


def save_params(d, **kw):
    os.makedirs(d, exist_ok=True)
    with open(os.path.join(d, "params.txt"), "w") as f:
        for k, v in kw.items():
            f.write(f"{k}={v}\n")


def case_stft(out, snd, name, window, M, N, H):
    d = os.path.join(out, name)
    fs, x = UF.wavread(snd)
    w = get_window(window, M)
    mX, pX = STFT.stftAnal(x, w, N, H)
    y = STFT.stftSynth(mX, pX, M, H)
    save_params(d, model="stft", fs=fs, window=window, M=M, N=N, H=H)
    save(d, "x", x)
    save(d, "w", w)
    save(d, "mX", mX)
    save(d, "pX", pX)
    save(d, "y", y)


def case_sine(out, snd, name, window, M, N, t, minSineDur, maxnSines, freqDevOffset, freqDevSlope, spr=False):
    d = os.path.join(out, name)
    Ns, H = 512, 128
    fs, x = UF.wavread(snd)
    w = get_window(window, M)
    save_params(d, model="spr" if spr else "sine", fs=fs, window=window, M=M, N=N, t=t,
                minSineDur=minSineDur, maxnSines=maxnSines, freqDevOffset=freqDevOffset,
                freqDevSlope=freqDevSlope, H=H, Ns=Ns)
    save(d, "x", x)
    save(d, "w", w)
    if spr:
        tfreq, tmag, tphase, xr = SPR.sprModelAnal(x, fs, w, N, H, t, minSineDur, maxnSines, freqDevOffset, freqDevSlope)
        y, ys = SPR.sprModelSynth(tfreq, tmag, tphase, xr, Ns, H, fs)
        mXr, pXr = STFT.stftAnal(xr, w, N, H)
        save(d, "xr", xr)
        save(d, "ys", ys)
        save(d, "y", y)
        save(d, "mXr", mXr)
    else:
        tfreq, tmag, tphase = SM.sineModelAnal(x, fs, w, N, H, t, maxnSines, minSineDur, freqDevOffset, freqDevSlope)
        y = SM.sineModelSynth(tfreq, tmag, tphase, Ns, H, fs)
        save(d, "y", y)
        # one-frame unit data: dftAnal + peakDetection + peakInterp + genSpecSines
        hM1, hM2 = (M + 1) // 2, M // 2
        xp = np.concatenate([np.zeros(hM2), x, np.zeros(hM2)])
        wn = w / np.sum(w)
        pin = hM1 + 200 * H
        mX, pX = DFT.dftAnal(xp[pin - hM1:pin + hM2], wn, N)
        ploc = UF.peakDetection(mX, t)
        iploc, ipmag, ipphase = UF.peakInterp(mX, pX, ploc)
        save(d, "frame_mX", mX)
        save(d, "frame_pX", pX)
        save(d, "frame_ploc", ploc)
        save(d, "frame_iploc", iploc)
        save(d, "frame_ipmag", ipmag)
        save(d, "frame_ipphase", ipphase)
        ipfreq = fs * iploc / N
        Y = UF.genSpecSines(ipfreq, ipmag, ipphase, Ns, fs)
        save(d, "frame_Yre", np.real(Y))
        save(d, "frame_Yim", np.imag(Y))
    save(d, "tfreq", tfreq)
    save(d, "tmag", tmag)
    save(d, "tphase", tphase)


def seeded_rands(seed, rows, cols):
    np.random.seed(seed)
    return np.array([np.random.rand(cols) for _ in range(rows)]).reshape(rows, cols)


def case_harmonic(out, snd, name, window, M, N, t, minSineDur, nH, minf0, maxf0, f0et, harmDevSlope, kind="harmonic", stocf=0.2):
    d = os.path.join(out, name)
    Ns, H = 512, 128
    fs, x = UF.wavread(snd)
    w = get_window(window, M)
    save_params(d, model=kind, fs=fs, window=window, M=M, N=N, t=t, minSineDur=minSineDur, nH=nH, minf0=minf0,
                maxf0=maxf0, f0et=f0et, harmDevSlope=harmDevSlope, stocf=stocf, H=H, Ns=Ns)
    save(d, "x", x)
    save(d, "w", w)
    f0 = HM.f0Detection(x, fs, w, N, H, t, minf0, maxf0, f0et)
    save(d, "f0", f0)
    hfreq, hmag, hphase = HM.harmonicModelAnal(x, fs, w, N, H, t, nH, minf0, maxf0, f0et, harmDevSlope, minSineDur)
    save(d, "tfreq", hfreq)
    save(d, "tmag", hmag)
    save(d, "tphase", hphase)
    yh = SM.sineModelSynth(hfreq, hmag, hphase, Ns, H, fs)
    save(d, "ys", yh)
    if kind == "hpr":
        hf2, hm2, hp2, xr = HPR.hprModelAnal(x, fs, w, N, H, t, minSineDur, nH, minf0, maxf0, f0et, harmDevSlope)
        y, _ = HPR.hprModelSynth(hf2, hm2, hp2, xr, Ns, H, fs)
        save(d, "xr", xr)
        save(d, "y", y)
    if kind == "hps":
        hf2, hm2, hp2, stocEnv = HPS.hpsModelAnal(x, fs, w, N, H, t, nH, minf0, maxf0, f0et, harmDevSlope, minSineDur, Ns, stocf)
        save(d, "stocEnv", stocEnv)
        np.random.seed(3)
        yst = STM.stochasticModelSynth(stocEnv, H, H * 2)
        save(d, "yst", yst)
        save(d, "rands", seeded_rands(3, stocEnv.shape[0], H + 1))


def case_stochastic(out, snd, name, H, N, stocf, melScale):
    d = os.path.join(out, name)
    fs, x = UF.wavread(snd)
    save_params(d, model="stochastic", fs=fs, H=H, N=N, stocf=stocf, melScale=melScale)
    save(d, "x", x)
    stocEnv = STM.stochasticModelAnal(x, H, N, stocf, fs, melScale)
    save(d, "stocEnv", stocEnv)
    np.random.seed(7)
    y = STM.stochasticModelSynth(stocEnv, H, N, fs, melScale)
    save(d, "y", y)
    save(d, "rands", seeded_rands(7, stocEnv.shape[0], N // 2 + 1))


def case_sps(out, snd, name, window, M, N, t, minSineDur, maxnSines, freqDevOffset, freqDevSlope, stocf):
    d = os.path.join(out, name)
    Ns, H = 512, 128
    fs, x = UF.wavread(snd)
    w = get_window(window, M)
    save_params(d, model="sps", fs=fs, window=window, M=M, N=N, t=t, minSineDur=minSineDur, maxnSines=maxnSines,
                freqDevOffset=freqDevOffset, freqDevSlope=freqDevSlope, stocf=stocf, H=H, Ns=Ns)
    save(d, "x", x)
    save(d, "w", w)
    tfreq, tmag, tphase, stocEnv = SPS.spsModelAnal(x, fs, w, N, H, t, minSineDur, maxnSines, freqDevOffset, freqDevSlope, stocf)
    save(d, "tfreq", tfreq)
    save(d, "stocEnv", stocEnv)
    np.random.seed(5)
    yst = STM.stochasticModelSynth(stocEnv, H, H * 2)
    save(d, "yst", yst)
    save(d, "rands", seeded_rands(5, stocEnv.shape[0], H + 1))
    # residual-envelope helper (utilFunctions.stochasticResidualAnal)
    env2 = UF.stochasticResidualAnal(x, Ns, H, tfreq, tmag, tphase, fs, stocf)
    save(d, "resEnv", env2)


def main():
    snd_dir, out = sys.argv[1], sys.argv[2]
    s = lambda n: os.path.join(snd_dir, n)
    # STFT: GUI default + 2 extra parameter sets
    case_stft(out, s("piano.wav"), "stft_default", "hamming", 1024, 1024, 512)
    case_stft(out, s("piano.wav"), "stft_bh", "blackmanharris", 2047, 4096, 256)
    case_stft(out, s("bendir.wav"), "stft_hann", "hann", 511, 512, 128)
    # Sine: default + 2 extra
    case_sine(out, s("bendir.wav"), "sine_default", "hamming", 2001, 2048, -80, 0.02, 150, 10, 0.001)
    case_sine(out, s("bendir.wav"), "sine_blackman", "blackman", 1001, 1024, -70, 0.05, 60, 20, 0.01)
    case_sine(out, s("vignesh.wav"), "sine_rect", "rectangular", 1024, 2048, -60, 0.0, 100, 15, 0.005)
    # SPR: default + 2 extra
    case_sine(out, s("bendir.wav"), "spr_default", "hamming", 2001, 2048, -80, 0.02, 150, 10, 0.001, spr=True)
    case_sine(out, s("bendir.wav"), "spr_hann", "hann", 1501, 2048, -90, 0.01, 50, 10, 0.001, spr=True)
    case_sine(out, s("sax-phrase-short.wav"), "spr_bh", "blackmanharris", 1201, 4096, -100, 0.05, 100, 20, 0.01, spr=True)
    # Harmonic: default + 2 extra
    case_harmonic(out, s("vignesh.wav"), "harm_default", "blackman", 1201, 2048, -90, 0.1, 100, 130, 300, 7, 0.01)
    case_harmonic(out, s("vignesh.wav"), "harm_hamming", "hamming", 1501, 2048, -80, 0.05, 60, 100, 400, 5, 0.02)
    case_harmonic(out, s("sax-phrase-short.wav"), "harm_sax", "blackmanharris", 1201, 2048, -100, 0.1, 80, 300, 800, 10, 0.01)
    # Stochastic: default + 2 extra
    case_stochastic(out, s("ocean.wav"), "stoc_default", 256, 512, 0.1, 1)
    case_stochastic(out, s("ocean.wav"), "stoc_linear", 256, 1024, 0.2, 0)
    case_stochastic(out, s("bendir.wav"), "stoc_mel", 512, 2048, 0.05, 1)
    # SPS / HPR / HPS defaults (+1 extra each)
    case_sps(out, s("bendir.wav"), "sps_default", "hamming", 2001, 2048, -80, 0.02, 150, 10, 0.001, 0.2)
    case_sps(out, s("bendir.wav"), "sps_bh", "blackmanharris", 1501, 4096, -90, 0.05, 80, 20, 0.01, 0.5)
    case_harmonic(out, s("sax-phrase-short.wav"), "hpr_default", "blackman", 601, 1024, -100, 0.1, 100, 350, 700, 5, 0.01, kind="hpr")
    case_harmonic(out, s("vignesh.wav"), "hpr_vignesh", "blackman", 1201, 2048, -90, 0.1, 100, 130, 300, 7, 0.01, kind="hpr")
    case_harmonic(out, s("sax-phrase-short.wav"), "hps_default", "blackman", 601, 1024, -100, 0.1, 100, 350, 700, 5, 0.01, kind="hps", stocf=0.2)
    case_harmonic(out, s("sax-phrase-short.wav"), "hps_stocf", "hann", 801, 2048, -90, 0.05, 50, 300, 800, 8, 0.02, kind="hps", stocf=0.6)
    print("golden data written to", out)


if __name__ == "__main__":
    main()
