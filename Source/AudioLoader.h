#pragma once
// File loading: WAV/AIFF/FLAC (+ whatever JUCE's basic formats offer), downmix to mono.
#include <juce_audio_formats/juce_audio_formats.h>
#include <memory>
#include <vector>

struct LoadedAudio
{
    std::shared_ptr<const std::vector<double>> x;
    double fs = 0;
    int channels = 0;
    bool truncated = false;
    juce::String name, error;
};

namespace audioloader {
constexpr double kMaxSeconds = 30.0;
LoadedAudio fromReader (juce::AudioFormatReader* reader, const juce::String& name);
LoadedAudio fromFile (const juce::File& f);
LoadedAudio fromExample (const juce::String& fileName); // embedded BinaryData sound
juce::StringArray exampleNames();
}
