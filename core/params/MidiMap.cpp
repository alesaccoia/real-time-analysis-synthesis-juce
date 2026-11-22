#include "MidiMap.h"
#include <algorithm>
#include <cmath>
#include <sstream>

namespace sms {

const char* ccModeName (CcMode m)
{
    switch (m)
    {
        case CcMode::Absolute:     return "absolute";
        case CcMode::Relative64:   return "relative (64 +/- n)";
        case CcMode::RelativeTwos: return "relative (two's complement)";
    }
    return "absolute";
}

bool MidiMap::handleLearn (int channel, int cc)
{
    if (learnTarget.empty()) return false;
    mappings.erase (std::remove_if (mappings.begin(), mappings.end(), [&] (const MidiMapping& m) {
                        return m.target == learnTarget || (m.cc == cc && (m.channel == channel || m.channel == 0));
                    }),
                    mappings.end());
    mappings.push_back ({ channel, cc, learnTarget, learnMode });
    learnTarget.clear();
    return true;
}

std::vector<MidiMapping> MidiMap::find (int channel, int cc) const
{
    std::vector<MidiMapping> r;
    for (auto& m : mappings)
        if (m.cc == cc && (m.channel == 0 || m.channel == channel)) r.push_back (m);
    return r;
}

const MidiMapping* MidiMap::forTarget (const std::string& target) const
{
    for (auto& m : mappings) if (m.target == target) return &m;
    return nullptr;
}

void MidiMap::removeTarget (const std::string& target)
{
    mappings.erase (std::remove_if (mappings.begin(), mappings.end(), [&] (const MidiMapping& m) { return m.target == target; }),
                    mappings.end());
}

std::string MidiMap::serialize() const
{
    std::ostringstream o;
    for (auto& m : mappings) o << m.channel << ' ' << m.cc << ' ' << (int) m.mode << ' ' << m.target << '\n';
    return o.str();
}

void MidiMap::deserialize (const std::string& text)
{
    mappings.clear();
    std::istringstream in (text);
    std::string line;
    while (std::getline (in, line))
    {
        std::istringstream l (line);
        MidiMapping m;
        int mode = 0;
        if (l >> m.channel >> m.cc >> mode >> m.target)
        {
            m.mode = (CcMode) std::clamp (mode, 0, 2);
            if (m.cc >= 0 && m.cc < 128 && m.channel >= 0 && m.channel <= 16) mappings.push_back (m);
        }
    }
}

int MidiMap::relativeDelta (int value, CcMode mode)
{
    if (mode == CcMode::Relative64) return value - 64;              // 65 = +1, 63 = -1
    if (mode == CcMode::RelativeTwos) return value < 64 ? value : value - 128; // 1 = +1, 127 = -1
    return 0;
}

double MidiMap::applyCc (const ParamSpec& s, const Range& r, double current, int value, CcMode mode)
{
    value = std::clamp (value, 0, 127);
    if (mode == CcMode::Absolute)
    {
        const double n = value / 127.0;
        if (s.type == ParamType::Choice || s.type == ParamType::Bool) return std::round (n * (r.max - r.min) + r.min);
        if (s.quant == Quantizer::Pow2)
            return std::pow (2.0, std::round (std::log2 (r.min) + n * (std::log2 (r.max) - std::log2 (r.min))));
        return r.min + n * (r.max - r.min);
    }
    const int d = relativeDelta (value, mode);
    if (d == 0) return current;
    if (s.type == ParamType::Choice || s.type == ParamType::Bool) return std::clamp (current + d, r.min, r.max);
    if (s.quant == Quantizer::Pow2) return std::clamp (current * std::pow (2.0, d), r.min, r.max);
    if (s.quant == Quantizer::Odd) return std::clamp (current + 2.0 * d * std::max (1.0, std::round ((r.max - r.min) / 256.0)), r.min, r.max);
    if (s.type == ParamType::Int) return std::clamp (current + d * std::max (1.0, std::round ((r.max - r.min) / 128.0)), r.min, r.max);
    return std::clamp (current + d * std::max (s.step, (r.max - r.min) / 128.0), r.min, r.max);
}

std::vector<std::string> importantParams (const std::string& id)
{
    if (id == "stft") return { "M", "N", "H", "window" };
    if (id == "stochastic") return { "stocf", "H", "N", "melScale", "normalization" };
    if (id == "sine" || id == "spr") return { "t", "maxnSines", "minSineDur", "freqDevOffset", "freqDevSlope", "M", "N", "window" };
    if (id == "sps") return { "t", "maxnSines", "minSineDur", "freqDevOffset", "freqDevSlope", "stocf", "M", "N" };
    if (id == "harmonic" || id == "hpr") return { "t", "minf0", "maxf0", "nH", "f0et", "harmDevSlope", "minSineDur", "M" };
    if (id == "hps") return { "t", "minf0", "maxf0", "nH", "f0et", "harmDevSlope", "minSineDur", "stocf" };
    return {};
}

} // namespace sms
