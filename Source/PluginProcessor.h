#pragma once

#include <juce_audio_processors/juce_audio_processors.h>
#include "AudioLoader.h"
#include "Player.h"
#include "RenderScheduler.h"
#include "ui/SpectrogramImage.h"
#include "params/MidiMap.h"
#include <map>

// What the editor needs for one committed result (built on the render worker).
struct ReadyResult
{
    std::shared_ptr<const sms::RenderResult> result;
    juce::Image image;          // composite spectrogram + tracks
    DisplaySettings imageSettings;
    std::unique_ptr<PlaybackData> playback;
};

//==============================================================================
class AudioPluginAudioProcessor final : public juce::AudioProcessor,
                                        public juce::ChangeBroadcaster,
                                        private juce::Timer
{
public:
    AudioPluginAudioProcessor();
    ~AudioPluginAudioProcessor() override;

    void prepareToPlay (double sampleRate, int samplesPerBlock) override;
    void releaseResources() override;
    bool isBusesLayoutSupported (const BusesLayout& layouts) const override;
    void processBlock (juce::AudioBuffer<float>&, juce::MidiBuffer&) override;
    using AudioProcessor::processBlock;

    juce::AudioProcessorEditor* createEditor() override;
    bool hasEditor() const override;
    const juce::String getName() const override;
    bool acceptsMidi() const override;
    bool producesMidi() const override;
    bool isMidiEffect() const override;
    double getTailLengthSeconds() const override;
    int getNumPrograms() override;
    int getCurrentProgram() override;
    void setCurrentProgram (int index) override;
    const juce::String getProgramName (int index) override;
    void changeProgramName (int index, const juce::String& newName) override;
    void getStateInformation (juce::MemoryBlock& destData) override;
    void setStateInformation (const void* data, int sizeInBytes) override;

    //=== message-thread API used by the editor ==================================
    bool loadFile (const juce::File& f);
    bool loadExample (const juce::String& name);
    void setModel (const std::string& id);
    const std::string& getModelId() const { return modelId; }
    const sms::ParameterSchema& schemaFor (const std::string& id);
    const sms::ParamValues& getParams() const { return params[modelId]; }
    // Applies constraints, then schedules a render when the change passes the threshold.
    void setParam (const std::string& id, double value);
    void resetParam (const std::string& id);
    // All parameters of the current model back to the sms-tools defaults (mix, file and MIDI untouched)
    void resetModelParams();
    bool modelParamsAreDefault();
    sms::ConstraintContext constraintContext() const;
    std::vector<sms::ParamWarning> currentWarnings() const;
    std::string defaultSoundFor (const std::string& id);

    // Analysis backend: "smsPort" (reference) or "essentia" (Sine/SPR/SPS only)
    static bool essentiaAvailable();
    static bool backendSupports (const std::string& backend, const std::string& modelId);
    void setBackend (const std::string& b);
    const std::string& getBackend() const { return backend; }

    void setDisplaySettings (const DisplaySettings& s);
    DisplaySettings getDisplaySettings() const;

    const LoadedAudio& getAudio() const { return audio; }
    std::shared_ptr<const sms::RenderResult> getResult() const { return lastResult; }
    const ReadyResult* getReady() const { return ready.get(); }
    uint64_t getResultSerial() const { return resultSerial; }
    juce::String getStatus() const { return status; }
    juce::String getError() const { return lastError; }
    bool isRendering() const { return scheduler.isBusy() || waitingForResult; }

    // MIDI Learn (SPEC section 11)
    void startMidiLearn (const std::string& target, sms::CcMode mode);
    void cancelMidiLearn();
    void clearMidiMapping (const std::string& target);
    void clearAllMidiMappings();
    const sms::MidiMap& getMidiMap() const { return midiMap; }
    juce::String midiLabelFor (const std::string& target) const; // "CC74" or ""
    juce::String getMidiActivity() const { return midiActivity; }
    // Called on the message thread for every CC (also used by tests)
    void handleMidiCc (int channel, int cc, int value);

    Player& getPlayer() { return player; }
    MixSettings& getMix() { return mix; }

    // Back to the startup state (Sine + bendir.wav, default parameters/mix, no MIDI mappings)
    void resetToDefaults();
    // Synchronous render of the current state (snapshots / tests)
    bool renderNowForSnapshot();

    // Rebuild the image of the current result with the current display settings
    juce::Image rebuildImage (const DisplaySettings& s) const;

    // Capture windows: one-shot playback of a frozen mono buffer. While it plays the main
    // loop is paused (its position is kept); only one preview plays at a time.
    void startPreview (std::shared_ptr<const std::vector<float>> buf, double fs, double startSeconds);
    void stopPreview();
    bool isPreviewing (const std::vector<float>* buf) const { return buf != nullptr && preview.get() == buf && ! previewDone.load(); }
    double previewPositionSeconds() const { return previewPosSec.load(); }

private:
    void timerCallback() override;
    void requestRender (bool immediate);
    void onRenderDone (RenderOutcome o);
    void applyAudio (LoadedAudio a);
    RenderJob makeJob() const;
    bool passesThreshold (const sms::ParameterSchema& schema, const sms::ParamValues& v) const;

    RenderScheduler scheduler;
    Player player;
    MixSettings mix;

    LoadedAudio audio;
    juce::File audioFile;
    bool audioIsExample = true;
    uint64_t fileId = 0;

    std::string modelId = "sine";
    std::string backend = "smsPort";
    mutable std::map<std::string, sms::ParamValues> params;
    std::map<std::string, sms::ParamValues> committed; // last committed (rendered) values
    std::map<std::string, std::unique_ptr<sms::IModel>> schemaModels; // schema access on the message thread

    std::shared_ptr<const sms::RenderResult> lastResult;
    std::unique_ptr<ReadyResult> ready;
    uint64_t resultSerial = 0, jobSeq = 0;
    bool waitingForResult = false;
    juce::String status, lastError;

    sms::MidiMap midiMap;
    juce::String midiActivity;
    juce::AbstractFifo midiFifo { 1024 };
    std::array<uint32_t, 1024> midiBuf {};

    // capture preview: the message thread swaps it under the lock, the audio thread only try-locks
    juce::SpinLock previewLock;
    std::shared_ptr<const std::vector<float>> preview;
    double previewFs = 44100;
    size_t previewPos = 0;
    std::atomic<bool> previewDone { true };
    std::atomic<double> previewPosSec { 0 };

    mutable std::mutex displayMutex;
    DisplaySettings display;
    std::atomic<double> deviceFs { 44100.0 };
    double publishedFs = 0;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (AudioPluginAudioProcessor)
};
