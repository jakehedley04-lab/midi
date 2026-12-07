#include "PluginEditor.h"
#include "Engine/MidiExport.h"

//==============================================================================
SampleScribeEditor::SampleScribeEditor (SampleScribeProcessor& p)
    : AudioProcessorEditor (&p), processor (p)
{
    setLookAndFeel (&lookAndFeel);

    titleLabel.setText ("SampleScribe", juce::dontSendNotification);
    titleLabel.setFont (juce::FontOptions (20.0f, juce::Font::bold));
    titleLabel.setColour (juce::Label::textColourId, Theme::textPrimary);
    addAndMakeVisible (titleLabel);

    versionLabel.setText ("audio to MIDI  -  v" + juce::String (JucePlugin_VersionString),
                          juce::dontSendNotification);
    versionLabel.setFont (juce::FontOptions (13.0f));
    versionLabel.setColour (juce::Label::textColourId, Theme::textSecondary);
    addAndMakeVisible (versionLabel);

    browseButton.setTooltip ("Choose an audio file (WAV, AIFF, FLAC, MP3, OGG)");
    browseButton.onClick = [this] { browseForSample(); };
    addAndMakeVisible (browseButton);

    waveform.setTooltip ("Drag the handles at the edges to choose the part of the sample to play "
                         "and analyse. Double-click to select the whole sample again.");
    waveform.onRegionChanged = [this] (int startFrame, int endFrame)
    {
        if (const auto sample = processor.getCurrentSample())
        {
            // Store in seconds; a region reaching the very end is saved as "to the end".
            const double end = endFrame >= sample->getNumFrames() ? -1.0 : endFrame / sample->sampleRate;
            processor.setRegion ({ startFrame / sample->sampleRate, end });
            sampleInfoLabel.setText (describeSample (*sample, processor.getRegion()), juce::dontSendNotification);
            processor.startAnalysisSoon();   // re-analyse the new selection once the user stops dragging
        }
    };
    waveform.setComponentID ("waveform");
    addAndMakeVisible (waveform);

    playButton.setComponentID ("play");
    playButton.setTooltip ("Play / stop (the selected part of the sample)");
    playButton.onClick = [this]
    {
        auto& player = processor.getSamplePlayer();
        if (player.isPlaying())
            player.requestStop();
        else
            player.requestPlay();
        updateTransportButtons();
    };
    addAndMakeVisible (playButton);

    loopButton.setComponentID ("loop");
    loopButton.setTooltip ("Loop playback");
    loopButton.setClickingTogglesState (true);
    loopButton.onClick = [this] { processor.getSamplePlayer().setLooping (loopButton.getToggleState()); };
    addAndMakeVisible (loopButton);

    // What to hear: the original sample, the MIDI (preview synth) or both.
    auto setupModeButton = [this] (juce::TextButton& b, SampleScribeProcessor::PlaybackMode mode, const juce::String& tip)
    {
        b.setClickingTogglesState (true);
        b.setRadioGroupId (1001);
        b.setTooltip (tip);
        b.onClick = [this, &b, mode]
        {
            if (b.getToggleState())
                processor.setPlaybackMode (mode);
        };
        addAndMakeVisible (b);
    };
    setupModeButton (originalModeButton, SampleScribeProcessor::PlaybackMode::original, "Hear the original sample");
    setupModeButton (midiModeButton,     SampleScribeProcessor::PlaybackMode::midi,     "Hear the transcribed MIDI (built-in preview synth)");
    setupModeButton (bothModeButton,     SampleScribeProcessor::PlaybackMode::both,     "Hear the original and the MIDI together, to compare");
    originalModeButton.setConnectedEdges (juce::Button::ConnectedOnRight);
    midiModeButton.setConnectedEdges (juce::Button::ConnectedOnLeft | juce::Button::ConnectedOnRight);
    bothModeButton.setConnectedEdges (juce::Button::ConnectedOnLeft);

    midiOutButton.setTooltip ("While playing, also send the notes out of the plugin as MIDI "
                              "(to record them on another track, route this track's MIDI output there)");
    midiOutButton.onClick = [this] { processor.setMidiOutputEnabled (midiOutButton.getToggleState()); };
    addAndMakeVisible (midiOutButton);

    pianoRoll.setComponentID ("pianoRoll");
    addAndMakeVisible (pianoRoll);

    // Settings sliders. Changing them updates the notes instantly (no re-analysis).
    auto setupSlider = [this] (juce::Slider& slider, juce::Label& label, const juce::String& name,
                               const juce::String& tip, double min, double max, double step)
    {
        label.setText (name, juce::dontSendNotification);
        label.setFont (juce::FontOptions (12.0f));
        label.setColour (juce::Label::textColourId, Theme::textSecondary);
        label.setTooltip (tip);
        addAndMakeVisible (label);

        slider.setSliderStyle (juce::Slider::LinearHorizontal);
        slider.setTextBoxStyle (juce::Slider::TextBoxRight, false, 58, 20);
        slider.setRange (min, max, step);
        slider.setTooltip (tip);
        slider.onValueChange = [this] { settingsChanged(); };
        addAndMakeVisible (slider);
    };
    setupSlider (noteSensSlider, noteSensLabel, "Note sensitivity",
                 "Higher finds more notes, including quieter ones (and more false ones). Default 70%.",
                 0.05, 0.95, 0.01);
    setupSlider (splitSensSlider, splitSensLabel, "Split sensitivity",
                 "Higher splits repeated notes more readily; lower joins them. Default 50%.",
                 0.05, 0.95, 0.01);
    setupSlider (minLengthSlider, minLengthLabel, "Min note length",
                 "Notes shorter than this are left out. Default 128 ms.",
                 TranscriptionSettings::minNoteLengthMinMs, TranscriptionSettings::minNoteLengthMaxMs, 1.0);
    for (auto* sl : { &noteSensSlider, &splitSensSlider })
    {
        sl->textFromValueFunction = [] (double v) { return juce::String (juce::roundToInt (v * 100.0)) + "%"; };
        sl->valueFromTextFunction = [] (const juce::String& t) { return t.retainCharacters ("0123456789.").getDoubleValue() / 100.0; };
    }
    minLengthSlider.setTextValueSuffix (" ms");
    minLengthSlider.setSkewFactorFromMidPoint (100.0);

    {
        const auto s = processor.getTranscriptionSettings();
        noteSensSlider.setValue (s.noteSensitivity, juce::dontSendNotification);
        splitSensSlider.setValue (s.splitSensitivity, juce::dontSendNotification);
        minLengthSlider.setValue (s.minNoteLengthMs, juce::dontSendNotification);
        for (auto* sl : { &noteSensSlider, &splitSensSlider, &minLengthSlider })
            sl->updateText();
    }

    // Analysis status, progress, Analyse/Cancel
    analysisLabel.setFont (juce::FontOptions (12.0f));
    analysisLabel.setColour (juce::Label::textColourId, Theme::textSecondary);
    analysisLabel.setJustificationType (juce::Justification::centredLeft);
    addAndMakeVisible (analysisLabel);
    addChildComponent (progressBar);

    analyseButton.setComponentID ("analyse");
    analyseButton.onClick = [this]
    {
        if (analysisRunning)
            processor.cancelAnalysis();
        else
            processor.startAnalysis();
        updateAnalysisDisplay();
    };
    addAndMakeVisible (analyseButton);

    dragMidiButton.setComponentID ("dragMidi");
    dragMidiButton.createMidiFile = [this] { return writeMidiForDrag(); };
    addAndMakeVisible (dragMidiButton);

    saveMidiButton.setTooltip ("Save the notes as a MIDI file");
    saveMidiButton.onClick = [this] { saveMidi(); };
    addAndMakeVisible (saveMidiButton);

    sampleInfoLabel.setFont (juce::FontOptions (13.0f));
    sampleInfoLabel.setColour (juce::Label::textColourId, Theme::textSecondary);
    sampleInfoLabel.setJustificationType (juce::Justification::centredLeft);
    addAndMakeVisible (sampleInfoLabel);

    statusLabel.setFont (juce::FontOptions (12.0f));
    statusLabel.setColour (juce::Label::textColourId, Theme::textSecondary);
    statusLabel.setJustificationType (juce::Justification::centredLeft);
    addAndMakeVisible (statusLabel);

    // Resizable window; the size is remembered with the DAW project.
    // Read the saved size FIRST: setting the resize limits briefly resizes the
    // (still 0x0) window to the minimum, which must not overwrite the saved size.
    const int savedWidth  = processor.getEditorWidth();
    const int savedHeight = processor.getEditorHeight();
    setResizable (true, true);
    setResizeLimits (SampleScribeProcessor::minEditorWidth, SampleScribeProcessor::minEditorHeight,
                     SampleScribeProcessor::maxEditorWidth, SampleScribeProcessor::maxEditorHeight);
    setSize (savedWidth, savedHeight);
    isFullyConstructed = true;
    processor.setEditorSize (getWidth(), getHeight());

    processor.getSampleChangeBroadcaster().addChangeListener (this);
    processor.getNotesChangeBroadcaster().addChangeListener (this);
    refreshSampleDisplay();
    refreshNotes();
    updateTransportButtons();
    updateAnalysisDisplay();
    updateStatusText();
    startTimerHz (30);
}

