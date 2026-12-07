#include "PluginProcessor.h"
#include "PluginEditor.h"
#include "Engine/MidiExport.h"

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
    const juce::Identifier noteSensAttr     { "noteSensitivity" };
    const juce::Identifier splitSensAttr    { "splitSensitivity" };
    const juce::Identifier minNoteMsAttr    { "minNoteLengthMs" };
    const juce::Identifier playbackModeAttr { "playbackMode" };
    const juce::Identifier midiOutAttr      { "midiOut" };
    const juce::Identifier notesTag         { "Notes" };
    const juce::Identifier noteTag          { "N" };
    const juce::Identifier fileAttr         { "file" };

    /** How long to wait after the user stops dragging the region before re-analysing. */
    constexpr double reanalyseDelayMs = 600.0;
}

//==============================================================================
SampleScribeProcessor::SampleScribeProcessor()
    : AudioProcessor (BusesProperties()
                          // Instrument: stereo output only, no audio input.
                          .withOutput ("Output", juce::AudioChannelSet::stereo(), true))
{
    analysisRunner.onFinished = [this] (std::shared_ptr<const Analysis> result)
    {
        onAnalysisFinished (std::move (result));
    };
    analysisRunner.onStatusChanged = [this] { notesChanged.sendChangeMessage(); };

    setPlaybackMode (PlaybackMode::original);

    // Frees replaced samples/notes and runs scheduled work (message thread).
    startTimerHz (20);
}

SampleScribeProcessor::~SampleScribeProcessor()
{
    // Stop background work before anything it uses is destroyed.
    shuttingDown.store (true);
    analysisRunner.onFinished = nullptr;
    analysisRunner.onStatusChanged = nullptr;
    analysisRunner.cancel();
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
    midiPreview.prepare (sampleRate, samplesPerBlock);   // (allocation is allowed here)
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

    // Incoming MIDI is not used (and not echoed back). This buffer is where the
    // transcribed notes are written for VST3 MIDI output.
    midiMessages.clear();

    // Play the original sample (if the user pressed Play). Its transport also
    // drives the MIDI preview, even when its own volume is 0 ("MIDI" mode).
    const auto* sample = sampleHandoff.acquire();
    samplePlayer.render (sample, regionStart.load(), regionEnd.load(), buffer, 0, buffer.getNumSamples());

    // Play the transcribed notes (preview synth and/or MIDI out).
    midiPreview.process (samplePlayer, noteHandoff.acquire(), sample != nullptr ? sample->sampleRate : 0.0,
                         buffer, midiMessages);
}

//==============================================================================
void SampleScribeProcessor::loadSample (const juce::File& file)
{
    const int generation = ++loadGeneration;   // supersedes (cancels) older loads
    setRegion ({});                              // a new sample starts fully selected

    // The old notes belong to the old sample.
    if (juce::MessageManager::existsAndIsCurrentThread())
    {
        analysisRunner.cancel();
        analysisDueTime = 0.0;
        currentAnalysis = nullptr;
        publishNotes (nullptr);
    }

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
    bool haveUpdate = false, haveRestoredNotes = false;
    {
        const juce::ScopedLock sl (statusLock);
        if (pendingUpdate.valid && pendingUpdate.generation == loadGeneration.load())
        {
            update = std::move (pendingUpdate);
            status = { update.state, update.file, update.errorMessage };
            haveUpdate = true;
        }
        pendingUpdate = {};   // (anything else was superseded by a newer request)
        haveRestoredNotes = restoredNotes.valid && status.state == LoadState::loaded;
    }

    if (! haveUpdate)
    {
        // A project was restored whose sample is already loaded: use its saved notes.
        if (haveRestoredNotes)
        {
            analysisRunner.cancel();
            analysisDueTime = 0.0;
            currentAnalysis = nullptr;
            onSampleReady();
        }
        return;
    }

    sampleHandoff.publish (update.sample);   // nullptr when the load failed or on clear
    sampleChanged.sendChangeMessage();

    // Old notes never outlive their sample.
    analysisRunner.cancel();
    analysisDueTime = 0.0;
    currentAnalysis = nullptr;
    publishNotes (nullptr);

    if (update.sample != nullptr)
        onSampleReady();
}

