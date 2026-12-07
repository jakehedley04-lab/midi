#pragma once

#include <juce_audio_basics/juce_audio_basics.h>
#include <juce_gui_basics/juce_gui_basics.h>
#include <memory>

#include "Playback/NoteSet.h"

//==============================================================================
/**
    Shows the transcribed notes as a piano roll.

      * Each note is a bar; stronger colour = the model is more confident.
      * Keyboard down the left side; C notes are labelled.
      * Mouse wheel: scroll up/down.  Shift + wheel: scroll left/right.
        Ctrl (Cmd on Mac) + wheel: zoom in/out in time.  Double-click: show everything.
      * Hover over a note to see its details.
*/
class PianoRollView final : public juce::Component,
                            public juce::SettableTooltipClient
{
public:
    PianoRollView();

    /** New notes. If `fitView` the view zooms to show all of them. */
    void setNotes (std::shared_ptr<const NoteSet> notes, bool fitView);

    /** The time span (seconds in the sample) shown when fitting the view. */
    void setDefaultTimeRange (double startSeconds, double endSeconds);

    /** Text shown in the middle when there are no notes (e.g. "Analysing..."). */
    void setMessage (const juce::String& message);

    /** Playhead position in seconds in the sample, or < 0 to hide it. */
    void setPlayheadSeconds (double seconds);

    void paint (juce::Graphics&) override;
    void resized() override;
    void mouseMove (const juce::MouseEvent&) override;
    void mouseExit (const juce::MouseEvent&) override;
    void mouseDoubleClick (const juce::MouseEvent&) override;
    void mouseWheelMove (const juce::MouseEvent&, const juce::MouseWheelDetails&) override;

private:
    void fitToContent();
    void clampView();

    juce::Rectangle<int> getRollArea() const;
    float timeToX (double seconds) const;
    double xToTime (float x) const;
    float pitchToY (double pitch) const;     // top edge of the pitch's row
    float rowHeight() const;
    const NoteEvent* noteAt (juce::Point<float> position) const;

    static juce::String noteName (int pitch);

    std::shared_ptr<const NoteSet> notes;
    juce::String message;
    double playhead = -1.0;

    double defaultStart = 0.0, defaultEnd = 1.0;   // time span to fit
    double viewStart = 0.0, viewEnd = 1.0;         // visible time span, seconds
    double lowPitch = 48.0, highPitch = 84.0;      // visible pitch span (bottom..top), semitones

    const NoteEvent* hovered = nullptr;

    static constexpr int keyboardWidth = 44;
    static constexpr int minVisibleSemitones = 24;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (PianoRollView)
};
