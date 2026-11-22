#include "RenderScheduler.h"

RenderScheduler::RenderScheduler() : juce::Thread ("sms render"), alive (std::make_shared<std::atomic<bool>> (true))
{
    startThread (juce::Thread::Priority::normal);
}

RenderScheduler::~RenderScheduler()
{
    alive->store (false);
    stopTimer();
    {
        std::lock_guard<std::mutex> l (mutex);
        if (runningToken) runningToken->cancelled = true;
    }
    signalThreadShouldExit();
    notify();
    stopThread (5000);
}

void RenderScheduler::request (RenderJob job, bool immediate)
{
    if (immediate)
    {
        stopTimer();
        windowJob.reset();
        submit (std::move (job));
        return;
    }
    // coalescing window: the first change opens it, later ones overwrite the snapshot
    const bool open = windowJob != nullptr;
    windowJob = std::make_unique<RenderJob> (std::move (job));
    if (! open) startTimer (coalesceWindowMs);
}

void RenderScheduler::timerCallback()
{
    stopTimer();
    if (windowJob)
    {
        auto j = std::move (*windowJob);
        windowJob.reset();
        submit (std::move (j));
    }
}

void RenderScheduler::submit (RenderJob job)
{
    {
        std::lock_guard<std::mutex> l (mutex);
        pendingJob = std::make_unique<RenderJob> (std::move (job)); // latest wins
        if (runningToken) runningToken->cancelled = true;          // cancel the running job
    }
    notify();
}

RenderOutcome RenderScheduler::execute (const RenderJob& job, sms::CancelToken& token)
{
    RenderOutcome out;
    out.job = job;
    std::lock_guard<std::mutex> l (modelMutex);
    auto& m = models[job.modelId];
    if (! m) m = modelFactory ? modelFactory (job.modelId) : sms::createModel (job.modelId);
    if (! m) { out.error = "model not available: " + job.modelId; return out; }
    try
    {
        out.result = m->render (job.input, job.params, caches[job.modelId], token);
    }
    catch (const sms::RenderCancelled&) { out.error = "cancelled"; }
    catch (const std::exception& e) { out.error = e.what(); }
    catch (...) { out.error = "unknown render error"; }
    return out;
}

RenderOutcome RenderScheduler::renderNow (const RenderJob& job)
{
    sms::CancelToken token;
    auto out = execute (job, token);
    if (out.result && onWorkerDone) onWorkerDone (out);
    return out;
}

void RenderScheduler::run()
{
    while (! threadShouldExit())
    {
        std::unique_ptr<RenderJob> job;
        std::shared_ptr<sms::CancelToken> token;
        {
            std::lock_guard<std::mutex> l (mutex);
            if (pendingJob)
            {
                job = std::move (pendingJob);
                token = std::make_shared<sms::CancelToken>();
                runningToken = token;
            }
        }
        if (! job) { wait (-1); continue; }
        busy = true;
        auto out = execute (*job, *token);
        if (out.result && ! token->isCancelled() && onWorkerDone) onWorkerDone (out);
        busy = false;
        {
            std::lock_guard<std::mutex> l (mutex);
            runningToken.reset();
        }
        if (token->isCancelled() || out.error == "cancelled") continue; // a newer job is pending
        auto flag = alive;
        juce::MessageManager::callAsync ([this, flag, o = std::move (out)]() mutable {
            if (flag->load() && onDone) onDone (std::move (o));
        });
    }
}
