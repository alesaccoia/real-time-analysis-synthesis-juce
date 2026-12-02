#include "CaptureWindow.h"
#include "../PluginProcessor.h"

static juce::String modelLabel (const std::string& id)
{
    static const std::map<std::string, const char*> names {
        { "stft", "STFT" }, { "sine", "Sine" }, { "harmonic", "Harmonic" }, { "stochastic", "Stochastic" },
        { "spr", "SPR" }, { "sps", "SPS" }, { "hpr", "HPR" }, { "hps", "HPS" }
    };
    auto it = names.find (id);
    return it != names.end() ? juce::String (it->second) : juce::String (id);
}

//==============================================================================
class CaptureWindow::Content final : public juce::Component, private juce::Timer
{
public:
    Content (AudioPluginAudioProcessor& p, juce::Image img, double durationSeconds, double maxFreqHz,
             std::shared_ptr<const std::vector<float>> audioBuf, double audioFs,
             const juce::String& headline, const juce::String& paramsLine)
        : proc (p), audio (std::move (audioBuf)), fs (audioFs), duration (durationSeconds)
    {
        view.sweepEnabled = false;
        view.setImage (img, durationSeconds, maxFreqHz, false, 0.0);
        view.setCursor (0.0);
        view.onSeek = [this] (double s) { proc.startPreview (audio, fs, s); }; // click: play from there
        addAndMakeVisible (view);

        playButton.setClickingTogglesState (false);
        playButton.setColour (juce::TextButton::buttonColourId, juce::Colour (0xff3d6fb6));
        playButton.setTooltip ("Play the resynthesis captured with this spectrogram (the main loop pauses meanwhile)");
        playButton.onClick = [this] {
            if (proc.isPreviewing (audio.get())) proc.stopPreview();
            else proc.startPreview (audio, fs, 0.0);
        };
        addAndMakeVisible (playButton);

        for (auto* l : { &headLabel, &paramLabel })
        {
            l->setColour (juce::Label::textColourId, juce::Colours::white);
            l->setMinimumHorizontalScale (0.6f);
            addAndMakeVisible (l);
        }
        headLabel.setFont (juce::FontOptions (13.0f, juce::Font::bold));
        headLabel.setText (headline, juce::dontSendNotification);
        paramLabel.setFont (juce::FontOptions (12.0f));
        paramLabel.setColour (juce::Label::textColourId, juce::Colours::lightgrey);
        paramLabel.setText (paramsLine, juce::dontSendNotification);
        paramLabel.setTooltip (paramsLine);

        startTimerHz (30);
    }

    ~Content() override
    {
        if (proc.isPreviewing (audio.get())) proc.stopPreview();
    }

    void paint (juce::Graphics& g) override { g.fillAll (juce::Colour (0xff181820)); }

    void resized() override
    {
        auto b = getLocalBounds();
        auto top = b.removeFromTop (40).reduced (6, 5);
        playButton.setBounds (top.removeFromLeft (80));
        top.removeFromLeft (8);
        headLabel.setBounds (top);
        paramLabel.setBounds (b.removeFromBottom (22).reduced (6, 0));
        view.setBounds (b);
    }

private:
    void timerCallback() override
    {
        const bool playing = proc.isPreviewing (audio.get());
        playButton.setButtonText (playing ? "Stop" : "Play");
        view.setCursor (playing ? proc.previewPositionSeconds() : 0.0);
        view.repaint();
    }

    AudioPluginAudioProcessor& proc;
    std::shared_ptr<const std::vector<float>> audio;
    double fs, duration;
    SpectrogramView view;
    juce::TextButton playButton { "Play" };
    juce::Label headLabel, paramLabel;
};

//==============================================================================
std::unique_ptr<CaptureWindow> CaptureWindow::create (AudioPluginAudioProcessor& proc, int number,
                                                      juce::Rectangle<int> plotSize)
{
    auto r = proc.getResult();
    const auto* pd = proc.getPlayer().currentForUi();
    if (r == nullptr || pd == nullptr || pd->length <= 0) return nullptr;

    // frozen copies: image with the current display settings, audio with the current mix
    const auto settings = proc.getDisplaySettings();
    juce::Image img = proc.rebuildImage (settings);
    auto audio = std::make_shared<const std::vector<float>> (renderMixOffline (*pd, proc.getMix()));

    const auto& file = proc.getAudio().name;
    const auto bg = resolveBackground (*r, settings.background);
    juce::String headline;
    headline << "#" << number << "   " << modelLabel (proc.getModelId())
             << (proc.getBackend() == "essentia" ? " (Essentia)" : "")
             << "   " << file << "   [" << juce::String (bg) << "]   "
             << juce::Time::getCurrentTime().toString (false, true, true, true);
    juce::String params;
    for (const auto& [id, v] : r->params)
        params << id << "=" << (std::abs (v - std::round (v)) < 1e-9 ? juce::String ((int) std::lround (v)) : juce::String (v, 3)) << "   ";

    auto* content = new Content (proc, img, r->numSamples / r->fs, effectiveMaxFreq (*r, settings),
                                 std::move (audio), pd->deviceFs, headline, params.trim());
    const int w = juce::jlimit (480, 1400, plotSize.getWidth() + 60);
    const int h = juce::jlimit (300, 900, plotSize.getHeight() + 90);
    content->setSize (w, h);

    std::unique_ptr<CaptureWindow> win (new CaptureWindow ("Capture " + juce::String (number) + " - "
                                                               + modelLabel (proc.getModelId()) + " - " + file,
                                                           content));
    return win;
}

CaptureWindow::CaptureWindow (const juce::String& title, Content* content)
    : DocumentWindow (title, juce::Colour (0xff181820), juce::DocumentWindow::allButtons)
{
    setUsingNativeTitleBar (true);
    setContentOwned (content, true);
    setResizable (true, false);
    setResizeLimits (420, 260, 3000, 2000);
}

CaptureWindow::~CaptureWindow() = default;

void CaptureWindow::closeButtonPressed()
{
    if (onClose) onClose (this);
}
