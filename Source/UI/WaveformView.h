#pragma once

#include <juce_gui_basics/juce_gui_basics.h>
#include <memory>
#include "Engine/LoadedSample.h"

//==============================================================================
/**
    Draws the loaded sample's waveform.

    * The waveform is scaled to the sample's peak so quiet samples are visible.
    * Leading/trailing silence (outside the trimmed region) is dimmed.
    * A vertical line shows the playback position.
    * With no sample it shows a message instead (e.g. "Drop an audio file here").

    The waveform shape is computed once per size/sample change and cached, so
    repainting for the moving playhead is cheap.
*/
class WaveformView final : public juce::Component
{
public:
    WaveformView() = default;

    /** Shows `sample`, or the message if `sample` is nullptr. */
    void setSample (std::shared_ptr<const LoadedSample> sample);

    /** Text shown when there's no sample; `isError` draws it in the warning colour. */
    void setMessage (const juce::String& message, bool isError);

    /** Playhead position in sample frames, or a negative value to hide it. */
    void setPlayheadFrames (double frames);

    /** Highlights the view while a file is being dragged over the window. */
    void setDragHighlight (bool shouldHighlight);

    void paint (juce::Graphics&) override;
    void resized() override;

private:
    void rebuildWaveformShape();
    juce::Rectangle<float> getWaveArea() const;
    float frameToX (double frame) const;

    std::shared_ptr<const LoadedSample> sample;
    juce::String message;
    bool   messageIsError  = false;
    double playheadFrames  = -1.0;
    bool   dragHighlight   = false;

    juce::RectangleList<float> waveformShape;   // cached vertical bars, one per pixel column

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (WaveformView)
};
