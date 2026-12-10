#include "SpectrogramView.h"
#include <cmath>

static constexpr int kAxisBottom = 20;

SpectrogramView::SpectrogramView() { setOpaque (true); }

juce::Rectangle<int> SpectrogramView::plotArea() const
{
    return trimToTimeAxis (getLocalBounds()).withTrimmedBottom (kAxisBottom).withTrimmedTop (4);
}

void SpectrogramView::setImage (const juce::Image& img, double dur, double maxF, bool animate, double cursorSeconds)
{
    const bool canSweep = animate && sweepEnabled && current.isValid();
    previous = current;
    current = img;
    duration = juce::jmax (1e-6, dur);
    maxFreq = maxF;
    if (canSweep)
    {
        // SPEC section 8: a sweep line starts at the play cursor and runs one full lap
        sweeping = true;
        sweepStart = std::fmod (cursorSeconds / duration, 1.0);
        sweepProgress = 0.0;
    }
    else sweeping = false;
    repaint();
}

void SpectrogramView::advanceSweep (double dtMs)
{
    if (! sweeping) return;
    sweepProgress += dtMs / juce::jmax (1.0, sweepLapMs);
    if (sweepProgress >= 1.0) { sweeping = false; previous = {}; }
}

void SpectrogramView::paint (juce::Graphics& g)
{
    g.fillAll (juce::Colour (0xff15151c));
    auto area = plotArea();
    if (current.isValid())
    {
        if (sweeping && previous.isValid())
        {
            // old image everywhere, the new one over the region the sweep has passed
            g.drawImage (previous, area.toFloat());
            const double a0 = sweepStart, a1 = sweepStart + sweepProgress; // fractions, may wrap past 1
            auto drawSpan = [&] (double f0, double f1) {
                if (f1 <= f0) return;
                const int x0 = area.getX() + (int) std::floor (f0 * area.getWidth());
                const int x1 = area.getX() + (int) std::ceil (f1 * area.getWidth());
                juce::Graphics::ScopedSaveState ss (g);
                g.reduceClipRegion (juce::Rectangle<int> (x0, area.getY(), x1 - x0, area.getHeight()));
                g.drawImage (current, area.toFloat());
            };
            drawSpan (a0, juce::jmin (1.0, a1));
            if (a1 > 1.0) drawSpan (0.0, a1 - 1.0);
            // soft edge ahead of the line: the new image fades in over ~24 px
            const double edge = 24.0 / juce::jmax (1, area.getWidth());
            for (int k = 0; k < 4; ++k)
            {
                const double e0 = std::fmod (a1 + k * edge / 4, 1.0), e1 = e0 + edge / 4;
                juce::Graphics::ScopedSaveState ss (g);
                const int x0 = area.getX() + (int) std::floor (e0 * area.getWidth());
                const int x1 = area.getX() + (int) std::ceil (juce::jmin (1.0, e1) * area.getWidth());
                g.reduceClipRegion (juce::Rectangle<int> (x0, area.getY(), juce::jmax (0, x1 - x0), area.getHeight()));
                g.setOpacity (0.6f - 0.15f * (float) k);
                g.drawImage (current, area.toFloat());
            }
            const double sf = std::fmod (a1, 1.0);
            const float sx = (float) (area.getX() + sf * area.getWidth());
            g.setColour (juce::Colour (0xffff4fd8)); // distinct sweep colour
            g.fillRect (sx - 1.0f, (float) area.getY(), 3.0f, (float) area.getHeight());
        }
        else
            g.drawImage (current, area.toFloat());
    }

    // axes
    g.setColour (juce::Colours::white.withAlpha (0.75f));
    g.setFont (juce::FontOptions (11.0f));
    const double fStep = maxFreq > 10000 ? 2000 : maxFreq > 4000 ? 1000 : maxFreq > 1500 ? 500 : 100;
    for (double f = 0; f <= maxFreq + 1e-6; f += fStep)
    {
        const int y = area.getBottom() - (int) (f / maxFreq * area.getHeight());
        g.drawHorizontalLine (y, (float) area.getX() - 4, (float) area.getX());
        g.drawText (f >= 1000 ? juce::String (f / 1000.0, 1) + "k" : juce::String ((int) f), 0, y - 7, kPlotInsetLeft - 6, 14, juce::Justification::centredRight);
    }
    g.drawText ("Hz", 2, area.getY(), 30, 14, juce::Justification::left);
    const double tStep = duration > 20 ? 5 : duration > 8 ? 2 : duration > 3 ? 0.5 : 0.25;
    for (double t = 0; t <= duration + 1e-6; t += tStep)
    {
        const int x = area.getX() + (int) (t / duration * area.getWidth());
        g.drawVerticalLine (x, (float) area.getBottom(), (float) area.getBottom() + 4);
        g.drawText (juce::String (t, 2) + "s", x - 30, area.getBottom() + 4, 60, 14, juce::Justification::centred);
    }

    // play cursor
    const float cx = (float) (area.getX() + std::fmod (cursor / duration, 1.0) * area.getWidth());
    g.setColour (juce::Colours::white);
    g.drawLine (cx, (float) area.getY(), cx, (float) area.getBottom(), 1.5f);

    if (message.isNotEmpty())
    {
        g.setColour (juce::Colours::white);
        g.setFont (juce::FontOptions (15.0f));
        g.drawFittedText (message, area.reduced (20), juce::Justification::centred, 3);
    }
}

