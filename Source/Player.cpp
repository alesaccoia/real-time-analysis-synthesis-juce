#include "Player.h"
#include <cmath>

static std::vector<float> resampleTo (const float* in, int n, double ratioInPerOut, int outLen)
{
    std::vector<float> out ((size_t) outLen, 0.0f);
    if (n <= 0 || outLen <= 0) return out;
    if (std::abs (ratioInPerOut - 1.0) < 1e-12)
    {
        std::copy (in, in + std::min (n, outLen), out.begin());
        return out;
    }
    // pad the input so the interpolator never reads past the end
    std::vector<float> padded ((size_t) n + 16, 0.0f);
    std::copy (in, in + n, padded.begin());
    juce::LagrangeInterpolator interp;
    interp.process (ratioInPerOut, padded.data(), out.data(), outLen, (int) padded.size(), 0);
    return out;
}

std::unique_ptr<PlaybackData> makePlaybackData (std::shared_ptr<const sms::RenderResult> r,
                                                std::shared_ptr<const std::vector<double>> dry,
                                                double fileFs, double deviceFs, uint64_t fileId)
{
    auto d = std::make_unique<PlaybackData>();
    d->deviceFs = deviceFs;
    d->fileId = fileId;
    d->result = r;
    const int n = dry ? (int) dry->size() : 0;
    const double ratio = fileFs / deviceFs;
    d->length = std::max (1, (int) std::lround (n / ratio));
    std::vector<float> df ((size_t) n);
    for (int i = 0; i < n; ++i) df[(size_t) i] = (float) (*dry)[(size_t) i];
    d->dry = resampleTo (df.data(), n, ratio, d->length);
    if (r)
    {
        auto put = [&] (sms::Component c, MixSlot s) {
            auto it = r->components.find (c);
            if (it != r->components.end() && it->second)
                d->comps[(size_t) s] = resampleTo (it->second->data(), (int) it->second->size(), ratio, d->length);
        };
        put (sms::Component::sines, MixSlot::sines);
        put (sms::Component::residual, MixSlot::residual);
        put (sms::Component::stochastic, MixSlot::stochastic);
        put (sms::Component::output, MixSlot::output);
    }
    return d;
}

Player::Player()
{
    owned.reserve (128);
}

Player::~Player()
{
    // audio has stopped by now (processor destructor)
    pending.store (nullptr);
}

void Player::publish (std::unique_ptr<PlaybackData> d)
{
    lastPublished = d.get();
    PlaybackData* raw = d.get();
    owned.push_back (std::move (d));
    PlaybackData* old = pending.exchange (raw);
    if (old != nullptr)
    {
        // never seen by the audio thread -> safe to free here
        for (auto it = owned.begin(); it != owned.end(); ++it)
            if (it->get() == old) { owned.erase (it); break; }
    }
}

void Player::retire (PlaybackData* d)
{
    if (d == nullptr) return;
    int s1, n1, s2, n2;
    retireFifo.prepareToWrite (1, s1, n1, s2, n2);
    if (n1 > 0) retireBuf[(size_t) s1] = d;
    else if (n2 > 0) retireBuf[(size_t) s2] = d;
    retireFifo.finishedWrite (n1 + n2);
    // if the FIFO is full the object simply stays in `owned` until shutdown (no free on audio thread)
}

void Player::collectGarbage()
{
    int s1, n1, s2, n2;
    const int ready = retireFifo.getNumReady();
    retireFifo.prepareToRead (ready, s1, n1, s2, n2);
    auto drop = [&] (PlaybackData* p) {
        for (auto it = owned.begin(); it != owned.end(); ++it)
            if (it->get() == p) { owned.erase (it); break; }
    };
    for (int i = 0; i < n1; ++i) drop (retireBuf[(size_t) (s1 + i)]);
    for (int i = 0; i < n2; ++i) drop (retireBuf[(size_t) (s2 + i)]);
    retireFifo.finishedRead (n1 + n2);
}

void Player::prepare (double sampleRate, int)
{
    fs = sampleRate;
    for (auto& g : gainSm) g.reset (sampleRate, 0.02);
    drySm.reset (sampleRate, 0.02);
    wetSm.reset (sampleRate, 0.02);
    outSm.reset (sampleRate, 0.02);
    fadeLen = std::max (1, (int) (kCrossfadeSeconds * sampleRate));
}

float Player::sampleAt (const PlaybackData& d, int idx, const float* g, float dryG, float wetG) const
{
    if (idx < 0 || idx >= d.length) return 0.0f;
    float wet = 0.0f;
    bool anyComp = false;
    for (int c = 0; c < 3; ++c)
        if (! d.comps[(size_t) c].empty()) { wet += g[c] * d.comps[(size_t) c][(size_t) idx]; anyComp = true; }
    if (! anyComp && ! d.comps[(size_t) MixSlot::output].empty())
        wet = d.comps[(size_t) MixSlot::output][(size_t) idx]; // STFT: single output
    return dryG * d.dry[(size_t) idx] + wetG * wet;
}

