#include "PluginProcessor.h"
#include "PluginEditor.h"

namespace
{
    // Names used inside the saved project data.
    const juce::Identifier stateTag         { "SampleScribeState" };
    const juce::Identifier versionAttr      { "version" };
    const juce::Identifier editorWidthAttr  { "editorWidth" };
    const juce::Identifier editorHeightAttr { "editorHeight" };
    const juce::Identifier samplePathAttr   { "samplePath" };
    const juce::Identifier loopAttr         { "loop" };
    const juce::Identifier regionStartAttr  { "regionStart" };
    const juce::Identifier regionEndAttr    { "regionEnd" };
}

//==============================================================================
SampleScribeProcessor::SampleScribeProcessor()
    : AudioProcessor (BusesProperties()
                          // Instrument: stereo output only, no audio input.
                          .withOutput ("Output", juce::AudioChannelSet::stereo(), true))
{
    // Periodically free samples that have been replaced (message thread).
    startTimerHz (2);
}

SampleScribeProcessor::~SampleScribeProcessor()
{
    // Stop background work before anything it uses is destroyed.
    shuttingDown.store (true);
    ++loadGeneration;                       // makes any running load cancel itself
    loaderPool.removeAllJobs (true, 10000);
    cancelPendingUpdate();
    stopTimer();
}

//==============================================================================
void SampleScribeProcessor::prepareToPlay (double sampleRate, int samplesPerBlock)
{
    currentSampleRate.store (sampleRate);
    currentBlockSize.store (samplesPerBlock);
    samplePlayer.prepare (sampleRate);
}

void SampleScribeProcessor::releaseResources()
{
    // Nothing is allocated per playback session.
}

bool SampleScribeProcessor::isBusesLayoutSupported (const BusesLayout& layouts) const
{
    // No audio inputs allowed (we're an instrument).
    if (layouts.inputBuses.size() > 0 && ! layouts.getMainInputChannelSet().isDisabled())
        return false;

    // Main output must be mono or stereo.
    const auto out = layouts.getMainOutputChannelSet();
    return out == juce::AudioChannelSet::mono() || out == juce::AudioChannelSet::stereo();
}

void SampleScribeProcessor::processBlock (juce::AudioBuffer<float>& buffer,
                                          juce::MidiBuffer& midiMessages)
{
    // REAL-TIME AUDIO THREAD: no allocation, no locks, no file access here.
    juce::ScopedNoDenormals noDenormals;

    // Track the host's tempo and transport so the UI and MIDI export can use it.
    if (auto* hostPlayHead = getPlayHead())
    {
        if (const auto position = hostPlayHead->getPosition())
        {
            if (const auto bpm = position->getBpm(); bpm.hasValue() && *bpm > 0.0)
            {
                hostBpm.store (*bpm);
                hostBpmValid.store (true);
            }
            hostIsPlaying.store (position->getIsPlaying());
        }
    }

    buffer.clear();

    // Play the original sample (if the user pressed Play).
    samplePlayer.render (sampleHandoff.acquire(), regionStart.load(), regionEnd.load(),
                         buffer, 0, buffer.getNumSamples());

    // We don't echo incoming MIDI back to the host. From Phase 3 on, this
    // buffer is where transcribed notes are written for VST3 MIDI output.
    midiMessages.clear();
}

//==============================================================================
void SampleScribeProcessor::loadSample (const juce::File& file)
{
    const int generation = ++loadGeneration;   // supersedes (cancels) older loads
    setRegion ({});                              // a new sample starts fully selected

    {
        const juce::ScopedLock sl (statusLock);
        status = { LoadState::loading, file, {} };
    }
    sampleChanged.sendChangeMessage();

    loaderPool.addJob ([this, file, generation]
    {
        // Cancel if a newer load was requested or the plugin is closing.
        auto shouldCancel = [this, generation]
        {
            return loadGeneration.load() != generation || shuttingDown.load();
        };

        auto result = SampleLoader::loadFile (file, shouldCancel);
        if (result.wasCancelled || shouldCancel())
            return;

        {
            const juce::ScopedLock sl (statusLock);
            pendingUpdate.valid        = true;
            pendingUpdate.generation   = generation;
            pendingUpdate.file         = file;
            pendingUpdate.sample       = result.sample;
            pendingUpdate.state        = result.sample != nullptr ? LoadState::loaded : LoadState::failed;
            pendingUpdate.errorMessage = result.errorMessage;
        }
        triggerAsyncUpdate();
    });
}

void SampleScribeProcessor::clearSample()
{
    const int generation = ++loadGeneration;   // also cancels any load in progress

    {
        const juce::ScopedLock sl (statusLock);
        pendingUpdate = { true, generation, LoadState::empty, {}, {}, nullptr };
    }
    triggerAsyncUpdate();
}

