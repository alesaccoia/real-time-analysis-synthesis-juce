#pragma once
// Parameter description + schema + constraint solver (SPEC section 5).
#include <map>
#include <string>
#include <vector>

namespace sms {

enum class ParamType { Int, Float, Choice, Bool };
enum class Tier { Display, Mix, Analysis };
enum class Quantizer { Linear, Pow2, Odd };

struct ParamSpec
{
    std::string id, label, unit;
    ParamType type = ParamType::Float;
    double def = 0, step = 1, hardMin = 0, hardMax = 1;
    Quantizer quant = Quantizer::Linear;
    std::vector<std::string> choices; // for Choice (value = index)
    Tier tier = Tier::Analysis;
};

using ParamValues = std::map<std::string, double>; // choice -> index

struct Range { double min = 0, max = 1; };

struct ConstraintContext
{
    double fs = 44100;
    int numSamples = 0; // 0 = unknown
};

struct ParamWarning { std::string id, message; };

class ParameterSchema
{
public:
    ParameterSchema() = default;
    explicit ParameterSchema (std::vector<ParamSpec> s) : specs (std::move (s)) {}
    const ParamSpec* find (const std::string& id) const;
    bool has (const std::string& id) const { return find (id) != nullptr; }
    ParamValues defaults() const;
    std::vector<ParamSpec> specs;
};

// Implements the 12 rules of SPEC section 5.
// Evaluation order: fs -> (window, minf0) -> M -> N -> H -> stocf -> f0 bounds.
class ConstraintSolver
{
public:
    // Dynamic range of one parameter given the others (hard limits only).
    static Range dynamicRange (const ParameterSchema&, const ParamValues&, const ParamSpec&, const ConstraintContext&);
    // Quantise (int / pow2 / odd / step) and clamp into the range.
    static double snap (const ParamSpec&, double value, const Range&);
    // Make every value valid. `changedId` (may be empty) is the parameter the user just moved;
    // dependent parameters follow it ("N follows M").
    static void solve (const ParameterSchema&, ParamValues&, const ConstraintContext&, const std::string& changedId = {});
    // Soft limits (rules 4, 5, 8): allowed but shown as warnings.
    static std::vector<ParamWarning> softWarnings (const ParameterSchema&, const ParamValues&, const ConstraintContext&);
    // Hard validation (used as a last line of defence before rendering)
    static std::string validate (const ParameterSchema&, const ParamValues&, const ConstraintContext&);
};

int nextPow2 (int v);

} // namespace sms
