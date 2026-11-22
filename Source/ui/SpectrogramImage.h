#pragma once
// Builds the spectrogram + track composite image (on the render worker or the message thread).
#include <juce_graphics/juce_graphics.h>
#include "models/IModel.h"

struct DisplaySettings
{
    float dbMin = -120.0f, dbMax = 0.0f; // fixed dB range (SPEC section 10)
    bool autoDb = false;                  // "auto (sms-tools behaviour)"
    double maxFreq = 5000.0;              // capped at fs/2
    int colormap = 0;                     // 0 viridis, 1 magma, 2 inferno, 3 gray
    bool whiteTracks = false;             // tracks black (default) or white
    bool showTracks = true;
    std::string background;               // "" = the model default
    int width = 900, height = 420;        // target size in pixels
    bool operator== (const DisplaySettings& o) const
    {
        return juce::exactlyEqual (dbMin, o.dbMin) && juce::exactlyEqual (dbMax, o.dbMax) && autoDb == o.autoDb
            && juce::exactlyEqual (maxFreq, o.maxFreq) && colormap == o.colormap
            && whiteTracks == o.whiteTracks && showTracks == o.showTracks && background == o.background
            && width == o.width && height == o.height;
    }
    bool operator!= (const DisplaySettings& o) const { return ! (*this == o); }
};

// Which background is actually drawn for this result and setting
std::string resolveBackground (const sms::RenderResult& r, const std::string& requested);

// Composite image of `width x height` pixels: time on x (whole file), 0..maxFreq on y.
juce::Image buildSpectrogramImage (const sms::RenderResult& r, const DisplaySettings& s);

// Effective max frequency (<= fs/2)
double effectiveMaxFreq (const sms::RenderResult& r, const DisplaySettings& s);