SampleScribeEditor::~SampleScribeEditor()
{
    stopTimer();
    processor.getSampleChangeBroadcaster().removeChangeListener (this);
    processor.getNotesChangeBroadcaster().removeChangeListener (this);
    setLookAndFeel (nullptr);   // must be cleared before lookAndFeel is destroyed
}

//==============================================================================
void SampleScribeEditor::paint (juce::Graphics& g)
{
    g.fillAll (Theme::background);

    // Title strip
    g.setColour (Theme::header);
    g.fillRect (headerArea);
    g.setColour (Theme::panelOutline);
    g.drawHorizontalLine (headerArea.getBottom() - 1, 0.0f, (float) getWidth());

    // Settings panel
    g.setColour (Theme::panel);
    g.fillRoundedRectangle (controlsArea.toFloat().expanded (4.0f, 2.0f), Theme::cornerRadius);

    // Status bar
    g.setColour (Theme::header);
    g.fillRect (statusArea);
    g.setColour (Theme::panelOutline);
    g.drawHorizontalLine (statusArea.getY(), 0.0f, (float) getWidth());
}

void SampleScribeEditor::resized()
{
    auto area = getLocalBounds();

    headerArea = area.removeFromTop (headerHeight);
    statusArea = area.removeFromBottom (statusHeight);

    auto header = headerArea.reduced (Theme::margin, 0);
    browseButton.setBounds (header.removeFromRight (110).withSizeKeepingCentre (110, 28));
    titleLabel.setBounds (header.removeFromLeft (150));
    versionLabel.setBounds (header);

    auto main = area.reduced (Theme::margin);

    // Bottom: settings and MIDI controls
    controlsArea = main.removeFromBottom (controlsHeight);
    main.removeFromBottom (Theme::margin / 2);

    // Top: waveform (about a quarter of the space), then the transport row
    auto waveArea = main.removeFromTop (juce::jlimit (90, 220, main.getHeight() / 4));
    waveform.setBounds (waveArea);
    main.removeFromTop (Theme::margin / 2);
    auto transport = main.removeFromTop (transportHeight).reduced (0, 4);
    main.removeFromTop (Theme::margin / 2);
    pianoRoll.setBounds (main);

    playButton.setBounds (transport.removeFromLeft (80));
    transport.removeFromLeft (8);
    loopButton.setBounds (transport.removeFromLeft (64));
    transport.removeFromLeft (Theme::margin);
    originalModeButton.setBounds (transport.removeFromLeft (76));
    midiModeButton.setBounds (transport.removeFromLeft (60));
    bothModeButton.setBounds (transport.removeFromLeft (60));
    transport.removeFromLeft (Theme::margin);
    midiOutButton.setBounds (transport.removeFromLeft (92));
    transport.removeFromLeft (Theme::margin);
    sampleInfoLabel.setBounds (transport);

    // Controls row: [sliders] [analysis status + button] [Drag MIDI] [Save MIDI]
    auto controls = controlsArea;
    auto right = controls.removeFromRight (300);
    saveMidiButton.setBounds (right.removeFromRight (110).withSizeKeepingCentre (110, 30));
    right.removeFromRight (8);
    dragMidiButton.setBounds (right.removeFromRight (150).withSizeKeepingCentre (150, 40));
    controls.removeFromRight (Theme::margin);

    auto analysis = controls.removeFromRight (juce::jlimit (180, 260, controls.getWidth() / 3));
    auto analysisTop = analysis.removeFromTop (analysis.getHeight() / 2);
    analyseButton.setBounds (analysisTop.removeFromRight (80).reduced (0, 3));
    analysisTop.removeFromRight (6);
    progressBar.setBounds (analysisTop.reduced (0, 6));
    analysisLabel.setBounds (analysis);
    controls.removeFromRight (Theme::margin);

    const int sliderWidth = controls.getWidth() / 3;
    for (auto [slider, label] : { std::pair { &noteSensSlider, &noteSensLabel },
                                  std::pair { &splitSensSlider, &splitSensLabel },
                                  std::pair { &minLengthSlider, &minLengthLabel } })
    {
        auto column = controls.removeFromLeft (sliderWidth).reduced (4, 0);
        label->setBounds (column.removeFromTop (22));
        slider->setBounds (column.removeFromTop (28));
    }

    statusLabel.setBounds (statusArea.reduced (Theme::margin, 0));

    // Remember the size so it's restored with the project.
    if (isFullyConstructed)
        processor.setEditorSize (getWidth(), getHeight());
}

