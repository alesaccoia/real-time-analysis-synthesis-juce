#include "SpectrogramImage.h"
#include "Colormaps.h"
#include <cmath>

std::string resolveBackground (const sms::RenderResult& r, const std::string& requested)
{
    if (! requested.empty() && r.spectrograms.count (requested)) return requested;
    return r.defaultBackground;
}

double effectiveMaxFreq (const sms::RenderResult& r, const DisplaySettings& s)
{
    return std::min (s.maxFreq, r.fs / 2.0); // SPEC rule 12
}

juce::Image buildSpectrogramImage (const sms::RenderResult& r, const DisplaySettings& s)
{
    const int W = juce::jmax (16, s.width), H = juce::jmax (16, s.height);
    juce::Image img (juce::Image::RGB, W, H, true, juce::SoftwareImageType());
    const auto bgName = resolveBackground (r, s.background);
    auto it = r.spectrograms.find (bgName);
    const double duration = r.numSamples / r.fs;
    const double maxF = effectiveMaxFreq (r, s);
    const uint32_t* lut = s.colormap == 1 ? cmaps::magma : s.colormap == 2 ? cmaps::inferno : s.colormap == 3 ? cmaps::gray : cmaps::viridis;

    if (it != r.spectrograms.end() && it->second && it->second->frames > 0)
    {
        const auto& sp = *it->second;
        float lo = s.dbMin, hi = s.dbMax;
        if (s.autoDb)
        {
            // sms-tools/matplotlib behaviour: colour scale from the data range
            lo = 1e9f; hi = -1e9f;
            const int maxBin = juce::jmin (sp.bins - 1, (int) (maxF / sp.binHz));
            for (int f = 0; f < sp.frames; ++f)
                for (int b = 0; b <= maxBin; ++b) { lo = juce::jmin (lo, sp.frame (f)[b]); hi = juce::jmax (hi, sp.frame (f)[b]); }
            lo = juce::jmax (lo, hi - 200.0f);
        }
        const float range = juce::jmax (1.0f, hi - lo);
        juce::Image::BitmapData bd (img, juce::Image::BitmapData::writeOnly);
        for (int x = 0; x < W; ++x)
        {
            const double t = (x + 0.5) / W * duration;
            int f = (int) std::floor ((t - sp.frameOffsetSeconds) / sp.hopSeconds + 0.5);
            f = juce::jlimit (0, sp.frames - 1, f);
            const float* col = sp.frame (f);
            for (int y = 0; y < H; ++y)
            {
                const double hz = (1.0 - (y + 0.5) / H) * maxF;
                const double bf = hz / sp.binHz;
                const int b0 = juce::jlimit (0, sp.bins - 1, (int) std::floor (bf));
                const int b1 = juce::jmin (sp.bins - 1, b0 + 1);
                const float fr = (float) (bf - b0);
                const float db = col[b0] * (1.0f - fr) + col[b1] * fr;
                int idx = (int) ((db - lo) / range * 255.0f);
                idx = juce::jlimit (0, 255, idx);
                const uint32_t c = lut[idx];
                bd.setPixelColour (x, y, juce::Colour ((juce::uint8) (c >> 16), (juce::uint8) (c >> 8), (juce::uint8) c));
            }
        }
    }
    else
    {
        juce::Graphics g (img);
        g.fillAll (juce::Colour (0xff20202a));
    }

    if (s.showTracks && r.trackFreq && r.trackFreq->rows > 0)
    {
        juce::Graphics g (img);
        g.setColour (s.whiteTracks ? juce::Colours::white : juce::Colours::black);
        const auto& tf = *r.trackFreq;
        const double hop = r.H / r.fs;
        auto xOf = [&] (int f) { return (float) (f * hop / duration * W); };
        auto yOf = [&] (double hz) { return (float) ((1.0 - hz / maxF) * H); };
        juce::Path p;
        for (int k = 0; k < tf.cols; ++k)
        {
            bool down = false;
            for (int f = 0; f < tf.rows; ++f)
            {
                const double hz = tf.at (f, k);
                if (hz > 0 && hz < maxF)
                {
                    if (! down) { p.startNewSubPath (xOf (f), yOf (hz)); down = true; }
                    else p.lineTo (xOf (f), yOf (hz));
                }
                else down = false;
            }
        }
        g.strokePath (p, juce::PathStrokeType (1.2f));
    }
    return img;
}
