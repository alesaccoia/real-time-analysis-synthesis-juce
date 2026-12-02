#include "PluginProcessor.h"
#include "PluginEditor.h"
#include <cmath>
#if RTAS_WITH_ESSENTIA
 #include "EssentiaModels.h"
#endif

//==============================================================================
AudioPluginAudioProcessor::AudioPluginAudioProcessor()
    : AudioProcessor (BusesProperties().withOutput ("Output", juce::AudioChannelSet::stereo(), true))
{
    for (auto& id : sms::modelIds())
        if (auto m = sms::createModel (id))
        {
            params[id] = m->schema().defaults();
            schemaModels[id] = std::move (m);
        }

    scheduler.onWorkerDone = [this] (RenderOutcome& o) {
        // runs on the render worker: build the image and the playback buffers here
        auto rr = std::make_shared<ReadyResult>();
        rr->result = o.result;
        rr->imageSettings = getDisplaySettings();
        rr->image = buildSpectrogramImage (*o.result, rr->imageSettings);
        rr->playback = makePlaybackData (o.result, o.job.input.x, o.job.input.fs, deviceFs.load(), o.job.input.fileId);
        o.payload = rr;
    };
    scheduler.onDone = [this] (RenderOutcome o) { onRenderDone (std::move (o)); };
    scheduler.modelFactory = [] (const std::string& id) -> std::unique_ptr<sms::IModel> {
       #if RTAS_WITH_ESSENTIA
        if (id.rfind ("essentia:", 0) == 0) return sms::essentia_backend::createModel (id.substr (9));
       #endif
        return sms::createModel (id);
    };

    applyAudio (audioloader::fromExample ("bendir.wav")); // SPEC Milestone A: bendir loads automatically
    startTimerHz (60);
}

AudioPluginAudioProcessor::~AudioPluginAudioProcessor()
{
    stopTimer();
}

//==============================================================================
const juce::String AudioPluginAudioProcessor::getName() const { return JucePlugin_Name; }
bool AudioPluginAudioProcessor::acceptsMidi() const { return true; }
bool AudioPluginAudioProcessor::producesMidi() const { return false; }
bool AudioPluginAudioProcessor::isMidiEffect() const { return false; }
double AudioPluginAudioProcessor::getTailLengthSeconds() const { return 0.0; }
int AudioPluginAudioProcessor::getNumPrograms() { return 1; }
int AudioPluginAudioProcessor::getCurrentProgram() { return 0; }
void AudioPluginAudioProcessor::setCurrentProgram (int) {}
const juce::String AudioPluginAudioProcessor::getProgramName (int) { return {}; }
void AudioPluginAudioProcessor::changeProgramName (int, const juce::String&) {}

void AudioPluginAudioProcessor::prepareToPlay (double sampleRate, int samplesPerBlock)
{
    deviceFs.store (sampleRate);
    player.prepare (sampleRate, samplesPerBlock);
}

void AudioPluginAudioProcessor::releaseResources() {}

bool AudioPluginAudioProcessor::isBusesLayoutSupported (const BusesLayout& layouts) const
{
    // output only (stereo or mono), no input bus (no microphone permission / feedback)
    if (! layouts.inputBuses.isEmpty() && ! layouts.getMainInputChannelSet().isDisabled())
        return false;
    return layouts.getMainOutputChannelSet() == juce::AudioChannelSet::mono()
        || layouts.getMainOutputChannelSet() == juce::AudioChannelSet::stereo();
}

