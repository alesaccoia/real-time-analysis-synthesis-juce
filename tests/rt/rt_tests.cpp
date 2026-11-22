// Real-time safety + mix behaviour tests for the Player (SPEC sections 8, 9, 12).
// A global operator new counts allocations made while the "audio" code runs.
#include "../../Source/Player.h"
#include <atomic>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <new>

static std::atomic<bool> gCount { false };
static std::atomic<long> gAllocs { 0 };

void* operator new (std::size_t n)
{
    if (gCount.load (std::memory_order_relaxed)) gAllocs.fetch_add (1);
    if (void* p = std::malloc (n ? n : 1)) return p;
    throw std::bad_alloc();
}
void operator delete (void* p) noexcept { if (gCount.load (std::memory_order_relaxed)) gAllocs.fetch_add (1); std::free (p); }
void operator delete (void* p, std::size_t) noexcept { operator delete (p); }
void* operator new[] (std::size_t n) { return operator new (n); }
void operator delete[] (void* p) noexcept { operator delete (p); }
void operator delete[] (void* p, std::size_t) noexcept { operator delete (p); }

static int failures = 0;
#define CHECK(c, msg) do { if (! (c)) { ++failures; std::printf ("FAIL: %s (%s:%d)\n", msg, __FILE__, __LINE__); } else std::printf ("ok   %s\n", msg); } while (0)

static std::shared_ptr<sms::RenderResult> fakeResult (int n, double fs, float sinesAmp, float residAmp, double freq)
{
    auto r = std::make_shared<sms::RenderResult>();
    r->fs = fs; r->numSamples = n;
    auto s = std::make_shared<std::vector<float>> ((size_t) n), q = std::make_shared<std::vector<float>> ((size_t) n);
    for (int i = 0; i < n; ++i)
    {
        (*s)[(size_t) i] = sinesAmp * (float) std::sin (2 * M_PI * freq * i / fs);
        (*q)[(size_t) i] = residAmp * (float) std::sin (2 * M_PI * 3 * freq * i / fs);
    }
    r->components[sms::Component::sines] = s;
    r->components[sms::Component::residual] = q;
    return r;
}

int main()
{
    juce::ScopedNoDenormals nd;
    const double fs = 44100, dev = 48000;
    const int n = 44100, block = 256;
    auto dry = std::make_shared<std::vector<double>> ((size_t) n, 0.0);
    for (int i = 0; i < n; ++i) (*dry)[(size_t) i] = 0.25 * std::sin (2 * M_PI * 220 * i / fs);

    Player player;
    MixSettings mix;
    player.prepare (dev, block);
    player.publish (makePlaybackData (fakeResult (n, fs, 0.5f, 0.2f, 220), dry, fs, dev, 1));
    std::vector<float> L ((size_t) block), R ((size_t) block);
    float* out[2] = { L.data(), R.data() };

    // 1. no allocation / free on the audio path, including result swaps and crossfades
    long allocs = 0;
    float maxStep = 0, maxStepNormal = 0, prev = 0;
    for (int b = 0; b < 2000; ++b)
    {
        if (b % 100 == 50) // a new result arrives (message thread work, not counted)
            player.publish (makePlaybackData (fakeResult (n, fs, 0.5f, 0.2f, 220), dry, fs, dev, 1));
        if (b % 100 == 75) player.collectGarbage();
        gAllocs = 0;
        gCount = true;
        player.render (out, 2, block, mix);
        gCount = false;
        allocs += gAllocs.load();
        // largest sample-to-sample step, separately for blocks around swaps and for normal blocks
        // (the loop seam itself is excluded: it is the file's own discontinuity)
        const double p0 = player.positionSeconds();
        const bool nearSeam = p0 < 0.02 || p0 > 0.98;
        const bool nearSwap = (b % 100) >= 50 && (b % 100) <= 56;
        for (int i = 0; i < block; ++i)
        {
            const float st = std::abs (L[(size_t) i] - prev);
            prev = L[(size_t) i];
            if (b < 5 || nearSeam) continue;
            if (nearSwap) maxStep = std::max (maxStep, st);
            else maxStepNormal = std::max (maxStepNormal, st);
        }
    }
    CHECK (allocs == 0, "no allocations/frees in Player::render (2000 blocks, 20 result swaps)");
    // identical buffers swapped at the same position: no discontinuity. The equal-power crossfade of
    // two identical signals peaks at +3 dB (x1.414), so the slope may grow by that factor, not more.
    std::printf ("     max step: normal %.4f, around swaps %.4f\n", maxStepNormal, maxStep);
    CHECK (maxStep < 1.5f * maxStepNormal, "result swaps are click-free (identical content)");

    // 2. crossfade between different results stays bounded (equal-power, ~30 ms)
    player.publish (makePlaybackData (fakeResult (n, fs, -0.5f, 0.2f, 220), dry, fs, dev, 1)); // polarity flip
    float peak = 0;
    for (int b = 0; b < 20; ++b) { player.render (out, 2, block, mix); for (float v : L) peak = std::max (peak, std::abs (v)); }
    CHECK (peak < 1.0f, "crossfade to a different result does not overshoot");

    // 3. mix: mute sines -> only residual; solo residual; bypass -> dry only
    auto rmsOf = [&] (int blocks) { double s = 0; int c = 0; for (int b = 0; b < blocks; ++b) { player.render (out, 2, block, mix); for (float v : L) { s += v * v; ++c; } } return std::sqrt (s / c); };
    player.publish (makePlaybackData (fakeResult (n, fs, 0.5f, 0.0f, 220), dry, fs, dev, 1));
    rmsOf (20);
    const double full = rmsOf (40);
    mix.mute[0] = true;
    rmsOf (10);
    const double muted = rmsOf (40);
    CHECK (full > 0.3 && muted < 0.01, "mute sines silences a sines-only result");
    mix.mute[0] = false;
    mix.solo[1] = true; // solo residual (silent) -> silence
    rmsOf (10);
    CHECK (rmsOf (40) < 0.01, "solo of a silent component silences the others");
    mix.solo[1] = false;
    mix.bypass = true;
    rmsOf (10);
    const double byp = rmsOf (40);
    CHECK (std::abs (byp - 0.25 / std::sqrt (2.0)) < 0.01, "A/B bypass plays the original");
    mix.bypass = false;
    mix.dryWet = 0.5f;
    rmsOf (10);
    // dry and sines are the same 220 Hz phase-aligned sine: amplitude = cos(pi/4)*0.25 + sin(pi/4)*0.5
    const double expect = (std::cos (M_PI / 4) * 0.25 + std::sin (M_PI / 4) * 0.5) / std::sqrt (2.0);
    CHECK (std::abs (rmsOf (40) - expect) < 0.01, "dry/wet is equal-power");
    mix.dryWet = 1.0f;
    mix.difference = true;
    rmsOf (10);
    CHECK (std::abs (rmsOf (40) - 0.25 / std::sqrt (2.0)) < 0.01, "difference mode plays input - output");
    mix.difference = false;

    // 4. stop -> silence, cursor stays
    player.setPlaying (false);
    player.render (out, 2, block, mix);
    float mx = 0;
    for (float v : L) mx = std::max (mx, std::abs (v));
    CHECK (mx == 0.0f, "stopped player outputs silence");

    std::printf (failures == 0 ? "ALL RT TESTS PASSED\n" : "%d RT TEST(S) FAILED\n", failures);
    return failures == 0 ? 0 : 1;
}
