#pragma once
// Real-time loop player (SPEC sections 8 and 9).
// The audio thread only reads immutable PlaybackData objects that are handed over
// through atomics; it never allocates, locks or frees. Retired buffers go back to
// the message thread through a lock-free FIFO and are deleted there.
#include <juce_audio_basics/juce_audio_basics.h>
#include "models/IModel.h"
#include <array>
#include <atomic>
#include <memory>

enum class MixSlot { sines = 0, residual, stochastic, output, count };

// Immutable once published. Everything already resampled to the device rate.
struct PlaybackData
{
    double deviceFs = 44100;
    int length = 0;
    std::vector<float> dry;
    std::array<std::vector<float>, (size_t) MixSlot::count> comps; // empty = not present
    std::shared_ptr<const sms::RenderResult> result;               // keeps the result alive
    uint64_t fileId = 0;
};

// Builds PlaybackData from a render result + the dry input (file rate -> device rate).
std::unique_ptr<PlaybackData> makePlaybackData (std::shared_ptr<const sms::RenderResult> r,
                                                std::shared_ptr<const std::vector<double>> dry,
                                                double fileFs, double deviceFs, uint64_t fileId);

struct MixSettings
{
    std::array<std::atomic<float>, 3> gain { { 1.0f, 1.0f, 1.0f } }; // sines, residual, stochastic
    std::array<std::atomic<bool>, 3> mute { { false, false, false } };
    std::array<std::atomic<bool>, 3> solo { { false, false, false } };
    std::atomic<float> dryWet { 1.0f };   // 0 = original, 1 = resynthesis
    std::atomic<bool> bypass { false };   // A/B: true = original only
    std::atomic<bool> difference { false }; // listen to input - resynthesis ("what the model misses")
    std::atomic<float> outputGain { 1.0f };
};

// Capture: what the loop would output right now (current mix, gains, dry/wet, bypass,
// difference), rendered once into a mono buffer at d.deviceFs. Message thread only.
std::vector<float> renderMixOffline (const PlaybackData& d, const MixSettings& mix);

class Player
{
public:
    Player();
    ~Player();

    // message thread
    void publish (std::unique_ptr<PlaybackData> d);
    void collectGarbage();                // delete retired buffers (message thread timer)
    const PlaybackData* currentForUi() const { return lastPublished; } // message thread view
    void setPlaying (bool p) { playing.store (p); }
    bool isPlaying() const { return playing.load(); }
    double positionSeconds() const { return positionSec.load(); }
    double lengthSeconds() const { return lengthSec.load(); }
    void seekSeconds (double s) { seekRequest.store (s); }
    float meterLevel() const { return meter.load(); }

    // audio thread
    void prepare (double fs, int maxBlock);
    void render (float* const* out, int numChannels, int numSamples, const MixSettings& mix);

    static constexpr double kCrossfadeSeconds = 0.030;

private:
    float sampleAt (const PlaybackData& d, int idx, const float* gains, float dryG, float wetG) const;
    void retire (PlaybackData* d);

    std::atomic<PlaybackData*> pending { nullptr };
    PlaybackData* current = nullptr;   // audio thread
    PlaybackData* fadingOut = nullptr; // audio thread
    int fadePos = 0, fadeLen = 1;
    double pos = 0;
    juce::AbstractFifo retireFifo { 64 };
    std::array<PlaybackData*, 64> retireBuf {};
    const PlaybackData* lastPublished = nullptr; // message thread bookkeeping only
    std::atomic<bool> playing { true };
    std::atomic<double> positionSec { 0 }, lengthSec { 0 }, seekRequest { -1 };
    std::atomic<float> meter { 0 };
    std::array<juce::SmoothedValue<float>, 3> gainSm;
    juce::SmoothedValue<float> drySm, wetSm, outSm;
    double fs = 44100;
    std::vector<std::unique_ptr<PlaybackData>> owned; // message thread: everything ever published and not yet freed
};
