#include "MixPanel.h"

struct MixPanel::Strip : public juce::MouseListener
{
    juce::Label name;
    juce::Slider gain { juce::Slider::LinearHorizontal, juce::Slider::TextBoxRight };
    juce::TextButton solo { "S" }, mute { "M" };
    std::function<void()> onRightClick;
    void mouseDown (const juce::MouseEvent& e) override { if (e.mods.isPopupMenu() && onRightClick) onRightClick(); }
};

MixPanel::MixPanel (Player& p, MixSettings& m) : player (p), mix (m)
{
    const char* names[] = { "Sines", "Residual", "Stochastic" };
    for (int c = 0; c < 3; ++c)
    {
        auto s = std::make_unique<Strip>();
        s->name.setText (names[c], juce::dontSendNotification);
        s->gain.setRange (0.0, 2.0, 0.01);
        s->gain.setTextBoxStyle (juce::Slider::TextBoxRight, false, 44, 18);
        s->gain.setDoubleClickReturnValue (true, 1.0);
        s->gain.onValueChange = [this, c, sl = &s->gain] { mix.gain[(size_t) c] = (float) sl->getValue(); };
        s->solo.setClickingTogglesState (true);
        s->mute.setClickingTogglesState (true);
        s->solo.setColour (juce::TextButton::buttonOnColourId, juce::Colours::gold.darker());
        s->mute.setColour (juce::TextButton::buttonOnColourId, juce::Colours::red.darker());
        s->solo.onClick = [this, c, b = &s->solo] { mix.solo[(size_t) c] = b->getToggleState(); };
        s->mute.onClick = [this, c, b = &s->mute] { mix.mute[(size_t) c] = b->getToggleState(); };
        const std::string id = "mix.gain" + std::to_string (c);
        s->onRightClick = [this, id, sl = &s->gain] { if (onContextMenu) onContextMenu (id, *sl); };
        s->gain.addMouseListener (s.get(), true);
        addChildComponent (s->name);
        addChildComponent (s->gain);
        addChildComponent (s->solo);
        addChildComponent (s->mute);
        strips.push_back (std::move (s));
    }
    dryWet.setRange (0.0, 1.0, 0.01);
    dryWet.setTextBoxStyle (juce::Slider::TextBoxRight, false, 44, 18);
    dryWet.setDoubleClickReturnValue (true, 1.0);
    dryWet.onValueChange = [this] { mix.dryWet = (float) dryWet.getValue(); };
    dryWet.setTooltip ("0 = original, 1 = resynthesis (equal-power)");
    addAndMakeVisible (dryWet);
    addAndMakeVisible (dryWetLabel);
    abButton.setClickingTogglesState (true);
    abButton.setTooltip ("A/B: instant toggle between the original and the resynthesis");
    abButton.onClick = [this] {
        mix.bypass = abButton.getToggleState();
        abButton.setButtonText (abButton.getToggleState() ? "A/B: original" : "A/B: resynthesis");
    };
    addAndMakeVisible (abButton);
    diffButton.setClickingTogglesState (true);
    diffButton.setColour (juce::TextButton::buttonOnColourId, juce::Colours::darkorange.darker());
    diffButton.setTooltip ("Listen to input - resynthesis: what the model misses");
    diffButton.onClick = [this] { mix.difference = diffButton.getToggleState(); };
    addAndMakeVisible (diffButton);
    playButton.onClick = [this] {
        player.setPlaying (! player.isPlaying());
        playButton.setButtonText (player.isPlaying() ? "Stop" : "Play");
    };
    addAndMakeVisible (playButton);
    addChildComponent (stftNote);
    stftNote.setColour (juce::Label::textColourId, juce::Colours::grey);
    syncFromSettings();
}

MixPanel::~MixPanel() = default;

juce::Slider* MixPanel::sliderFor (const std::string& id)
{
    if (id == "mix.dryWet") return &dryWet;
    for (int c = 0; c < 3; ++c)
        if (id == "mix.gain" + std::to_string (c)) return &strips[(size_t) c]->gain;
    return nullptr;
}

