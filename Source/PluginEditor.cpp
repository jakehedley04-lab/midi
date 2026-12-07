#include "PluginEditor.h"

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
        }
    };
    waveform.setComponentID ("waveform");
    addAndMakeVisible (waveform);

    playButton.setComponentID ("play");
    playButton.setTooltip ("Play / stop the original sample");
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
    refreshSampleDisplay();
    updateTransportButtons();
    updateStatusText();
    startTimerHz (30);
}

SampleScribeEditor::~SampleScribeEditor()
{
    stopTimer();
    processor.getSampleChangeBroadcaster().removeChangeListener (this);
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
    auto transport = main.removeFromBottom (transportHeight);
    main.removeFromBottom (Theme::margin / 2);
    waveform.setBounds (main);

    transport = transport.reduced (0, 4);
    playButton.setBounds (transport.removeFromLeft (90));
    transport.removeFromLeft (8);
    loopButton.setBounds (transport.removeFromLeft (70));
    transport.removeFromLeft (Theme::margin);
    sampleInfoLabel.setBounds (transport);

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

void SampleScribeEditor::changeListenerCallback (juce::ChangeBroadcaster*)
{
    refreshSampleDisplay();
    updateTransportButtons();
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
}

void SampleScribeEditor::timerCallback()
{
    // If the host restored a project while this window was open, the saved
    // window size may differ from ours: adopt it.
    if (getWidth() != processor.getEditorWidth() || getHeight() != processor.getEditorHeight())
        setSize (processor.getEditorWidth(), processor.getEditorHeight());

    auto& player = processor.getSamplePlayer();
    waveform.setPlayheadFrames (player.isPlaying() ? player.getPositionFrames() : -1.0);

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