void AudioPluginAudioProcessor::processBlock (juce::AudioBuffer<float>& buffer, juce::MidiBuffer& midi)
{
    juce::ScopedNoDenormals noDenormals;
    // no allocation, locks, logging or I/O here: CCs go to a lock-free FIFO for the message thread
    for (const auto meta : midi)
    {
        const auto m = meta.getMessage();
        if (! m.isController()) continue;
        int s1, n1, s2, n2;
        midiFifo.prepareToWrite (1, s1, n1, s2, n2);
        const uint32_t packed = (uint32_t) (m.getChannel() << 16) | (uint32_t) (m.getControllerNumber() << 8) | (uint32_t) m.getControllerValue();
        if (n1 > 0) midiBuf[(size_t) s1] = packed;
        else if (n2 > 0) midiBuf[(size_t) s2] = packed;
        midiFifo.finishedWrite (n1 + n2);
    }
    {
        // capture preview replaces the loop while it plays (try-lock: never blocks the audio thread)
        const juce::SpinLock::ScopedTryLockType lock (previewLock);
        if (lock.isLocked() && preview != nullptr && ! previewDone.load())
        {
            const auto& src = *preview;
            const int n = buffer.getNumSamples();
            for (int i = 0; i < n; ++i)
            {
                const float v = previewPos < src.size() ? src[previewPos++] : 0.0f;
                for (int c = 0; c < buffer.getNumChannels(); ++c) buffer.setSample (c, i, v);
            }
            previewPosSec.store ((double) previewPos / previewFs);
            if (previewPos >= src.size()) previewDone.store (true);
            return;
        }
    }
    player.render (buffer.getArrayOfWritePointers(), buffer.getNumChannels(), buffer.getNumSamples(), mix);
}

void AudioPluginAudioProcessor::startPreview (std::shared_ptr<const std::vector<float>> buf, double fs, double startSeconds)
{
    if (buf == nullptr || buf->empty()) return;
    std::shared_ptr<const std::vector<float>> old;
    {
        const juce::SpinLock::ScopedLockType lock (previewLock);
        old = std::move (preview); // freed below, outside the lock, on the message thread
        preview = std::move (buf);
        previewFs = fs;
        previewPos = (size_t) juce::jlimit (0.0, (double) preview->size() - 1, startSeconds * fs);
        previewPosSec.store ((double) previewPos / fs);
        previewDone.store (false);
    }
}

void AudioPluginAudioProcessor::stopPreview()
{
    std::shared_ptr<const std::vector<float>> old;
    {
        const juce::SpinLock::ScopedLockType lock (previewLock);
        previewDone.store (true);
        old = std::move (preview);
        preview = nullptr;
    }
}

//==============================================================================
bool AudioPluginAudioProcessor::hasEditor() const { return true; }
juce::AudioProcessorEditor* AudioPluginAudioProcessor::createEditor() { return new AudioPluginAudioProcessorEditor (*this); }

//==============================================================================
void AudioPluginAudioProcessor::timerCallback()
{
    player.collectGarbage();
    {
        int s1, n1, s2, n2;
        midiFifo.prepareToRead (midiFifo.getNumReady(), s1, n1, s2, n2);
        auto use = [this] (uint32_t p) { handleMidiCc ((int) (p >> 16), (int) ((p >> 8) & 0x7f), (int) (p & 0x7f)); };
        for (int i = 0; i < n1; ++i) use (midiBuf[(size_t) (s1 + i)]);
        for (int i = 0; i < n2; ++i) use (midiBuf[(size_t) (s2 + i)]);
        midiFifo.finishedRead (n1 + n2);
    }
    // device rate changed since the buffers were built -> rebuild them (no re-render)
    const double fs = deviceFs.load();
    if (lastResult && audio.x && publishedFs > 0 && std::abs (fs - publishedFs) > 0.5)
    {
        player.publish (makePlaybackData (lastResult, audio.x, audio.fs, fs, fileId));
        publishedFs = fs;
    }
}

void AudioPluginAudioProcessor::applyAudio (LoadedAudio a)
{
    if (! a.error.isEmpty() || ! a.x)
    {
        lastError = a.error.isEmpty() ? juce::String ("could not load file") : a.error;
        sendChangeMessage();
        return;
    }
    audio = std::move (a);
    ++fileId;
    lastError.clear();
    // re-validate every model against the new file (fs, length)
    auto ctx = constraintContext();
    for (auto& [id, m] : schemaModels) sms::ConstraintSolver::solve (m->schema(), params[id], ctx);
    requestRender (true);
    sendChangeMessage();
}

