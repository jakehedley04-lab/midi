#pragma once

#include <juce_gui_basics/juce_gui_basics.h>
#include <functional>
#include <memory>
#include "Engine/LoadedSample.h"

//==============================================================================
/**
    Draws the loaded sample's waveform.

    * The waveform is scaled to the sample's peak so quiet samples are visible.
    * Leading/trailing silence (outside the trimmed region) is dimmed.
    * A vertical line shows the playback position.
    * Two handles at the edges let the user drag in the start and end of the
      region to play/analyse; double-click resets to the whole sample.
    * With no sample it shows a message instead (e.g. "Drop an audio file here").

    The waveform shape is computed once per size/sample change and cached, so
    repainting for the moving playhead is cheap.
*/
class WaveformView final : public juce::Component,
                           public juce::SettableTooltipClient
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

    /** Shows the selected region, in sample frames [start, end). */
    void setRegionFrames (int startFrame, int endFrame);

    /** Called while the user drags a handle (or double-clicks to reset),
        with the new region in sample frames. */
    std::function<void (int startFrame, int endFrame)> onRegionChanged;

    void paint (juce::Graphics&) override;
    void resized() override;

    void mouseMove (const juce::MouseEvent&) override;
    void mouseExit (const juce::MouseEvent&) override;
    void mouseDown (const juce::MouseEvent&) override;
    void mouseDrag (const juce::MouseEvent&) override;
    void mouseUp (const juce::MouseEvent&) override;
    void mouseDoubleClick (const juce::MouseEvent&) override;

private:
    enum class Handle { none, start, end };

    Handle handleAt (float x) const;
    double xToFrame (float x) const;
    void   setHoverHandle (Handle);
    void   drawHandle (juce::Graphics&, float x, bool isActive) const;

    void rebuildWaveformShape();
    juce::Rectangle<float> getWaveArea() const;
    float frameToX (double frame) const;

    std::shared_ptr<const LoadedSample> sample;
    juce::String message;
    bool   messageIsError  = false;
    double playheadFrames  = -1.0;
    bool   dragHighlight   = false;

    int    regionStart     = 0;   // selected region, sample frames
    int    regionEnd       = 0;
    Handle hoverHandle     = Handle::none;
    Handle dragHandle      = Handle::none;

    static constexpr float handleGrabDistance = 8.0f;  // pixels either side of a handle

    juce::RectangleList<float> waveformShape;   // cached vertical bars, one per pixel column

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (WaveformView)
};