void SampleScribeProcessor::onSampleReady()
{
    // Notes saved with the project for this file? Use them instead of re-analysing.
    RestoredNotes restore;
    {
        const juce::ScopedLock sl (statusLock);
        restore = std::exchange (restoredNotes, {});
    }

    const auto sample = getCurrentSample();
    if (sample == nullptr)
        return;

    if (restore.valid && restore.file == sample->file)
    {
        publishNotes (restore.notes);
        return;
    }

    startAnalysis();
}

//==============================================================================
void SampleScribeProcessor::startAnalysis()
{
    analysisDueTime = 0.0;
    const auto sample = getCurrentSample();
    if (sample == nullptr)
        return;

    currentAnalysis = nullptr;
    publishNotes (nullptr);   // the notes are out of date as soon as we start again
    const auto region = getRegion();
    analysisRunner.start (sample, region.startSeconds, region.endSeconds);
}

void SampleScribeProcessor::startAnalysisSoon()
{
    if (getCurrentSample() != nullptr)
    {
        analysisRunner.cancel();
        analysisDueTime = juce::Time::getMillisecondCounterHiRes() + reanalyseDelayMs;
        notesChanged.sendChangeMessage();
    }
}

void SampleScribeProcessor::cancelAnalysis()
{
    analysisDueTime = 0.0;
    analysisRunner.cancel();
}

SampleScribeProcessor::AnalysisStatus SampleScribeProcessor::getAnalysisStatus() const
{
    const auto s = analysisRunner.getStatus();
    AnalysisStatus a;
    a.state = s.state;
    a.progress = s.progress;
    a.analysisSeconds = s.analysisSeconds;
    a.errorMessage = s.errorMessage;
    a.scheduled = analysisDueTime > 0.0;
    return a;
}

void SampleScribeProcessor::onAnalysisFinished (std::shared_ptr<const Analysis> result)
{
    currentAnalysis = std::move (result);
    rebuildNotes();
}

void SampleScribeProcessor::rebuildNotes()
{
    settingsDirty = false;
    if (currentAnalysis == nullptr)
    {
        // Notes restored from a project have no analysis to re-use: analyse again
        // (unless an analysis is already on its way; it will use the new settings).
        const auto st = analysisRunner.getStatus().state;
        if (getNotes() != nullptr && st != AnalysisRunner::State::running && analysisDueTime <= 0.0)
            startAnalysis();
        return;
    }

    const auto notes = Transcriber::makeNotes (*currentAnalysis, getTranscriptionSettings());
    publishNotes (std::make_shared<const NoteSet> (notes, currentAnalysis->regionStartSeconds,
                                                   currentAnalysis->regionEndSeconds));
}

void SampleScribeProcessor::publishNotes (std::shared_ptr<const NoteSet> notes)
{
    {
        const juce::ScopedLock sl (statusLock);
        notesForState = notes;
    }
    noteHandoff.publish (std::move (notes));
    notesChanged.sendChangeMessage();
}

TranscriptionSettings SampleScribeProcessor::getTranscriptionSettings() const
{
    const juce::ScopedLock sl (statusLock);
    return settings;
}

void SampleScribeProcessor::setTranscriptionSettings (const TranscriptionSettings& newSettings)
{
    {
        const juce::ScopedLock sl (statusLock);
        if (settings == newSettings)
            return;
        settings = newSettings;
    }
    settingsDirty = true;   // rebuilt on the next timer tick (coalesces slider drags)
}

void SampleScribeProcessor::setPlaybackMode (PlaybackMode mode) noexcept
{
    playbackMode.store ((int) mode);
    samplePlayer.setVolume (mode == PlaybackMode::midi ? 0.0f : 1.0f);
    midiPreview.setVolume  (mode == PlaybackMode::original ? 0.0f : 1.0f);
}

