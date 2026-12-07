#include "PluginProcessor.h"
#include "PluginEditor.h"

namespace
{
    // Names used inside the saved project data.
    const juce::Identifier stateTag        { "SampleScribeState" };
    const juce::Identifier versionAttr     { "version" };
    const juce::Identifier editorWidthAttr { "editorWidth" };
    const juce::Identifier editorHeightAttr{ "editorHeight" };
}

//==============================================================================
SampleScribeProcessor::SampleScribeProcessor()
    : AudioProcessor (BusesProperties()
                          // Instrument: stereo output only, no audio input.
                          .withOutput ("Output", juce::AudioChannelSet::stereo(), true))
{
}

//==============================================================================
void SampleScribeProcessor::prepareToPlay (double sampleRate, int samplesPerBlock)
{
    currentSampleRate.store (sampleRate);
    currentBlockSize.store (samplesPerBlock);
}

void SampleScribeProcessor::releaseResources()
{
    // Nothing allocated for playback yet.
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

    // Nothing to play yet: output silence.
    buffer.clear();

    // We don't echo incoming MIDI back to the host. From Phase 3 on, this
    // buffer is where transcribed notes are written for VST3 MIDI output.
    midiMessages.clear();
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
    state.setProperty (versionAttr,      stateVersion,       nullptr);
    state.setProperty (editorWidthAttr,  getEditorWidth(),   nullptr);
    state.setProperty (editorHeightAttr, getEditorHeight(),  nullptr);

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

    setEditorSize (state.getProperty (editorWidthAttr,  defaultEditorWidth),
                   state.getProperty (editorHeightAttr, defaultEditorHeight));

    // If the editor is open, it notices the new size on its next timer tick
    // and resizes itself (see SampleScribeEditor::timerCallback).
}

//==============================================================================
// JUCE calls this to create a new instance of the plugin.
juce::AudioProcessor* JUCE_CALLTYPE createPluginFilter()
{
    return new SampleScribeProcessor();
}