//==============================================================================
// Loading samples

void SampleScribeEditor::browseForSample()
{
    // Start in the folder of the current sample, if there is one.
    auto startDir = processor.getSampleStatus().file.getParentDirectory();
    if (! startDir.isDirectory())
        startDir = juce::File::getSpecialLocation (juce::File::userMusicDirectory);

    fileChooser = std::make_unique<juce::FileChooser> ("Choose an audio sample", startDir,
                                                       SampleLoader::getSupportedWildcard());

    // Asynchronous: plugins must never block the host with a modal loop.
    fileChooser->launchAsync (juce::FileBrowserComponent::openMode | juce::FileBrowserComponent::canSelectFiles,
                              [this] (const juce::FileChooser& chooser)
                              {
                                  const auto file = chooser.getResult();
                                  if (file.existsAsFile())
                                      processor.loadSample (file);
                              });
}

bool SampleScribeEditor::isInterestedInFileDrag (const juce::StringArray& files)
{
    for (const auto& path : files)
        if (SampleLoader::isSupportedFile (juce::File (path)))
            return true;
    return false;
}

void SampleScribeEditor::fileDragEnter (const juce::StringArray&, int, int)
{
    waveform.setDragHighlight (true);
}

void SampleScribeEditor::fileDragExit (const juce::StringArray&)
{
    waveform.setDragHighlight (false);
}

