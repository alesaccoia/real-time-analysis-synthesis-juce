#pragma once
// sms-tools: sprModel.py
#include "SineModel.h"

namespace sms {

constexpr int kSineH = 128;  // sms-tools GUI: H = 128
constexpr int kSineNs = 512; // sms-tools GUI: Ns = 512

// sms-tools: sprModel.py::sprModelSynth -> y = ys + xr (length min of both)
std::vector<double> sprModelSynthSum (const std::vector<double>& ys, const std::vector<double>& xr);

// pad with zeros / truncate to n (the sms-tools *Model() wrappers do this)
std::vector<double> fitLength (std::vector<double> v, size_t n);

} // namespace sms