void SpectrogramView::mouseDown (const juce::MouseEvent& e)
{
    auto a = plotArea();
    if (onSeek && a.contains (e.getPosition()))
        onSeek ((double) (e.x - a.getX()) / a.getWidth() * duration);
}

//==============================================================================
void WaveformLane::setData (const std::vector<float>* in, const std::vector<float>* out, double dur)
{
    inData = in ? *in : std::vector<float>();
    outData = out ? *out : std::vector<float>();
    duration = juce::jmax (1e-6, dur);
    rebuild();
    repaint();
}

void WaveformLane::rebuild()
{
    const int w = juce::jmax (1, plotArea().getWidth());
    auto peaks = [w] (const std::vector<float>& d) {
        std::vector<std::pair<float, float>> p ((size_t) w, { 0.0f, 0.0f });
        if (d.empty()) return p;
        for (int x = 0; x < w; ++x)
        {
            const size_t a = (size_t) ((double) x / w * d.size()), b = juce::jmax (a + 1, (size_t) ((double) (x + 1) / w * d.size()));
            float lo = 0, hi = 0;
            for (size_t i = a; i < juce::jmin (b, d.size()); ++i) { lo = juce::jmin (lo, d[i]); hi = juce::jmax (hi, d[i]); }
            p[(size_t) x] = { lo, hi };
        }
        return p;
    };
    inPeaks = peaks (inData);
    outPeaks = peaks (outData);
}

void WaveformLane::paint (juce::Graphics& g)
{
    g.fillAll (juce::Colour (0xff1b1b23));
    const int h = getHeight() / 2;
    const auto area = plotArea();
    auto lane = [&] (const std::vector<std::pair<float, float>>& p, int y0, juce::Colour c, const char* label) {
        g.setColour (juce::Colours::white.withAlpha (0.6f));
        g.setFont (juce::FontOptions (11.0f));
        g.drawText (label, 4, y0, kPlotInsetLeft - 6, h, juce::Justification::centredLeft);
        g.setColour (c);
        const float mid = y0 + h * 0.5f, amp = h * 0.45f;
        for (size_t x = 0; x < p.size(); ++x)
            g.drawVerticalLine (area.getX() + (int) x, mid - p[x].second * amp, mid - p[x].first * amp + 1.0f);
    };
    lane (inPeaks, 0, juce::Colour (0xff6fa8dc), "input");
    lane (outPeaks, h, juce::Colour (0xff93c47d), "output");
    g.setColour (juce::Colours::white.withAlpha (0.15f));
    g.drawHorizontalLine (h, (float) area.getX(), (float) area.getRight());
    const float cx = (float) (area.getX() + std::fmod (cursor / duration, 1.0) * area.getWidth());
    g.setColour (juce::Colours::white);
    g.drawLine (cx, 0, cx, (float) getHeight(), 1.5f);
}

void WaveformLane::mouseDown (const juce::MouseEvent& e)
{
    const auto a = plotArea();
    if (onSeek && a.contains (e.getPosition()))
        onSeek ((double) (e.x - a.getX()) / a.getWidth() * duration);
}