void SampleScribeEditor::filesDropped (const juce::StringArray& files, int, int)
{
    waveform.setDragHighlight (false);

    // Load the first supported file (one sample at a time).
    for (const auto& path : files)
    {
        const juce::File file (path);
        if (SampleLoader::isSupportedFile (file))
        {
            processor.loadSample (file);
            return;
        }
    }
}

//==============================================================================
// Keeping the display up to date

void SampleScribeEditor::changeListenerCallback (juce::ChangeBroadcaster* source)
{
    if (source == &processor.getNotesChangeBroadcaster())
    {
        refreshNotes();
        updateAnalysisDisplay();
        return;
    }

    refreshSampleDisplay();
    refreshNotes();
    updateTransportButtons();
    updateAnalysisDisplay();
}

void SampleScribeEditor::refreshNotes()
{
    const auto notes = processor.getNotes();
    const auto sample = processor.getCurrentSample();

    // Default view: the analysed region, or the selected region of the sample.
    if (notes != nullptr && notes->regionEndSeconds > notes->regionStartSeconds)
        pianoRoll.setDefaultTimeRange (notes->regionStartSeconds, notes->regionEndSeconds);
    else if (sample != nullptr)
    {
        const auto region = processor.getRegion();
        const auto frames = sample->getRegionFrames (region.startSeconds, region.endSeconds);
        pianoRoll.setDefaultTimeRange (frames.start / sample->sampleRate, frames.end / sample->sampleRate);
    }

    if (notes != shownNotes)
    {
        // Fit the view to brand-new results; keep the user's zoom when only the
        // settings changed (same region).
        const bool sameRegion = notes != nullptr && shownNotes != nullptr
                             && juce::exactlyEqual (notes->regionStartSeconds, shownNotes->regionStartSeconds)
                             && juce::exactlyEqual (notes->regionEndSeconds, shownNotes->regionEndSeconds);
        shownNotes = notes;
        pianoRoll.setNotes (notes, ! sameRegion);
    }

    const bool hasNotes = notes != nullptr && ! notes->notes.empty();
    dragMidiButton.setEnabled (hasNotes);
    saveMidiButton.setEnabled (hasNotes);
    dragMidiButton.repaint();
}

