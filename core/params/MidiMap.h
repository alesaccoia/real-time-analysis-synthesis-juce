#pragma once
// MIDI Learn mapping logic (SPEC section 11), independent of JUCE so it can be unit tested.
#include "ParamSpec.h"
#include <string>
#include <vector>

namespace sms {

enum class CcMode { Absolute = 0, Relative64 = 1, RelativeTwos = 2 };
const char* ccModeName (CcMode);

// target: "param:<id>" (parameter of the active model), "slot:<1..8>" (the k-th most important
// analysis parameter of the active model: MiniLab knob profile), "mix.gain0|1|2", "mix.dryWet".
struct MidiMapping
{
    int channel = 0; // 1..16, 0 = any
    int cc = 0;
    std::string target;
    CcMode mode = CcMode::Absolute;
};

class MidiMap
{
public:
    std::vector<MidiMapping> mappings;

    void startLearn (const std::string& target, CcMode mode) { learnTarget = target; learnMode = mode; }
    void cancelLearn() { learnTarget.clear(); }
    bool isLearning() const { return ! learnTarget.empty(); }
    const std::string& learningTarget() const { return learnTarget; }
    // If learning: binds (channel, cc) to the learn target (replacing older bindings of that
    // target or that controller) and returns true.
    bool handleLearn (int channel, int cc);
    std::vector<MidiMapping> find (int channel, int cc) const;
    const MidiMapping* forTarget (const std::string& target) const;
    void removeTarget (const std::string& target);

    std::string serialize() const;
    void deserialize (const std::string& text);

    // New parameter value for a CC message. `current` and the result are in the parameter's own
    // domain; the caller snaps the result through the ConstraintSolver.
    static double applyCc (const ParamSpec& spec, const Range& range, double current, int value, CcMode mode);
    // Signed step count of a relative encoder message.
    static int relativeDelta (int value, CcMode mode);

private:
    std::string learnTarget;
    CcMode learnMode = CcMode::Absolute;
};

// The 8 most important analysis parameters of each model, in knob order (MiniLab profile).
std::vector<std::string> importantParams (const std::string& modelId);

} // namespace sms
