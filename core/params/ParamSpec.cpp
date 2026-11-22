#include "ParamSpec.h"
#include "../dsp/Windows.h"
#include <algorithm>
#include <cmath>

namespace sms {

const ParamSpec* ParameterSchema::find (const std::string& id) const
{
    for (auto& s : specs) if (s.id == id) return &s;
    return nullptr;
}

ParamValues ParameterSchema::defaults() const
{
    ParamValues v;
    for (auto& s : specs) v[s.id] = s.def;
    return v;
}

int nextPow2 (int v)
{
    int p = 1;
    while (p < v) p <<= 1;
    return p;
}

static double get (const ParamValues& v, const char* id, double fallback)
{
    auto it = v.find (id);
    return it == v.end() ? fallback : it->second;
}

static int largestOddAtMost (int v) { return (v % 2 == 0) ? v - 1 : v; }

Range ConstraintSolver::dynamicRange (const ParameterSchema& schema, const ParamValues& v,
                                      const ParamSpec& s, const ConstraintContext& ctx)
{
    Range r { s.hardMin, s.hardMax };
    const double nyq = ctx.fs / 2.0;
    const auto& id = s.id;
    const bool hasM = schema.has ("M");
    if (id == "M")
    {
        // rule 11: M <= file length; rule 2 handled by "N follows M" (N max bounds M)
        double mx = s.hardMax;
        if (auto* n = schema.find ("N")) mx = std::min (mx, n->hardMax);
        if (ctx.numSamples > 0) mx = std::min (mx, (double) ctx.numSamples);
        if (s.quant == Quantizer::Odd) mx = largestOddAtMost ((int) mx);
        r.max = std::max (r.min, mx);
    }
    else if (id == "N")
    {
        // rule 1 + rule 2: N >= nextPow2(M)
        if (hasM) r.min = std::max (r.min, (double) nextPow2 ((int) get (v, "M", s.hardMin)));
        r.max = std::max (r.min, r.max);
    }
    else if (id == "H")
    {
        // rule 5 (hard part): 0 < H; keep H <= M (or N when there is no M)
        double lim = hasM ? get (v, "M", s.hardMax) : get (v, "N", s.hardMax);
        r.max = std::max (r.min, std::min (r.max, lim));
    }
    else if (id == "minf0")
    {
        // rule 6: minf0 < maxf0
        r.max = std::min (r.max, get (v, "maxf0", r.max) - 1);
        r.max = std::max (r.min, r.max);
    }
    else if (id == "maxf0")
    {
        // rules 6 + 7: minf0 < maxf0 < fs/2
        r.min = std::max (r.min, get (v, "minf0", r.min) + 1);
        r.max = std::min (r.max, std::ceil (nyq) - 1);
        r.max = std::max (r.min, r.max);
    }
    else if (id == "stocf")
    {
        // rule 9: stocf <= 1 and (Nstoc/2+1)*stocf >= 3
        // SPS/HPS: N_stoc = 2H = 256 -> stocf >= 0.0233; Stochastic tab: N from the panel
        const double nStoc = schema.has ("M") ? 2.0 * 128 : get (v, "N", 512);
        const double minStocf = 3.0 / (nStoc / 2.0 + 1.0);
        r.min = std::max (r.min, std::ceil (minStocf * 10000.0) / 10000.0);
        r.max = std::min (r.max, 1.0);
    }
    return r;
}

double ConstraintSolver::snap (const ParamSpec& s, double value, const Range& r)
{
    if (! std::isfinite (value)) value = s.def;
    double v = std::clamp (value, r.min, r.max);
    switch (s.type)
    {
        case ParamType::Bool:   return v >= 0.5 ? 1.0 : 0.0;
        case ParamType::Choice: return std::clamp (std::round (v), 0.0, (double) std::max<size_t> (1, s.choices.size()) - 1);
        default: break;
    }
    if (s.quant == Quantizer::Pow2)
    {
        double e = std::round (std::log2 (std::max (1.0, v)));
        v = std::pow (2.0, e);
        while (v < r.min) v *= 2;
        while (v > r.max && v / 2 >= r.min) v /= 2;
        return v;
    }
    if (s.quant == Quantizer::Odd)
    {
        long n = std::lround (v);
        if (n % 2 == 0) n += (v >= (double) n) ? 1 : -1;
        if (n > (long) r.max) n -= 2;
        if (n < (long) r.min) n += 2;
        return (double) n;
    }
    if (s.type == ParamType::Int) v = std::round (v);
    else if (s.step > 0) v = std::round ((v - s.hardMin) / s.step) * s.step + s.hardMin;
    return std::clamp (v, r.min, r.max);
}

void ConstraintSolver::solve (const ParameterSchema& schema, ParamValues& v, const ConstraintContext& ctx,
                              const std::string& changedId)
{
    // fill missing values
    for (auto& s : schema.specs)
        if (v.find (s.id) == v.end()) v[s.id] = s.def;

    // f0 pair first (rule 6): the moved one pushes the other
    if (schema.has ("minf0") && schema.has ("maxf0"))
    {
        auto* sMin = schema.find ("minf0");
        auto* sMax = schema.find ("maxf0");
        double nyqMax = std::ceil (ctx.fs / 2.0) - 1;
        double mx = std::clamp (std::round (v["maxf0"]), sMin->hardMin + 1, std::min (sMax->hardMax, nyqMax));
        double mn = std::clamp (std::round (v["minf0"]), sMin->hardMin, sMin->hardMax);
        if (mn >= mx)
        {
            if (changedId == "minf0") mx = std::min (mn + 1, std::min (sMax->hardMax, nyqMax));
            else mn = mx - 1;
            if (mn >= mx) mn = mx - 1;
        }
        v["minf0"] = mn;
        v["maxf0"] = mx;
    }

    static const char* order[] = { "window", "M", "N", "H", "stocf" };
    std::vector<const ParamSpec*> ordered;
    for (auto id : order) if (auto* s = schema.find (id)) ordered.push_back (s);
    for (auto& s : schema.specs)
        if (std::find (ordered.begin(), ordered.end(), &s) == ordered.end()) ordered.push_back (&s);

    for (auto* s : ordered)
    {
        if (s->id == "N" && changedId == "M")
        {
            // "N follows M": raise N to the next power of two if M outgrew it
            const int need = nextPow2 ((int) v["M"]);
            if (v["N"] < need) v["N"] = need;
        }
        auto r = dynamicRange (schema, v, *s, ctx);
        v[s->id] = snap (*s, v[s->id], r);
    }
}

std::vector<ParamWarning> ConstraintSolver::softWarnings (const ParameterSchema& schema, const ParamValues& v,
                                                          const ConstraintContext& ctx)
{
    std::vector<ParamWarning> w;
    dsp::WindowType wt = dsp::WindowType::hamming;
    if (auto* ws = schema.find ("window"))
    {
        int idx = (int) get (v, "window", ws->def);
        if (idx >= 0 && idx < (int) ws->choices.size()) dsp::windowFromName (ws->choices[(size_t) idx], wt);
    }
    const int Bs = dsp::windowMainLobeBins (wt);
    // rule 4
    if (schema.has ("M") && schema.has ("minf0"))
    {
        const double need = Bs * ctx.fs / std::max (1.0, get (v, "minf0", 100));
        if (get (v, "M", 0) < need)
            w.push_back ({ "M", "M < Bs*fs/minf0 (" + std::to_string ((int) std::ceil (need)) + "): harmonics may not be resolved" });
    }
    // rule 5 (STFT: window M; Stochastic: hann window of size N, Bs = 4)
    if (schema.has ("H") && (schema.has ("M") || schema.has ("N")))
    {
        const bool stft = schema.has ("M");
        const double lim = stft ? get (v, "M", 0) / (Bs / 2.0) : get (v, "N", 0) / 2.0;
        if (get (v, "H", 0) > lim)
            w.push_back ({ "H", std::string (stft ? "H > M/(Bs/2) (" : "H > N/2 (") + std::to_string ((int) lim) + "): windows do not overlap enough" });
    }
    // rule 8
    if (schema.has ("nH") && schema.has ("minf0"))
    {
        const double lim = std::floor ((ctx.fs / 2.0) / std::max (1.0, get (v, "minf0", 100)));
        if (get (v, "nH", 0) > lim)
            w.push_back ({ "nH", "nH > (fs/2)/minf0 (" + std::to_string ((int) lim) + ")" });
    }
    return w;
}

std::string ConstraintSolver::validate (const ParameterSchema& schema, const ParamValues& v, const ConstraintContext& ctx)
{
    for (auto& s : schema.specs)
    {
        auto it = v.find (s.id);
        if (it == v.end()) return "missing parameter " + s.id;
        auto r = dynamicRange (schema, v, s, ctx);
        if (it->second < r.min - 1e-9 || it->second > r.max + 1e-9) return "parameter " + s.id + " out of range";
    }
    if (schema.has ("N"))
    {
        int N = (int) get (v, "N", 0);
        if (N <= 0 || (N & (N - 1)) != 0) return "N is not a power of 2";
        if (schema.has ("M") && get (v, "M", 0) > N) return "M > N";
    }
    return {};
}

} // namespace sms