void SampleScribeEditor::updateAnalysisDisplay()
{
    const auto status = processor.getAnalysisStatus();
    const bool hasSample = processor.getCurrentSample() != nullptr;
    analysisRunning = status.state == AnalysisRunner::State::running;

    progressBar.setVisible (analysisRunning);
    analysisProgress = analysisRunning ? status.progress : 0.0;

    analyseButton.setEnabled (hasSample || analysisRunning);
    analyseButton.setButtonText (analysisRunning ? "Cancel" : "Analyse");
    analyseButton.setTooltip (analysisRunning ? "Stop the analysis" : "Analyse the selected part of the sample again");

    juce::String text, rollMessage;
    if (! hasSample)
        rollMessage = "Load a sample to see its notes here.";
    else if (analysisRunning)
    {
        text = "Analysing...";
        rollMessage = "Analysing...";
    }
    else if (status.scheduled)
    {
        text = "Selection changed - analysing shortly...";
        rollMessage = "Analysing shortly...";
    }
    else switch (status.state)
    {
        case AnalysisRunner::State::cancelled:
            text = "Analysis cancelled.";
            rollMessage = "Analysis cancelled. Click Analyse to try again.";
            break;
        case AnalysisRunner::State::failed:
            text = status.errorMessage;
            rollMessage = status.errorMessage;
            break;
        case AnalysisRunner::State::finished:
        case AnalysisRunner::State::idle:
        case AnalysisRunner::State::running:
        default:
            text = describeNotes();
            if (status.state == AnalysisRunner::State::finished)
                text << "  (analysed in " << juce::String (status.analysisSeconds, 1) << " s)";
            rollMessage = processor.getNotes() != nullptr ? "No notes found. Try raising Note sensitivity."
                                                          : "Click Analyse to transcribe the selection.";
            break;
    }

    if (analysisLabel.getText() != text)
        analysisLabel.setText (text, juce::dontSendNotification);
    pianoRoll.setMessage (rollMessage);
}

juce::String SampleScribeEditor::describeNotes() const
{
    const auto notes = processor.getNotes();
    if (notes == nullptr)
        return {};
    const auto n = notes->notes.size();
    return juce::String ((int) n) + (n == 1 ? " note" : " notes");
}

void SampleScribeEditor::settingsChanged()
{
    TranscriptionSettings s;
    s.noteSensitivity  = noteSensSlider.getValue();
    s.splitSensitivity = splitSensSlider.getValue();
    s.minNoteLengthMs  = minLengthSlider.getValue();
    processor.setTranscriptionSettings (s);
}

//==============================================================================
// MIDI export

