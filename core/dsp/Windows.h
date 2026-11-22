#pragma once
// Window functions, ported from scipy.signal.windows.
// getWindow() == scipy.signal.get_window(name, M) -> PERIODIC (fftbins=True).
// blackmanharrisSym()/triangSym()/hannSym() == direct scipy calls -> SYMMETRIC.
#include <string>
#include <vector>

namespace sms::dsp {

enum class WindowType { rectangular, hann, hamming, blackman, blackmanharris };

const char* windowName (WindowType);
bool windowFromName (const std::string& name, WindowType& out);

// Main-lobe width in bins (Bs) used by the M >= Bs*fs/f0 rule.
int windowMainLobeBins (WindowType);

// scipy.signal.windows.general_cosine(M, a, sym)
std::vector<double> generalCosine (int M, const std::vector<double>& a, bool sym);

// scipy.signal.get_window(name, M) (periodic)
std::vector<double> getWindow (WindowType type, int M);

std::vector<double> blackmanharrisSym (int M); // scipy.signal.windows.blackmanharris(M)
std::vector<double> triangSym (int M);         // scipy.signal.windows.triang(M)
std::vector<double> hannSym (int M);           // scipy.signal.windows.hann(M)

} // namespace sms::dsp
