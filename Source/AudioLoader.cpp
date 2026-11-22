#include "AudioLoader.h"
#include "BinaryData.h"

namespace audioloader {

struct Formats
{
    Formats() { fm.registerBasicFormats(); }
    juce::AudioFormatManager fm;
};

// shared, reference-counted (no static destruction-order leak)
static juce::AudioFormatManager& formats()
{
    static thread_local juce::SharedResourcePointer<Formats> f;
    return f->fm;
}

LoadedAudio fromReader (juce::AudioFormatReader* reader, const juce::String& name)
{
    LoadedAudio a;
    a.name = name;
    std::unique_ptr<juce::AudioFormatReader> r (reader);
    if (! r) { a.error = "unsupported or unreadable file: " + name; return a; }
    a.fs = r->sampleRate;
    a.channels = (int) r->numChannels;
    juce::int64 n = r->lengthInSamples;
    const juce::int64 maxN = (juce::int64) (kMaxSeconds * a.fs);
    if (n > maxN) { n = maxN; a.truncated = true; }
    if (n < 64 || a.fs < 1000) { a.error = "file too short or invalid sample rate: " + name; return a; }
    juce::AudioBuffer<float> buf ((int) a.channels, (int) n);
    r->read (&buf, 0, (int) n, 0, true, true);
    auto x = std::make_shared<std::vector<double>> ((size_t) n, 0.0);
    for (int c = 0; c < a.channels; ++c)
        for (int i = 0; i < (int) n; ++i) (*x)[(size_t) i] += buf.getSample (c, i);
    if (a.channels > 1)
        for (auto& v : *x) v /= a.channels; // stereo -> mono (sms-tools requires mono)
    a.x = x;
    return a;
}

LoadedAudio fromFile (const juce::File& f)
{
    if (! f.existsAsFile()) { LoadedAudio a; a.error = "file not found: " + f.getFullPathName(); return a; }
    return fromReader (formats().createReaderFor (f), f.getFileName());
}

static juce::String resourceNameFor (const juce::String& fileName)
{
    for (int i = 0; i < BinaryData::namedResourceListSize; ++i)
        if (juce::String (BinaryData::originalFilenames[i]) == fileName) return BinaryData::namedResourceList[i];
    return {};
}

LoadedAudio fromExample (const juce::String& fileName)
{
    const auto res = resourceNameFor (fileName);
    int size = 0;
    const char* data = res.isEmpty() ? nullptr : BinaryData::getNamedResource (res.toRawUTF8(), size);
    if (! data) { LoadedAudio a; a.error = "example not found: " + fileName; return a; }
    auto stream = std::make_unique<juce::MemoryInputStream> (data, (size_t) size, false);
    return fromReader (formats().createReaderFor (std::move (stream)), fileName);
}

juce::StringArray exampleNames()
{
    juce::StringArray s;
    for (int i = 0; i < BinaryData::namedResourceListSize; ++i)
        if (juce::String (BinaryData::originalFilenames[i]).endsWithIgnoreCase (".wav")) s.add (BinaryData::originalFilenames[i]);
    return s;
}

} // namespace audioloader
