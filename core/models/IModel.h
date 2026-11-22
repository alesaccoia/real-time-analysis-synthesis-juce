#pragma once
// Model interface, render result and stage cache (SPEC sections 6 and 7).
#include "../dsp/Matrix.h"
#include "../params/ParamSpec.h"
#include <atomic>
#include <chrono>
#include <cstdint>
#include <map>
#include <memory>
#include <stdexcept>
#include <string>
#include <vector>

namespace sms {

enum class Component { output, sines, residual, stochastic };
const char* componentName (Component);

struct ModelInput
{
    std::shared_ptr<const std::vector<double>> x; // mono, file sample rate
    double fs = 44100;
    uint64_t fileId = 0; // changes whenever the file changes (cache key)
};

// What is drawn behind the tracks. dB values, frames x bins, bins from 0 Hz.
struct SpectrogramData
{
    int frames = 0, bins = 0;
    double fs = 44100;
    double hopSeconds = 0;   // time between frames
    double binHz = 0;        // frequency step between bins
    double frameOffsetSeconds = 0; // time of frame 0 centre
    std::vector<float> db;
    const float* frame (int f) const { return db.data() + (size_t) f * (size_t) bins; }
};

struct RenderStats
{
    std::vector<std::pair<std::string, double>> stageMs; // stage name -> ms (0 when cached)
    double totalMs = 0;
    int frames = 0;
    int maxActiveTracks = 0;
};

struct RenderResult
{
    double fs = 44100;
    int H = 128;
    int numSamples = 0;
    std::shared_ptr<const Matrix> trackFreq, trackMag; // frames x tracks (0 = no track)
    std::map<std::string, std::shared_ptr<const SpectrogramData>> spectrograms; // "input", "output", "residual", "stochastic"
    std::string defaultBackground;
    std::map<Component, std::shared_ptr<const std::vector<float>>> components; // all numSamples long
    RenderStats stats;
    std::vector<ParamWarning> warnings;
    std::string modelId;
    ParamValues params;
};

struct CancelToken
{
    std::atomic<bool> cancelled { false };
    bool isCancelled() const { return cancelled.load (std::memory_order_relaxed); }
};

struct RenderCancelled : std::exception { const char* what() const noexcept override { return "cancelled"; } };

// FNV-1a hash used for stage keys
struct KeyHasher
{
    uint64_t h = 1469598103934665603ull;
    KeyHasher& add (const void* p, size_t n)
    {
        auto* b = (const unsigned char*) p;
        for (size_t i = 0; i < n; ++i) { h ^= b[i]; h *= 1099511628211ull; }
        return *this;
    }
    KeyHasher& add (double v) { return add (&v, sizeof v); }
    KeyHasher& add (uint64_t v) { return add (&v, sizeof v); }
    KeyHasher& add (const std::string& s) { return add (s.data(), s.size()); }
};

// One entry per stage, keyed by a hash of only the parameters that stage depends on.
// Used by one render worker at a time (no locking).
class StageCache
{
public:
    template <typename T>
    std::shared_ptr<const T> get (const std::string& stage, uint64_t key) const
    {
        auto it = entries.find (stage);
        if (it == entries.end() || it->second.key != key) return nullptr;
        return std::static_pointer_cast<const T> (it->second.value);
    }
    template <typename T>
    void put (const std::string& stage, uint64_t key, std::shared_ptr<const T> v)
    {
        entries[stage] = { key, std::static_pointer_cast<const void> (v) };
    }
    void erase (const std::string& stage) { entries.erase (stage); }
    void clear() { entries.clear(); }

private:
    struct Entry { uint64_t key; std::shared_ptr<const void> value; };
    std::map<std::string, Entry> entries;
};

class IModel
{
public:
    virtual ~IModel() = default;
    virtual std::string id() const = 0;          // "stft", "sine", ...
    virtual std::string displayName() const = 0; // "STFT", "Sine", ...
    virtual std::string defaultSound() const = 0;
    virtual const ParameterSchema& schema() const = 0;
    virtual std::vector<Component> components() const = 0;
    // Throws RenderCancelled when cancelled, std::exception on error.
    virtual std::shared_ptr<const RenderResult> render (const ModelInput&, const ParamValues&, StageCache&, CancelToken&) = 0;
};

// Model factory. Available ids: see modelIds().
std::unique_ptr<IModel> createModel (const std::string& id);
std::vector<std::string> modelIds();          // all tabs in UI order
bool isModelImplemented (const std::string& id);

// Helper: time a lambda in ms
template <typename F> double timeMs (F&& f)
{
    auto t0 = std::chrono::steady_clock::now();
    f();
    return std::chrono::duration<double, std::milli> (std::chrono::steady_clock::now() - t0).count();
}

} // namespace sms
