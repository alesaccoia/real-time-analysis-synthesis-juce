#pragma once
#include <juce_gui_basics/juce_gui_basics.h>
#include "../Player.h"
#include "models/IModel.h"

// Component gains + Solo/Mute, Dry/Wet, A/B, Play/Stop, level meter (SPEC section 9).
class MixPanel : public juce::Component
{
public:
    MixPanel (Player& player, MixSettings& mix);
    ~MixPanel() override;
    void setComponents (const std::vector<sms::Component>& comps); // which faders are shown
    void syncFromSettings();
    void updateMeter();
    void resized() override;
    void paint (juce::Graphics&) override;
    // id ("mix.gain0", "mix.dryWet", ...) -> control, for MIDI Learn
    std::function<void (const std::string& id, juce::Component&)> onContextMenu;
    juce::Slider* sliderFor (const std::string& id);

    juce::TextButton playButton { "Stop" };

private:
    struct Strip;
    Player& player;
    MixSettings& mix;
    std::vector<std::unique_ptr<Strip>> strips; // sines, residual, stochastic
    juce::Slider dryWet { juce::Slider::LinearHorizontal, juce::Slider::TextBoxRight };
    juce::Label dryWetLabel { {}, "Dry/Wet" };
    juce::TextButton abButton { "A/B: resynthesis" };
    juce::TextButton diffButton { "input - output" };
    juce::Label stftNote { {}, "STFT: single output" };
    float meterValue = 0.0f;
    std::vector<int> visible;
};
