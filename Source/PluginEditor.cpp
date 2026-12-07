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

    statusLabel.setFont (juce::FontOptions (12.0f));
    statusLabel.setColour (juce::Label::textColourId, Theme::textSecondary);
    statusLabel.setJustificationType (juce::Justification::centredLeft);
    addAndMakeVisible (statusLabel);

    // Resizable window; the size is remembered with the DAW project.
    setResizable (true, true);
    setResizeLimits (SampleScribeProcessor::minEditorWidth, SampleScribeProcessor::minEditorHeight,
                     SampleScribeProcessor::maxEditorWidth, SampleScribeProcessor::maxEditorHeight);
    setSize (processor.getEditorWidth(), processor.getEditorHeight());

    updateStatusText();
    startTimerHz (4);
}

SampleScribeEditor::~SampleScribeEditor()
{
    stopTimer();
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

    // Main panel (the drop zone, waveform and piano roll will live here)
    const auto panel = mainArea.toFloat().reduced (0.5f);
    g.setColour (Theme::panel);
    g.fillRoundedRectangle (panel, Theme::cornerRadius);
    g.setColour (Theme::panelOutline);
    g.drawRoundedRectangle (panel, Theme::cornerRadius, 1.0f);

    g.setColour (Theme::textSecondary);
    g.setFont (juce::FontOptions (15.0f));
    g.drawFittedText ("SampleScribe is loaded and running.\n"
                      "Sample loading arrives in the next build (Phase 2).",
                      mainArea.reduced (Theme::margin), juce::Justification::centred, 3);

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
    mainArea   = area.reduced (Theme::margin);

    auto header = headerArea.reduced (Theme::margin, 0);
    titleLabel.setBounds (header.removeFromLeft (150));
    versionLabel.setBounds (header);

    statusLabel.setBounds (statusArea.reduced (Theme::margin, 0));

    // Remember the size so it's restored with the project.
    processor.setEditorSize (getWidth(), getHeight());
}

//==============================================================================
void SampleScribeEditor::timerCallback()
{
    // If the host restored a project while this window was open, the saved
    // window size may differ from ours: adopt it.
    if (getWidth() != processor.getEditorWidth() || getHeight() != processor.getEditorHeight())
        setSize (processor.getEditorWidth(), processor.getEditorHeight());

    updateStatusText();
}

void SampleScribeEditor::updateStatusText()
{
    const auto info = processor.getHostInfo();

    juce::String text;
    if (processor.wrapperType == juce::AudioProcessor::wrapperType_Standalone)
        text << "Standalone app";
    else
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
