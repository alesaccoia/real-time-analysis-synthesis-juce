#pragma once
#include <juce_gui_basics/juce_gui_basics.h>
#include "params/ParamSpec.h"

class AudioPluginAudioProcessor;

// Parameter panel generated from the active model's ParameterSchema.
class ParamPanel : public juce::Component
{
public:
    explicit ParamPanel (AudioPluginAudioProcessor& p);
    ~ParamPanel() override;
    void rebuild();  // schema changed (model switch)
    void refresh();  // values / dynamic ranges / warnings changed
    void resized() override;
    void paint (juce::Graphics&) override;
    int preferredHeight() const;
    // right-click on a control (MIDI Learn menu); set by the editor
    std::function<void (const std::string& paramId, juce::Component& source)> onContextMenu;
    void setLearnHighlight (const std::string& id) { if (id != learnId) { learnId = id; refresh(); } }

private:
    struct Row;
    double toSlider (const sms::ParamSpec&, double v) const;
    double fromSlider (const sms::ParamSpec&, double v) const;

    AudioPluginAudioProcessor& proc;
    std::vector<std::unique_ptr<Row>> rows;
    bool updating = false;
    std::string builtFor, learnId;
};