void MixPanel::setComponents (const std::vector<sms::Component>& comps)
{
    visible.clear();
    for (auto c : comps)
    {
        if (c == sms::Component::sines) visible.push_back (0);
        if (c == sms::Component::residual) visible.push_back (1);
        if (c == sms::Component::stochastic) visible.push_back (2);
    }
    for (int c = 0; c < 3; ++c)
    {
        const bool v = std::find (visible.begin(), visible.end(), c) != visible.end();
        auto& s = *strips[(size_t) c];
        s.name.setVisible (v); s.gain.setVisible (v); s.solo.setVisible (v); s.mute.setVisible (v);
    }
    stftNote.setVisible (visible.empty());
    resized();
}

void MixPanel::syncFromSettings()
{
    for (int c = 0; c < 3; ++c)
    {
        auto& s = *strips[(size_t) c];
        s.gain.setValue (mix.gain[(size_t) c].load(), juce::dontSendNotification);
        s.solo.setToggleState (mix.solo[(size_t) c].load(), juce::dontSendNotification);
        s.mute.setToggleState (mix.mute[(size_t) c].load(), juce::dontSendNotification);
    }
    dryWet.setValue (mix.dryWet.load(), juce::dontSendNotification);
    abButton.setToggleState (mix.bypass.load(), juce::dontSendNotification);
    diffButton.setToggleState (mix.difference.load(), juce::dontSendNotification);
    abButton.setButtonText (mix.bypass.load() ? "A/B: original" : "A/B: resynthesis");
    playButton.setButtonText (player.isPlaying() ? "Stop" : "Play");
}

void MixPanel::updateMeter()
{
    meterValue = player.meterLevel();
    repaint (getLocalBounds().removeFromRight (24));
}

void MixPanel::resized()
{
    auto b = getLocalBounds().reduced (8, 6);
    b.removeFromRight (28); // meter
    auto left = b.removeFromLeft (90);
    playButton.setBounds (left.removeFromTop (34).reduced (2));
    abButton.setBounds (left.removeFromTop (34).reduced (2));
    b.removeFromLeft (10);
    auto diffCol = b.removeFromRight (120);
    diffButton.setBounds (diffCol.withSizeKeepingCentre (116, 30));
    auto dw = b.removeFromRight (260);
    dryWetLabel.setBounds (dw.removeFromTop (20));
    dryWet.setBounds (dw.removeFromTop (26));
    b.removeFromRight (10);
    stftNote.setBounds (b.removeFromTop (24));
    const int n = juce::jmax (1, (int) visible.size());
    const int stripW = juce::jmin (330, b.getWidth() / n);
    for (int c : visible)
    {
        auto col = b.removeFromLeft (stripW).reduced (4, 0);
        auto& s = *strips[(size_t) c];
        s.name.setBounds (col.removeFromTop (20));
        auto row = col.removeFromTop (26);
        s.mute.setBounds (row.removeFromRight (28));
        s.solo.setBounds (row.removeFromRight (28));
        s.gain.setBounds (row);
    }
}

void MixPanel::paint (juce::Graphics& g)
{
    g.fillAll (juce::Colour (0xff1e1e26));
    auto m = getLocalBounds().removeFromRight (24).reduced (6, 8);
    g.setColour (juce::Colours::black);
    g.fillRect (m);
    const float db = juce::Decibels::gainToDecibels (meterValue, -60.0f);
    const float frac = juce::jlimit (0.0f, 1.0f, (db + 60.0f) / 60.0f);
    auto fill = m.toFloat().withTrimmedTop (m.getHeight() * (1.0f - frac));
    g.setColour (db > -1.0f ? juce::Colours::red : db > -9.0f ? juce::Colours::yellow : juce::Colours::limegreen);
    g.fillRect (fill);
}
