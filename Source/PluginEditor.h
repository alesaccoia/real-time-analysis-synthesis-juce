#pragma once

#include "PluginProcessor.h"
#include "ui/MixPanel.h"
#include "ui/ParamPanel.h"
#include "ui/SpectrogramView.h"
#include "ui/CaptureWindow.h"

//==============================================================================
class AudioPluginAudioProcessorEditor final : public juce::AudioProcessorEditor,
                                              public juce::FileDragAndDropTarget,
                                              private juce::ChangeListener,
                                              private juce::Timer
{
public:
    explicit AudioPluginAudioProcessorEditor (AudioPluginAudioProcessor&);
    ~AudioPluginAudioProcessorEditor() override;

    void paint (juce::Graphics&) override;
    void resized() override;
    bool isInterestedInFileDrag (const juce::StringArray& files) override;
    void filesDropped (const juce::StringArray& files, int x, int y) override;

    // Pulls the latest state from the processor (also used by the snapshot mode)
    void syncFromProcessor (bool animate);
    // Writes one PNG per implemented model (Standalone `--snapshot <dir>`)
    void runSnapshots (const juce::File& dir);
    // Standalone `--selftest <log>`: exercises the asynchronous render path end to end
    void runSelfTest (const juce::File& log);
    // Standalone `--stress <log> <seconds>`: random parameter/model changes, logs memory use
    void runStress (const juce::File& log, int seconds);

private:
    void changeListenerCallback (juce::ChangeBroadcaster*) override;
    void timerCallback() override;
    void updateDisplaySettings();
    void showLearnMenu (const std::string& id, juce::Component& src);
    void showMidiMenu();
    void layoutTopBar (juce::Rectangle<int> b);
    void openCapture();

    AudioPluginAudioProcessor& proc;
    juce::TooltipWindow tooltips { this, 500 };
    juce::OwnedArray<juce::TextButton> modelTabs;
    juce::Label fileLabel;
    juce::TextButton browseButton { "Browse..." }, exampleButton { "Load example" }, midiButton { "MIDI" },
                     resetParamsButton { "Reset params" };
    juce::ComboBox backendBox;
    juce::ComboBox bgBox, maxFreqBox, cmapBox;
    juce::Slider dbMin { juce::Slider::LinearHorizontal, juce::Slider::TextBoxRight };
    juce::ToggleButton autoDb { "auto dB" }, whiteTracks { "white tracks" }, sweepToggle { "sweep" };
    ParamPanel paramPanel;
    juce::Viewport paramViewport;
    WaveformLane waveLane;
    SpectrogramView specView;
    MixPanel mixPanel;
    juce::Label statusLabel;
    std::unique_ptr<juce::FileChooser> chooser;
    juce::TextButton captureButton { "Capture" };
    juce::OwnedArray<CaptureWindow> captures; // independent windows, closed with the editor
    int captureCount = 0;

    uint64_t shownSerial = 0;
    std::string shownModel, bgModel;
    juce::Label dbLabel { {}, "dB min" };
    DisplaySettings lastSettings;
    int resizeRebuildCountdown = -1;
    double lastTickMs = 0;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (AudioPluginAudioProcessorEditor)
};