double SampleScribeProcessor::getExportBpm() const noexcept
{
    return hostBpmValid.load() ? hostBpm.load() : MidiExport::defaultBpm;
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
    noteHandoff.collectGarbage();

    if (settingsDirty)
        rebuildNotes();

    if (analysisDueTime > 0.0 && juce::Time::getMillisecondCounterHiRes() >= analysisDueTime)
        startAnalysis();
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
    state.setProperty (playbackModeAttr, (int) getPlaybackMode(), nullptr);
    state.setProperty (midiOutAttr,      isMidiOutputEnabled(),   nullptr);

    TranscriptionSettings s;
    std::shared_ptr<const NoteSet> notes;
    juce::File sampleFile;
    {
        const juce::ScopedLock sl (statusLock);
        s = settings;
        notes = notesForState;
        sampleFile = status.file;
    }
    state.setProperty (noteSensAttr,  s.noteSensitivity,  nullptr);
    state.setProperty (splitSensAttr, s.splitSensitivity, nullptr);
    state.setProperty (minNoteMsAttr, s.minNoteLengthMs,  nullptr);

    // The notes themselves, so reopening the project doesn't need a re-analysis.
    if (notes != nullptr)
    {
        juce::ValueTree notesTree (notesTag);
        notesTree.setProperty (fileAttr,        sampleFile.getFullPathName(), nullptr);
        notesTree.setProperty (regionStartAttr, notes->regionStartSeconds, nullptr);
        notesTree.setProperty (regionEndAttr,   notes->regionEndSeconds,   nullptr);
        for (const auto& n : notes->notes)
        {
            juce::ValueTree nt (noteTag);
            nt.setProperty ("s", n.startSeconds, nullptr);
            nt.setProperty ("e", n.endSeconds,   nullptr);
            nt.setProperty ("p", n.pitch,        nullptr);
            nt.setProperty ("v", n.velocity,     nullptr);
            nt.setProperty ("c", n.confidence,   nullptr);
            notesTree.appendChild (nt, nullptr);
        }
        state.appendChild (notesTree, nullptr);
    }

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
    setPlaybackMode ((PlaybackMode) juce::jlimit (0, 2, (int) state.getProperty (playbackModeAttr, 0)));
    setMidiOutputEnabled (state.getProperty (midiOutAttr, true));

    {
        TranscriptionSettings s;
        s.noteSensitivity  = juce::jlimit (0.0, 1.0, (double) state.getProperty (noteSensAttr,  s.noteSensitivity));
        s.splitSensitivity = juce::jlimit (0.0, 1.0, (double) state.getProperty (splitSensAttr, s.splitSensitivity));
        s.minNoteLengthMs  = juce::jlimit (TranscriptionSettings::minNoteLengthMinMs, TranscriptionSettings::minNoteLengthMaxMs,
                                           (double) state.getProperty (minNoteMsAttr, s.minNoteLengthMs));
        const juce::ScopedLock sl (statusLock);
        settings = s;
    }

    // Saved notes: applied once their sample has loaded (see onSampleReady).
    {
        RestoredNotes restore;
        const auto notesTree = state.getChildWithName (notesTag);
        if (notesTree.isValid())
        {
            NoteList list;
            for (const auto& nt : notesTree)
            {
                NoteEvent n;
                n.startSeconds = nt.getProperty ("s", 0.0);
                n.endSeconds   = nt.getProperty ("e", 0.0);
                n.pitch        = juce::jlimit (0, 127, (int) nt.getProperty ("p", 60));
                n.velocity     = juce::jlimit (0.0f, 1.0f, (float) nt.getProperty ("v", 0.8f));
                n.confidence   = juce::jlimit (0.0f, 1.0f, (float) nt.getProperty ("c", 1.0f));
                if (std::isfinite (n.startSeconds) && std::isfinite (n.endSeconds) && n.endSeconds > n.startSeconds)
                    list.push_back (n);
            }
            restore.valid = true;
            restore.file  = juce::File::isAbsolutePath (notesTree.getProperty (fileAttr).toString())
                              ? juce::File (notesTree.getProperty (fileAttr).toString()) : juce::File();
            restore.notes = std::make_shared<const NoteSet> (std::move (list),
                                                             (double) notesTree.getProperty (regionStartAttr, 0.0),
                                                             (double) notesTree.getProperty (regionEndAttr, 0.0));
        }
        const juce::ScopedLock sl (statusLock);
        restoredNotes = restore;
    }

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
        else if (current.state == LoadState::loaded)
            triggerAsyncUpdate();  // apply the saved notes to the sample we already have
    }

    setRegion ({ state.getProperty (regionStartAttr, 0.0), state.getProperty (regionEndAttr, -1.0) });
}

//==============================================================================
// JUCE calls this to create a new instance of the plugin.
juce::AudioProcessor* JUCE_CALLTYPE createPluginFilter()
{
    return new SampleScribeProcessor();
}