juce::File SampleScribeEditor::writeMidiForDrag()
{
    const auto notes = processor.getNotes();
    const auto status = processor.getSampleStatus();
    if (notes == nullptr || notes->notes.empty())
        return {};

    // A fresh file in the system temp folder (e.g. %TEMP%\SampleScribe\...).
    auto folder = juce::File::getSpecialLocation (juce::File::tempDirectory).getChildFile ("SampleScribe");
    folder.createDirectory();
    const auto file = folder.getChildFile (MidiExport::suggestedFileName (status.file));

    const auto error = MidiExport::writeMidiFile (file, notes->notes, processor.getExportBpm(),
                                                  notes->regionStartSeconds, status.file.getFileNameWithoutExtension());
    if (error.isNotEmpty())
    {
        analysisLabel.setText (error, juce::dontSendNotification);
        return {};
    }
    return file;
}

void SampleScribeEditor::saveMidi()
{
    const auto notes = processor.getNotes();
    if (notes == nullptr || notes->notes.empty())
        return;

    const auto sampleFile = processor.getSampleStatus().file;
    auto startDir = sampleFile.getParentDirectory();
    if (! startDir.isDirectory())
        startDir = juce::File::getSpecialLocation (juce::File::userDocumentsDirectory);

    fileChooser = std::make_unique<juce::FileChooser> ("Save MIDI file",
                                                       startDir.getChildFile (MidiExport::suggestedFileName (sampleFile)),
                                                       "*.mid");

    fileChooser->launchAsync (juce::FileBrowserComponent::saveMode
                                  | juce::FileBrowserComponent::canSelectFiles
                                  | juce::FileBrowserComponent::warnAboutOverwriting,
                              [this, notes, sampleFile] (const juce::FileChooser& chooser)
                              {
                                  auto file = chooser.getResult();
                                  if (file == juce::File())
                                      return;   // cancelled
                                  if (! file.hasFileExtension ("mid;midi"))
                                      file = file.withFileExtension ("mid");

                                  const auto error = MidiExport::writeMidiFile (file, notes->notes, processor.getExportBpm(),
                                                                                notes->regionStartSeconds,
                                                                                sampleFile.getFileNameWithoutExtension());
                                  analysisLabel.setText (error.isEmpty() ? "Saved " + file.getFileName() : error,
                                                         juce::dontSendNotification);
                              });
}

void SampleScribeEditor::refreshSampleDisplay()
{
    const auto status = processor.getSampleStatus();
    const auto sample = processor.getCurrentSample();

    switch (status.state)
    {
        case SampleScribeProcessor::LoadState::empty:
            waveform.setSample (nullptr);
            waveform.setMessage ("Drop an audio file here\nor click Browse...\n\n"
                                 "WAV, AIFF, FLAC, MP3, OGG", false);
            sampleInfoLabel.setText ("No sample loaded", juce::dontSendNotification);
            break;

        case SampleScribeProcessor::LoadState::loading:
            waveform.setSample (nullptr);
            waveform.setMessage ("Loading " + status.file.getFileName() + "...", false);
            sampleInfoLabel.setText ("Loading...", juce::dontSendNotification);
            break;

        case SampleScribeProcessor::LoadState::failed:
            waveform.setSample (nullptr);
            waveform.setMessage (status.errorMessage + "\n\nDrop another file or click Browse...", true);
            sampleInfoLabel.setText ("Couldn't load sample", juce::dontSendNotification);
            break;

        case SampleScribeProcessor::LoadState::loaded:
            waveform.setSample (sample);
            syncRegionFromProcessor();
            break;
    }
}

void SampleScribeEditor::syncRegionFromProcessor()
{
    // Show the processor's region (it may have been restored from a project).
    if (const auto sample = processor.getCurrentSample())
    {
        const auto region = processor.getRegion();
        const auto frames = sample->getRegionFrames (region.startSeconds, region.endSeconds);
        waveform.setRegionFrames (frames.start, frames.end);

        const auto text = describeSample (*sample, region);
        if (sampleInfoLabel.getText() != text)
            sampleInfoLabel.setText (text, juce::dontSendNotification);
    }
}

