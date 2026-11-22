#pragma once
// Render scheduling (SPEC section 7): threshold + 120 ms coalescing window + latest-wins
// with cancellation. One worker thread owns the models and their stage caches.
#include <juce_events/juce_events.h>
#include <juce_core/juce_core.h>
#include "models/IModel.h"
#include <functional>
#include <map>
#include <memory>
#include <mutex>

struct RenderJob
{
    std::string modelId;
    sms::ParamValues params;
    sms::ModelInput input;
    uint64_t seq = 0;
};

struct RenderOutcome
{
    std::shared_ptr<const sms::RenderResult> result; // null on error
    std::string error;
    RenderJob job;
    std::shared_ptr<void> payload; // filled by onWorkerDone (UI image, playback buffers)
};

class RenderScheduler : private juce::Thread, private juce::Timer
{
public:
    // Called on the WORKER thread right after a successful render (for post-processing such
    // as resampling and image building), then onDone is called on the message thread.
    std::function<void (RenderOutcome&)> onWorkerDone;
    std::function<void (RenderOutcome)> onDone;

    RenderScheduler();
    ~RenderScheduler() override;

    // Message thread. Records the latest snapshot; commits it after the coalescing window.
    void request (RenderJob job, bool immediate = false);
    // Synchronous render on the calling thread (CLI/tests/snapshots). Uses the same caches.
    RenderOutcome renderNow (const RenderJob& job);

    bool isBusy() const { return busy.load(); }
    // Creates the model for a job's modelId (worker thread). Default: sms::createModel.
    std::function<std::unique_ptr<sms::IModel> (const std::string&)> modelFactory;
    int coalesceWindowMs = 120;

private:
    void run() override;
    void timerCallback() override;
    void submit (RenderJob job);
    RenderOutcome execute (const RenderJob& job, sms::CancelToken& token);

    std::mutex mutex;
    std::unique_ptr<RenderJob> pendingJob;         // guarded by mutex
    std::shared_ptr<sms::CancelToken> runningToken; // guarded by mutex
    std::unique_ptr<RenderJob> windowJob;          // message thread: latest snapshot inside the window
    std::mutex modelMutex;                         // guards models/caches (worker vs renderNow)
    std::map<std::string, std::unique_ptr<sms::IModel>> models;
    std::map<std::string, sms::StageCache> caches;
    std::atomic<bool> busy { false };
    std::shared_ptr<std::atomic<bool>> alive;
};