bool AudioPluginAudioProcessor::loadFile (const juce::File& f)
{
    auto a = audioloader::fromFile (f);
    const bool ok = a.error.isEmpty();
    if (ok) { audioFile = f; audioIsExample = false; }
    applyAudio (std::move (a));
    return ok;
}

bool AudioPluginAudioProcessor::loadExample (const juce::String& name)
{
    auto a = audioloader::fromExample (name);
    const bool ok = a.error.isEmpty();
    if (ok) { audioFile = juce::File(); audioIsExample = true; }
    applyAudio (std::move (a));
    return ok;
}

const sms::ParameterSchema& AudioPluginAudioProcessor::schemaFor (const std::string& id)
{
    static const sms::ParameterSchema empty;
    auto it = schemaModels.find (id);
    return it == schemaModels.end() ? empty : it->second->schema();
}

std::string AudioPluginAudioProcessor::defaultSoundFor (const std::string& id)
{
    auto it = schemaModels.find (id);
    return it == schemaModels.end() ? std::string() : it->second->defaultSound();
}

void AudioPluginAudioProcessor::setModel (const std::string& id)
{
    if (! schemaModels.count (id) || id == modelId) return;
    modelId = id;
    sms::ConstraintSolver::solve (schemaFor (id), params[id], constraintContext());
    requestRender (true);
    sendChangeMessage();
}

sms::ConstraintContext AudioPluginAudioProcessor::constraintContext() const
{
    return { audio.fs > 0 ? audio.fs : 44100.0, audio.x ? (int) audio.x->size() : 0 };
}

std::vector<sms::ParamWarning> AudioPluginAudioProcessor::currentWarnings() const
{
    auto it = schemaModels.find (modelId);
    if (it == schemaModels.end()) return {};
    return sms::ConstraintSolver::softWarnings (it->second->schema(), params[modelId], constraintContext());
}

// SPEC section 7: commit only when a parameter moved at least one quantum
// (int/choice/pow2) or max(1 step, 1% of the range) (float) from the last commit.
bool AudioPluginAudioProcessor::passesThreshold (const sms::ParameterSchema& schema, const sms::ParamValues& v) const
{
    auto cit = committed.find (modelId);
    if (cit == committed.end()) return true;
    for (auto& s : schema.specs)
    {
        const double a = v.at (s.id);
        auto it = cit->second.find (s.id);
        if (it == cit->second.end()) return true;
        const double b = it->second;
        double thr = 0.5; // any change of an integer/choice quantum
        if (s.type == sms::ParamType::Float) thr = std::max (s.step, 0.01 * (s.hardMax - s.hardMin)) - 1e-12;
        if (std::abs (a - b) >= thr) return true;
    }
    return false;
}

void AudioPluginAudioProcessor::setParam (const std::string& id, double value)
{
    auto& schema = schemaFor (modelId);
    if (! schema.has (id)) return;
    auto& v = params[modelId];
    v[id] = value;
    sms::ConstraintSolver::solve (schema, v, constraintContext(), id);
    if (passesThreshold (schema, v)) requestRender (false);
    sendChangeMessage();
}

void AudioPluginAudioProcessor::resetParam (const std::string& id)
{
    if (auto* s = schemaFor (modelId).find (id)) setParam (id, s->def);
}

void AudioPluginAudioProcessor::resetModelParams()
{
    auto& schema = schemaFor (modelId);
    auto& v = params[modelId];
    v = schema.defaults();
    sms::ConstraintSolver::solve (schema, v, constraintContext()); // e.g. M <= file length
    if (passesThreshold (schema, v)) requestRender (false);
    sendChangeMessage();
}