juce::String SampleScribeEditor::describeSample (const LoadedSample& s, SampleScribeProcessor::Region region)
{
    juce::String text;
    text << s.file.getFileName()
         << "   |   " << juce::String (s.getLengthSeconds(), 2) << " s"
         << "   |   " << juce::String (s.sampleRate / 1000.0, 1) << " kHz"
         << "   |   " << (s.numFileChannels == 1 ? "mono" : s.numFileChannels == 2 ? "stereo"
                                                   : juce::String (s.numFileChannels) + " ch (first 2 used)");

    const auto selected = s.getRegionFrames (region.startSeconds, region.endSeconds);
    if (selected.start > 0 || selected.end < s.getNumFrames())
        text << "   |   selected " << juce::String (selected.start / s.sampleRate, 2)
             << " - " << juce::String (selected.end / s.sampleRate, 2) << " s";
    else if (! s.isSilent && (s.trimStart > 0 || s.trimEnd < s.getNumFrames()))
        text << "   |   sound from " << juce::String (s.trimStart / s.sampleRate, 2)
             << " to " << juce::String (s.trimEnd / s.sampleRate, 2) << " s";

    return text;
}

void SampleScribeEditor::updateTransportButtons()
{
    const bool hasSample = processor.getCurrentSample() != nullptr;
    auto& player = processor.getSamplePlayer();

    playButton.setEnabled (hasSample);
    playButton.setButtonText (player.isPlaying() ? "Stop" : "Play");
    playButton.setToggleState (player.isPlaying(), juce::dontSendNotification);
    loopButton.setToggleState (player.isLooping(), juce::dontSendNotification);

    const auto mode = processor.getPlaybackMode();
    originalModeButton.setToggleState (mode == SampleScribeProcessor::PlaybackMode::original, juce::dontSendNotification);
    midiModeButton.setToggleState     (mode == SampleScribeProcessor::PlaybackMode::midi,     juce::dontSendNotification);
    bothModeButton.setToggleState     (mode == SampleScribeProcessor::PlaybackMode::both,     juce::dontSendNotification);
    midiOutButton.setToggleState (processor.isMidiOutputEnabled(), juce::dontSendNotification);
}

void SampleScribeEditor::timerCallback()
{
    // If the host restored a project while this window was open, the saved
    // window size may differ from ours: adopt it.
    if (getWidth() != processor.getEditorWidth() || getHeight() != processor.getEditorHeight())
        setSize (processor.getEditorWidth(), processor.getEditorHeight());

    auto& player = processor.getSamplePlayer();
    waveform.setPlayheadFrames (player.isPlaying() ? player.getPositionFrames() : -1.0);

    const auto sample = processor.getCurrentSample();
    pianoRoll.setPlayheadSeconds (player.isPlaying() && sample != nullptr
                                      ? player.getPositionFrames() / sample->sampleRate : -1.0);

    // Settings restored from a project while the window is open.
    if (! (noteSensSlider.isMouseButtonDown() || splitSensSlider.isMouseButtonDown() || minLengthSlider.isMouseButtonDown()))
    {
        const auto s = processor.getTranscriptionSettings();
        noteSensSlider.setValue  (s.noteSensitivity,  juce::dontSendNotification);
        splitSensSlider.setValue (s.splitSensitivity, juce::dontSendNotification);
        minLengthSlider.setValue (s.minNoteLengthMs,  juce::dontSendNotification);
    }

    updateAnalysisDisplay();

    if (! waveform.isMouseButtonDown())
        syncRegionFromProcessor();

    updateTransportButtons();
    updateStatusText();
}

void SampleScribeEditor::updateStatusText()
{
    const auto info = processor.getHostInfo();

    juce::String text;
    text << "Host: " << juce::PluginHostType().getHostDescription();

    if (info.sampleRate > 0.0)
        text << "   |   " << juce::String (info.sampleRate, 0) << " Hz"
             << "   |   block " << info.blockSize;
    else
        text << "   |   audio not running";

    text << "   |   " << juce::String (info.bpm, 1) << " BPM"
         << (info.bpmFromHost ? " (host)" : " (default)");

    if (info.isPlaying)
        text << "   |   playing";

    if (statusLabel.getText() != text)
        statusLabel.setText (text, juce::dontSendNotification);
}
