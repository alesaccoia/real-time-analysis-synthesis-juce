#pragma once
// "Capture": a separate window holding a frozen copy of the current spectrogram and of the
// current resynthesis (with the mix as it was at capture time), so two states can be
// compared side by side. The main window is not touched; several captures can be open.
#include <juce_gui_basics/juce_gui_basics.h>
#include "SpectrogramView.h"

class AudioPluginAudioProcessor;

class CaptureWindow final : public juce::DocumentWindow
{
public:
    // Returns nullptr when there is no result to capture yet.
    static std::unique_ptr<CaptureWindow> create (AudioPluginAudioProcessor& proc, int number,
                                                  juce::Rectangle<int> plotSize);
    ~CaptureWindow() override;

    void closeButtonPressed() override;
    std::function<void (CaptureWindow*)> onClose;

private:
    class Content;
    CaptureWindow (const juce::String& title, Content* content);

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (CaptureWindow)
};