bool AudioPluginAudioProcessor::modelParamsAreDefault()
{
    auto& schema = schemaFor (modelId);
    auto d = schema.defaults();
    sms::ConstraintSolver::solve (schema, d, constraintContext());
    const auto& v = params[modelId];
    for (const auto& [id, val] : d)
    {
        auto it = v.find (id);
        if (it == v.end() || std::abs (it->second - val) > 1e-9) return false;
    }
    return true;
}

bool AudioPluginAudioProcessor::essentiaAvailable()
{
   #if RTAS_WITH_ESSENTIA
    return true;
   #else
    return false;
   #endif
}

bool AudioPluginAudioProcessor::backendSupports (const std::string& b, const std::string& id)
{
    if (b != "essentia") return true;
   #if RTAS_WITH_ESSENTIA
    return sms::essentia_backend::supports (id);
   #else
    juce::ignoreUnused (id);
    return false;
   #endif
}

void AudioPluginAudioProcessor::setBackend (const std::string& b)
{
    if (b == backend || (b == "essentia" && ! essentiaAvailable())) return;
    backend = b;
    requestRender (true);
    sendChangeMessage();
}

RenderJob AudioPluginAudioProcessor::makeJob() const
{
    RenderJob j;
    // the Essentia backend shares the parameter values of the smsPort model with the same id
    j.modelId = (backend == "essentia" && backendSupports (backend, modelId)) ? "essentia:" + modelId : modelId;
    j.params = params[modelId];
    j.input = { audio.x, audio.fs, fileId };
    return j;
}

void AudioPluginAudioProcessor::requestRender (bool immediate)
{
    if (! audio.x) return;
    auto j = makeJob();
    j.seq = ++jobSeq;
    committed[modelId] = j.params;
    waitingForResult = true;
    scheduler.request (std::move (j), immediate);
}

void AudioPluginAudioProcessor::onRenderDone (RenderOutcome o)
{
    if (o.job.seq != jobSeq) return; // stale (a newer job was committed meanwhile)
    waitingForResult = false;
    if (! o.result)
    {
        lastError = o.error; // errors never crash: shown in the status bar
        sendChangeMessage();
        return;
    }
    lastError.clear();
    lastResult = o.result;
    auto rr = std::static_pointer_cast<ReadyResult> (o.payload);
    if (rr && rr->playback)
    {
        publishedFs = rr->playback->deviceFs;
        player.publish (std::move (rr->playback));
    }
    ready = std::make_unique<ReadyResult>();
    if (rr) { ready->result = rr->result; ready->image = rr->image; ready->imageSettings = rr->imageSettings; }
    ++resultSerial;

    // status: total + per-stage ms
    const auto& st = o.result->stats;
    juce::String s;
    s << o.result->modelId << "  " << juce::String (st.totalMs, 1) << " ms  |";
    for (auto& [n, ms] : st.stageMs) s << " " << n << " " << (ms == 0.0 ? juce::String ("cached") : juce::String (ms, 1));
    s << "  | frames " << st.frames;
    if (o.result->trackFreq) s << "  max tracks " << st.maxActiveTracks;
    status = s;
    sendChangeMessage();
}

void AudioPluginAudioProcessor::resetToDefaults()
{
    for (auto& [id, m] : schemaModels) params[id] = m->schema().defaults();
    for (int c = 0; c < 3; ++c) { mix.gain[(size_t) c] = 1.0f; mix.mute[(size_t) c] = false; mix.solo[(size_t) c] = false; }
    mix.dryWet = 1.0f;
    mix.bypass = false;
    mix.difference = false;
    midiMap = {};
    midiActivity.clear();
    modelId = "sine";
    backend = "smsPort";
    loadExample ("bendir.wav");
}

