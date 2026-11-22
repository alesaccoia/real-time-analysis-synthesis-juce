#pragma once
// sms-tools: sineModel.py
#include "../dsp/Matrix.h"
#include <vector>

namespace sms {

struct Peaks { std::vector<double> freq, mag, phase; }; // one frame, Hz / dB / rad
struct Tracks { Matrix freq, mag, phase; };              // frames x maxnSines

// Cancellation hook: return true to abort. Checked once per frame.
using CancelFn = bool (*) (void*);
struct Cancel { CancelFn fn = nullptr; void* ctx = nullptr; bool operator()() const { return fn && fn (ctx); } };

// Per-frame spectra of sineModelAnal / harmonicModelAnal.
// sms-tools: sineModel.py::sineModelAnal (loop part). inclusiveEnd=false -> `pin < pend`
// (sine), true -> `pin <= pend` (harmonic).
void analysisSpectra (const std::vector<double>& x, const std::vector<double>& w, int N, int H,
                      bool inclusiveEnd, Matrix& mX, Matrix& pX, const Cancel& cancel = {},
                      bool pythonSum = false); // harmonicModelAnal normalises with builtin sum()

// peakDetection + peakInterp for every frame (ipfreq = fs*iploc/N)
std::vector<Peaks> detectPeaks (const Matrix& mX, const Matrix& pX, double fs, int N, double t,
                                const Cancel& cancel = {});

// sms-tools: sineModel.py::sineTracking
void sineTracking (const Peaks& p, const std::vector<double>& tfreq, double freqDevOffset,
                   double freqDevSlope, std::vector<double>& tfreqn, std::vector<double>& tmagn,
                   std::vector<double>& tphasen);

// The tracking loop of sineModelAnal (before cleaning)
Tracks trackSines (const std::vector<Peaks>& peaks, int maxnSines, double freqDevOffset,
                   double freqDevSlope, const Cancel& cancel = {});

// sms-tools: sineModel.py::cleaningSineTracks (in place on freq only)
void cleaningSineTracks (Matrix& tfreq, int minTrackLength);

// round(fs*minSineDur/H) as in sineModelAnal
int minTrackFrames (double fs, double minSineDur, int H);

// sms-tools: sineModel.py::sineModelAnal (full function, used by tests/CLI)
Tracks sineModelAnal (const std::vector<double>& x, double fs, const std::vector<double>& w, int N,
                      int H, double t, int maxnSines, double minSineDur, double freqDevOffset,
                      double freqDevSlope);

// sms-tools: sineModel.py::_build_synthesis_window
std::vector<double> synthesisWindow (int N, int H);

// sms-tools: sineModel.py::sineModelSynth (uses analysis phases). Length H*(L-1).
std::vector<double> sineModelSynth (const Matrix& tfreq, const Matrix& tmag, const Matrix& tphase,
                                    int N, int H, double fs, const Cancel& cancel = {});

} // namespace sms