void Player::render (float* const* out, int numCh, int numSamples, const MixSettings& mix)
{
    for (int c = 0; c < numCh; ++c) juce::FloatVectorOperations::clear (out[c], numSamples);

    if (PlaybackData* p = pending.exchange (nullptr))
    {
        if (fadingOut != nullptr) retire (fadingOut); // a crossfade was still running: drop the oldest
        fadingOut = current;
        current = p;
        fadePos = 0;
        if (fadingOut == nullptr) fadePos = fadeLen;
        if (current->length > 0) pos = std::fmod (pos * current->deviceFs / std::max (1.0, fadingOut ? fadingOut->deviceFs : current->deviceFs), (double) current->length);
        lengthSec.store (current->length / current->deviceFs);
    }
    const double seek = seekRequest.exchange (-1.0);
    if (seek >= 0 && current) pos = std::fmod (seek * current->deviceFs, (double) std::max (1, current->length));

    if (current == nullptr || ! playing.load()) { meter.store (0.0f); return; }

    // mix gains (solo/mute), equal-power dry/wet, A/B bypass
    bool anySolo = false;
    for (int c = 0; c < 3; ++c) anySolo = anySolo || mix.solo[(size_t) c].load();
    for (int c = 0; c < 3; ++c)
    {
        float g = mix.gain[(size_t) c].load();
        if (mix.mute[(size_t) c].load() || (anySolo && ! mix.solo[(size_t) c].load())) g = 0.0f;
        gainSm[(size_t) c].setTargetValue (g);
    }
    const float dw = juce::jlimit (0.0f, 1.0f, mix.dryWet.load());
    const bool bypass = mix.bypass.load();
    if (mix.difference.load() && ! bypass)
    {
        drySm.setTargetValue (1.0f); // input - resynthesis
        wetSm.setTargetValue (-1.0f);
    }
    else
    {
        drySm.setTargetValue (bypass ? 1.0f : std::cos (dw * juce::MathConstants<float>::halfPi));
        wetSm.setTargetValue (bypass ? 0.0f : std::sin (dw * juce::MathConstants<float>::halfPi));
    }
    outSm.setTargetValue (mix.outputGain.load());

    float peak = 0.0f;
    const int len = current->length;
    for (int i = 0; i < numSamples; ++i)
    {
        float g[3] = { gainSm[0].getNextValue(), gainSm[1].getNextValue(), gainSm[2].getNextValue() };
        const float dryG = drySm.getNextValue(), wetG = wetSm.getNextValue(), og = outSm.getNextValue();
        const int idx = (int) pos;
        float s = sampleAt (*current, idx, g, dryG, wetG);
        if (fadingOut != nullptr && fadePos < fadeLen)
        {
            // ~30 ms equal-power crossfade, same position in the old buffers
            const float a = (float) fadePos / (float) fadeLen;
            const float so = sampleAt (*fadingOut, idx, g, dryG, wetG);
            s = s * std::sin (a * juce::MathConstants<float>::halfPi) + so * std::cos (a * juce::MathConstants<float>::halfPi);
            ++fadePos;
        }
        s *= og;
        for (int c = 0; c < numCh; ++c) out[c][i] = s;
        peak = std::max (peak, std::abs (s));
        pos += 1.0;
        if (pos >= len) pos -= len;
    }
    if (fadingOut != nullptr && fadePos >= fadeLen) { retire (fadingOut); fadingOut = nullptr; }
    positionSec.store (pos / current->deviceFs);
    meter.store (std::max (peak, meter.load() * 0.9f));
}

std::vector<float> renderMixOffline (const PlaybackData& d, const MixSettings& mix)
{
    // same gain logic as Player::render, without smoothing (values are static here)
    bool anySolo = false;
    for (int c = 0; c < 3; ++c) anySolo = anySolo || mix.solo[(size_t) c].load();
    float g[3];
    for (int c = 0; c < 3; ++c)
    {
        g[c] = mix.gain[(size_t) c].load();
        if (mix.mute[(size_t) c].load() || (anySolo && ! mix.solo[(size_t) c].load())) g[c] = 0.0f;
    }
    const float dw = juce::jlimit (0.0f, 1.0f, mix.dryWet.load());
    const bool bypass = mix.bypass.load();
    float dryG, wetG;
    if (mix.difference.load() && ! bypass) { dryG = 1.0f; wetG = -1.0f; }
    else
    {
        dryG = bypass ? 1.0f : std::cos (dw * juce::MathConstants<float>::halfPi);
        wetG = bypass ? 0.0f : std::sin (dw * juce::MathConstants<float>::halfPi);
    }
    const float og = mix.outputGain.load();

    std::vector<float> out ((size_t) std::max (0, d.length), 0.0f);
    bool anyComp = false;
    for (int c = 0; c < 3; ++c) anyComp = anyComp || ! d.comps[(size_t) c].empty();
    const auto& single = d.comps[(size_t) MixSlot::output];
    for (size_t i = 0; i < out.size(); ++i)
    {
        float wet = 0.0f;
        if (anyComp)
        {
            for (int c = 0; c < 3; ++c)
                if (! d.comps[(size_t) c].empty()) wet += g[c] * d.comps[(size_t) c][i];
        }
        else if (! single.empty()) wet = single[i]; // STFT: single output
        const float dry = i < d.dry.size() ? d.dry[i] : 0.0f;
        out[i] = og * (dryG * dry + wetG * wet);
    }
    return out;
}