void SampleScribeProcessor::handleAsyncUpdate()
{
    // Message thread: apply the finished load/clear and publish it to the audio thread.
    PendingUpdate update;
    {
        const juce::ScopedLock sl (statusLock);
        if (! pendingUpdate.valid || pendingUpdate.generation != loadGeneration.load())
        {
            pendingUpdate = {};
            return;   // superseded by a newer request
        }

        update = std::move (pendingUpdate);
        pendingUpdate = {};
        status = { update.state, update.file, update.errorMessage };
    }

    sampleHandoff.publish (update.sample);   // nullptr when the load failed or on clear
    sampleChanged.sendChangeMessage();
}

void SampleScribeProcessor::setRegion (Region newRegion) noexcept
{
    newRegion.startSeconds = juce::jmax (0.0, newRegion.startSeconds);
    if (newRegion.endSeconds >= 0.0 && newRegion.endSeconds <= newRegion.startSeconds)
        newRegion.endSeconds = -1.0;   // invalid: fall back to "to the end"

    regionStart.store (newRegion.startSeconds);
    regionEnd.store (newRegion.endSeconds);
}

SampleScribeProcessor::SampleStatus SampleScribeProcessor::getSampleStatus() const
{
    const juce::ScopedLock sl (statusLock);
    return status;
}

void SampleScribeProcessor::timerCallback()
{
    sampleHandoff.collectGarbage();
}

//==============================================================================
SampleScribeProcessor::HostInfo SampleScribeProcessor::getHostInfo() const noexcept
{
    HostInfo info;
    info.sampleRate  = currentSampleRate.load();
    info.blockSize   = currentBlockSize.load();
    info.bpmFromHost = hostBpmValid.load();
    info.bpm         = info.bpmFromHost ? hostBpm.load() : 120.0;
    info.isPlaying   = hostIsPlaying.load();
    return info;
}

void SampleScribeProcessor::setEditorSize (int width, int height) noexcept
{
    editorWidth.store  (juce::jlimit (minEditorWidth,  maxEditorWidth,  width));
    editorHeight.store (juce::jlimit (minEditorHeight, maxEditorHeight, height));
}

//==============================================================================
juce::AudioProcessorEditor* SampleScribeProcessor::createEditor()
{
    return new SampleScribeEditor (*this);
}

//==============================================================================
void SampleScribeProcessor::getStateInformation (juce::MemoryBlock& destData)
{
    // The state is a small XML document stored inside the DAW project.
    juce::ValueTree state (stateTag);
    state.setProperty (versionAttr,      stateVersion,      nullptr);
    state.setProperty (editorWidthAttr,  getEditorWidth(),  nullptr);
    state.setProperty (editorHeightAttr, getEditorHeight(), nullptr);
    state.setProperty (samplePathAttr,   getSampleStatus().file.getFullPathName(), nullptr);
    state.setProperty (loopAttr,         samplePlayer.isLooping(), nullptr);
    state.setProperty (regionStartAttr,  regionStart.load(), nullptr);
    state.setProperty (regionEndAttr,    regionEnd.load(),   nullptr);

    if (auto xml = state.createXml())
        copyXmlToBinary (*xml, destData);
}

void SampleScribeProcessor::setStateInformation (const void* data, int sizeInBytes)
{
    // Be defensive: the data might be empty, corrupt or from a future version.
    const auto xml = getXmlFromBinary (data, sizeInBytes);
    if (xml == nullptr)
        return;

    const auto state = juce::ValueTree::fromXml (*xml);
    if (! state.hasType (stateTag))
        return;

    // If the editor is open, it notices the new size on its next timer tick
    // and resizes itself (see SampleScribeEditor::timerCallback).
    setEditorSize (state.getProperty (editorWidthAttr,  defaultEditorWidth),
                   state.getProperty (editorHeightAttr, defaultEditorHeight));

    samplePlayer.setLooping (state.getProperty (loopAttr, false));

    // Reload the sample (in the background). Older (v1) states have no sample.
    const juce::String path = state.getProperty (samplePathAttr, juce::String());
    const auto current = getSampleStatus();

    if (path.isEmpty())
    {
        if (current.state != LoadState::empty)
            clearSample();
    }
    else if (! juce::File::isAbsolutePath (path))
    {
        const int generation = ++loadGeneration;
        {
            const juce::ScopedLock sl (statusLock);
            pendingUpdate = { true, generation, LoadState::failed, {},
                              "The saved sample path is invalid:\n" + path, nullptr };
        }
        triggerAsyncUpdate();
    }
    else
    {
        const juce::File file (path);
        // Don't reload if this exact file is already loaded or loading.
        const bool alreadyHave = current.file == file
                              && (current.state == LoadState::loaded || current.state == LoadState::loading);
        if (! alreadyHave)
            loadSample (file);   // (resets the region, so restore it afterwards)
    }

    setRegion ({ state.getProperty (regionStartAttr, 0.0), state.getProperty (regionEndAttr, -1.0) });
}

//==============================================================================
// JUCE calls this to create a new instance of the plugin.
juce::AudioProcessor* JUCE_CALLTYPE createPluginFilter()
{
    return new SampleScribeProcessor();
}
