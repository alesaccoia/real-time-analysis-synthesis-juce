#pragma once
// sms-tools: harmonicModel.py + utilFunctions.py::f0Twm + utilFunctions_C::TWM_C
#include "SineModel.h"

namespace sms {

// sms-tools: utilFunctions_C/utilFunctions.c::TWM_C (two-way mismatch). Returns f0 and its error.
void twmC (const std::vector<double>& pfreq, const std::vector<double>& pmag, const std::vector<double>& f0c,
           double& f0, double& f0error);

// sms-tools: utilFunctions.py::f0Twm (uses the C TWM, as the reference does)
double f0Twm (const std::vector<double>& pfreq, const std::vector<double>& pmag, double ef0max, double minf0,
              double maxf0, double f0t, double fs);

// f0 of every frame with the f0stable logic of harmonicModelAnal / f0Detection
std::vector<double> f0Track (const std::vector<Peaks>& peaks, double f0et, double minf0, double maxf0, double fs,
                             const Cancel& cancel = {});

// sms-tools: harmonicModel.py::f0Detection (its own padding: hM2 left, hM1 right, pin < pend)
std::vector<double> f0Detection (const std::vector<double>& x, double fs, const std::vector<double>& w, int N, int H,
                                 double t, double minf0, double maxf0, double f0et);

// sms-tools: harmonicModel.py::harmonicDetection
void harmonicDetection (const Peaks& p, double f0, int nH, const std::vector<double>& hfreqp, double fs,
                        double harmDevSlope, double* hfreq, double* hmag, double* hphase);

// harmonicDetection over all frames (before cleaning)
Tracks harmonicTracks (const std::vector<Peaks>& peaks, const std::vector<double>& f0, int nH, double fs,
                       double harmDevSlope, const Cancel& cancel = {});

// cleaningSineTracks + zero mag/phase where freq == 0 (end of harmonicModelAnal)
void cleanHarmonicTracks (Tracks& T, int minTrackLength);

// sms-tools: harmonicModel.py::harmonicModelAnal (full function; pin <= pend)
Tracks harmonicModelAnal (const std::vector<double>& x, double fs, const std::vector<double>& w, int N, int H,
                          double t, int nH, double minf0, double maxf0, double f0et, double harmDevSlope,
                          double minSineDur, std::vector<double>* f0Out = nullptr);

} // namespace sms