bool AudioPluginAudioProcessor::renderNowForSnapshot()
{
    if (! audio.x) return false;
    auto j = makeJob();
    j.seq = ++jobSeq;
    committed[modelId] = j.params;
    auto o = scheduler.renderNow (j);
    onRenderDone (std::move (o));
    return lastError.isEmpty();
}

void AudioPluginAudioProcessor::setDisplaySettings (const DisplaySettings& s)
{
    std::lock_guard<std::mutex> l (displayMutex);
    display = s;
}

DisplaySettings AudioPluginAudioProcessor::getDisplaySettings() const
{
    std::lock_guard<std::mutex> l (displayMutex);
    return display;
}

juce::Image AudioPluginAudioProcessor::rebuildImage (const DisplaySettings& s) const
{
    if (! lastResult) return {};
    return buildSpectrogramImage (*lastResult, s);
}

//==============================================================================
void AudioPluginAudioProcessor::startMidiLearn (const std::string& target, sms::CcMode mode)
{
    midiMap.startLearn (target, mode);
    midiActivity = "MIDI Learn: move a controller for " + juce::String (target) + " (" + sms::ccModeName (mode) + ")";
    sendChangeMessage();
}

void AudioPluginAudioProcessor::cancelMidiLearn()
{
    midiMap.cancelLearn();
    midiActivity.clear();
    sendChangeMessage();
}

void AudioPluginAudioProcessor::clearMidiMapping (const std::string& target)
{
    midiMap.removeTarget (target);
    sendChangeMessage();
}

void AudioPluginAudioProcessor::clearAllMidiMappings()
{
    midiMap.mappings.clear();
    sendChangeMessage();
}

juce::String AudioPluginAudioProcessor::midiLabelFor (const std::string& target) const
{
    if (auto* m = midiMap.forTarget (target)) return "CC" + juce::String (m->cc) + (m->mode != sms::CcMode::Absolute ? " rel" : "");
    return {};
}

void AudioPluginAudioProcessor::handleMidiCc (int channel, int cc, int value)
{
    if (midiMap.handleLearn (channel, cc))
    {
        midiActivity = "MIDI: CC" + juce::String (cc) + " (ch " + juce::String (channel) + ") learned";
        sendChangeMessage();
        return;
    }
    for (auto& m : midiMap.find (channel, cc))
    {
        std::string paramId;
        if (m.target.rfind ("param:", 0) == 0) paramId = m.target.substr (6);
        else if (m.target.rfind ("slot:", 0) == 0)
        {
            const auto imp = sms::importantParams (modelId);
            const int k = std::atoi (m.target.c_str() + 5) - 1;
            if (k >= 0 && k < (int) imp.size()) paramId = imp[(size_t) k];
        }
        if (! paramId.empty())
        {
            auto& schema = schemaFor (modelId);
            auto* spec = schema.find (paramId);
            if (spec == nullptr) continue; // parameter not in the active model
            auto& v = params[modelId];
            const auto r = sms::ConstraintSolver::dynamicRange (schema, v, *spec, constraintContext());
            setParam (paramId, sms::MidiMap::applyCc (*spec, r, v[paramId], value, m.mode)); // same scheduler path
            midiActivity = "MIDI CC" + juce::String (cc) + " -> " + juce::String (spec->label);
            continue;
        }
        // mix targets act on the audio thread immediately
        auto mixValue = [&] (float current, float lo, float hi) {
            if (m.mode == sms::CcMode::Absolute) return lo + (hi - lo) * (float) value / 127.0f;
            return juce::jlimit (lo, hi, current + (hi - lo) / 100.0f * (float) sms::MidiMap::relativeDelta (value, m.mode));
        };
        for (int c = 0; c < 3; ++c)
            if (m.target == "mix.gain" + std::to_string (c)) mix.gain[(size_t) c] = mixValue (mix.gain[(size_t) c].load(), 0.0f, 2.0f);
        if (m.target == "mix.dryWet") mix.dryWet = mixValue (mix.dryWet.load(), 0.0f, 1.0f);
        midiActivity = "MIDI CC" + juce::String (cc) + " -> " + juce::String (m.target);
        sendChangeMessage();
    }
}

