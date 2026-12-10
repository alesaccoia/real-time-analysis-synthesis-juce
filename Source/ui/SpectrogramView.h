#pragma once
#include <juce_gui_basics/juce_gui_basics.h>
#include "SpectrogramImage.h"

// Horizontal insets of the time axis, shared by SpectrogramView and WaveformLane so
// that their play cursors line up.
inline constexpr int kPlotInsetLeft = 52, kPlotInsetRight = 6;

inline juce::Rectangle<int> trimToTimeAxis (juce::Rectangle<int> bounds)
{
    return bounds.withTrimmedLeft (kPlotInsetLeft).withTrimmedRight (kPlotInsetRight);
}

// Draws the composite image, frequency/time axes, the play cursor and the update sweep.
class SpectrogramView : public juce::Component
{
public:
    SpectrogramView();
    void setImage (const juce::Image& img, double durationSeconds, double maxFreqHz, bool animateSweep, double cursorSeconds);
    void setCursor (double seconds) { cursor = seconds; }
    void setMessage (const juce::String& m) { message = m; repaint(); }
    void advanceSweep (double dtMs);
    bool sweepActive() const { return sweeping; }
    juce::Rectangle<int> plotArea() const;
    double sweepLapMs = 600.0;
    bool sweepEnabled = true;
    std::function<void (double)> onSeek; // click on the plot -> seek (seconds)

    void paint (juce::Graphics&) override;
    void mouseDown (const juce::MouseEvent&) override;

private:
    juce::Image current, previous;
    double duration = 1.0, maxFreq = 5000.0, cursor = 0.0;
    bool sweeping = false;
    double sweepStart = 0.0, sweepProgress = 0.0; // start fraction, progress 0..1 of one lap
    juce::String message;
};

// Input and output waveforms (small lanes) + cursor.
class WaveformLane : public juce::Component
{
public:
    void setData (const std::vector<float>* in, const std::vector<float>* out, double durationSeconds);
    void setCursor (double s) { cursor = s; }
    void paint (juce::Graphics&) override;
    void resized() override { rebuild(); }
    std::function<void (double)> onSeek;
    void mouseDown (const juce::MouseEvent&) override;
    juce::Rectangle<int> plotArea() const { return trimToTimeAxis (getLocalBounds()); }

private:
    void rebuild();
    std::vector<float> inData, outData;
    std::vector<std::pair<float, float>> inPeaks, outPeaks;
    double duration = 1.0, cursor = 0.0;
};