//==============================================================================
void AudioPluginAudioProcessor::getStateInformation (juce::MemoryBlock& destData)
{
    juce::ValueTree st ("RTAnalSynth");
    st.setProperty ("model", juce::String (modelId), nullptr);
    st.setProperty ("backend", juce::String (backend), nullptr);
    st.setProperty ("example", audioIsExample, nullptr);
    st.setProperty ("file", audioIsExample ? audio.name : audioFile.getFullPathName(), nullptr);
    for (auto& [id, v] : params)
    {
        juce::ValueTree m ("Model");
        m.setProperty ("id", juce::String (id), nullptr);
        for (auto& [k, val] : v) m.setProperty (juce::Identifier (k), val, nullptr);
        st.appendChild (m, nullptr);
    }
    juce::ValueTree mx ("Mix");
    for (int c = 0; c < 3; ++c)
    {
        mx.setProperty ("gain" + juce::String (c), mix.gain[(size_t) c].load(), nullptr);
        mx.setProperty ("mute" + juce::String (c), mix.mute[(size_t) c].load(), nullptr);
        mx.setProperty ("solo" + juce::String (c), mix.solo[(size_t) c].load(), nullptr);
    }
    mx.setProperty ("dryWet", mix.dryWet.load(), nullptr);
    mx.setProperty ("bypass", mix.bypass.load(), nullptr);
    st.appendChild (mx, nullptr);
    st.setProperty ("midi", juce::String (midiMap.serialize()), nullptr);
    if (auto xml = st.createXml()) copyXmlToBinary (*xml, destData);
}

void AudioPluginAudioProcessor::setStateInformation (const void* data, int sizeInBytes)
{
    auto xml = getXmlFromBinary (data, sizeInBytes);
    if (! xml) return;
    auto st = juce::ValueTree::fromXml (*xml);
    if (! st.hasType ("RTAnalSynth")) return;
    for (auto m : st)
    {
        if (m.hasType ("Model"))
        {
            const std::string id = m["id"].toString().toStdString();
            if (! schemaModels.count (id)) continue;
            for (int i = 0; i < m.getNumProperties(); ++i)
            {
                auto name = m.getPropertyName (i).toString().toStdString();
                if (name != "id" && schemaFor (id).has (name)) params[id][name] = (double) m[m.getPropertyName (i)];
            }
        }
        else if (m.hasType ("Mix"))
        {
            for (int c = 0; c < 3; ++c)
            {
                mix.gain[(size_t) c] = (float) m.getProperty ("gain" + juce::String (c), 1.0f);
                mix.mute[(size_t) c] = (bool) m.getProperty ("mute" + juce::String (c), false);
                mix.solo[(size_t) c] = (bool) m.getProperty ("solo" + juce::String (c), false);
            }
            mix.dryWet = (float) m.getProperty ("dryWet", 1.0f);
            mix.bypass = (bool) m.getProperty ("bypass", false);
        }
    }
    midiMap.deserialize (st["midi"].toString().toStdString());
    backend = st.getProperty ("backend", "smsPort").toString().toStdString();
    if (backend != "essentia" || ! essentiaAvailable()) backend = "smsPort";
    const std::string id = st["model"].toString().toStdString();
    if (schemaModels.count (id)) modelId = id;
    const auto file = st["file"].toString();
    if ((bool) st["example"]) loadExample (file.isEmpty() ? juce::String ("bendir.wav") : file);
    else if (! loadFile (juce::File (file))) loadExample ("bendir.wav");
    sendChangeMessage();
}

//==============================================================================
juce::AudioProcessor* JUCE_CALLTYPE createPluginFilter()
{
    return new AudioPluginAudioProcessor();
}
