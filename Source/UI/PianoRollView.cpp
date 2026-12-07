#include "PianoRollView.h"
#include "SampleScribeLookAndFeel.h"
#include <cmath>

namespace
{
    bool isBlackKey (int pitch) noexcept
    {
        const int pc = ((pitch % 12) + 12) % 12;
        return pc == 1 || pc == 3 || pc == 6 || pc == 8 || pc == 10;
    }

    /** A "nice" grid spacing (1, 2, 5 x 10^n seconds) for roughly `targetSeconds`. */
    double niceStep (double targetSeconds)
    {
        const double p = std::pow (10.0, std::floor (std::log10 (targetSeconds)));
        for (double m : { 1.0, 2.0, 5.0, 10.0 })
            if (m * p >= targetSeconds)
                return m * p;
        return 10.0 * p;
    }
}

//==============================================================================
PianoRollView::PianoRollView()
{
    setOpaque (true);
    setMessage ("Load a sample to see its notes here.");
}

void PianoRollView::setNotes (std::shared_ptr<const NoteSet> newNotes, bool fitView)
{
    notes = std::move (newNotes);
    hovered = nullptr;
    if (fitView)
        fitToContent();
    repaint();
}

void PianoRollView::setDefaultTimeRange (double startSeconds, double endSeconds)
{
    if (endSeconds <= startSeconds)
        endSeconds = startSeconds + 1.0;

    if (juce::exactlyEqual (startSeconds, defaultStart) && juce::exactlyEqual (endSeconds, defaultEnd))
        return;

    defaultStart = startSeconds;
    defaultEnd   = endSeconds;
    viewStart = defaultStart;
    viewEnd   = defaultEnd;
    repaint();
}

void PianoRollView::setMessage (const juce::String& newMessage)
{
    if (message != newMessage)
    {
        message = newMessage;
        repaint();
    }
}

void PianoRollView::setPlayheadSeconds (double seconds)
{
    if (! juce::exactlyEqual (seconds, playhead))
    {
        playhead = seconds;
        repaint();
    }
}

void PianoRollView::fitToContent()
{
    viewStart = defaultStart;
    viewEnd   = defaultEnd;

    if (notes != nullptr && ! notes->notes.empty())
    {
        int lo = 127, hi = 0;
        for (const auto& n : notes->notes)
        {
            lo = juce::jmin (lo, n.pitch);
            hi = juce::jmax (hi, n.pitch);
        }
        lowPitch  = lo - 2;
        highPitch = hi + 3;
    }
    else
    {
        lowPitch = 48;
        highPitch = 84;
    }

    // Keep at least two octaves visible, centred on the notes.
    if (highPitch - lowPitch < minVisibleSemitones)
    {
        const double centre = 0.5 * (lowPitch + highPitch);
        lowPitch  = centre - minVisibleSemitones / 2.0;
        highPitch = centre + minVisibleSemitones / 2.0;
    }
    clampView();
}

void PianoRollView::clampView()
{
    // Pitch: stay inside MIDI 0..127.
    const double span = juce::jlimit ((double) minVisibleSemitones, 128.0, highPitch - lowPitch);
    lowPitch  = juce::jlimit (0.0, 128.0 - span, lowPitch);
    highPitch = lowPitch + span;

    // Time: at least 50 ms visible.
    if (viewEnd - viewStart < 0.05)
        viewEnd = viewStart + 0.05;
}

//==============================================================================
juce::Rectangle<int> PianoRollView::getRollArea() const
{
    return getLocalBounds().withTrimmedLeft (keyboardWidth);
}

float PianoRollView::timeToX (double seconds) const
{
    const auto area = getRollArea();
    return (float) area.getX() + (float) ((seconds - viewStart) / (viewEnd - viewStart) * area.getWidth());
}

double PianoRollView::xToTime (float x) const
{
    const auto area = getRollArea();
    return viewStart + (double) (x - (float) area.getX()) / juce::jmax (1, area.getWidth()) * (viewEnd - viewStart);
}

float PianoRollView::rowHeight() const
{
    return (float) getHeight() / (float) (highPitch - lowPitch);
}

float PianoRollView::pitchToY (double pitch) const
{
    // Row of `pitch` spans [pitch, pitch + 1) semitones; higher notes at the top.
    return (float) ((highPitch - (pitch + 1.0)) * rowHeight());
}

const NoteEvent* PianoRollView::noteAt (juce::Point<float> position) const
{
    if (notes == nullptr || ! getRollArea().toFloat().contains (position))
        return nullptr;

    const double t = xToTime (position.x);
    const int pitch = (int) std::floor (highPitch - position.y / rowHeight());

    for (const auto& n : notes->notes)
        if (n.pitch == pitch && t >= n.startSeconds && t < n.endSeconds)
            return &n;
    return nullptr;
}

juce::String PianoRollView::noteName (int pitch)
{
    return juce::MidiMessage::getMidiNoteName (pitch, true, true, 3);   // C3 = MIDI 60
}

//==============================================================================
void PianoRollView::paint (juce::Graphics& g)
{
    g.fillAll (Theme::panel);
    const auto roll = getRollArea();
    const float rh = rowHeight();

    // Row backgrounds: black-key rows darker, a line under every C.
    for (int p = (int) std::floor (lowPitch); p < (int) std::ceil (highPitch); ++p)
    {
        const float y = pitchToY (p);
        if (isBlackKey (p))
        {
            g.setColour (Theme::background.withAlpha (0.55f));
            g.fillRect ((float) roll.getX(), y, (float) roll.getWidth(), rh);
        }
        if (p % 12 == 0)
        {
            g.setColour (Theme::panelOutline);
            g.drawHorizontalLine ((int) (y + rh), (float) roll.getX(), (float) roll.getRight());
        }
    }

    // Time grid
    const double step = niceStep ((viewEnd - viewStart) / juce::jmax (1.0, roll.getWidth() / 90.0));
    g.setFont (juce::FontOptions (11.0f));
    for (double t = std::ceil (viewStart / step) * step; t <= viewEnd; t += step)
    {
        const float x = timeToX (t);
        g.setColour (Theme::panelOutline.withAlpha (0.8f));
        g.drawVerticalLine ((int) x, 0.0f, (float) getHeight());
        g.setColour (Theme::textSecondary.withAlpha (0.7f));
        g.drawText (juce::String (t, step < 0.1 ? 2 : (step < 1.0 ? 1 : 0)) + " s",
                    (int) x + 3, 2, 60, 14, juce::Justification::left);
    }

    // Notes
    if (notes != nullptr)
    {
        for (const auto& n : notes->notes)
        {
            const float x1 = timeToX (n.startSeconds), x2 = timeToX (n.endSeconds);
            if (x2 < (float) roll.getX() || x1 > (float) roll.getRight())
                continue;
            if (n.pitch < lowPitch - 1 || n.pitch > highPitch)
                continue;

            const auto r = juce::Rectangle<float> (x1, pitchToY (n.pitch), juce::jmax (2.0f, x2 - x1), rh)
                               .reduced (0.0f, rh > 6.0f ? 1.0f : 0.0f);
            const float alpha = 0.30f + 0.70f * juce::jlimit (0.0f, 1.0f, n.confidence);
            g.setColour (Theme::accent.withAlpha (alpha));
            g.fillRoundedRectangle (r, juce::jmin (3.0f, r.getHeight() * 0.3f));

            if (&n == hovered)
            {
                g.setColour (Theme::textPrimary);
                g.drawRoundedRectangle (r, juce::jmin (3.0f, r.getHeight() * 0.3f), 1.5f);
            }
        }
    }

    // Playhead
    if (playhead >= 0.0)
    {
        const float x = timeToX (playhead);
        if (x >= (float) roll.getX() && x <= (float) roll.getRight())
        {
            g.setColour (Theme::textPrimary);
            g.drawLine (x, 0.0f, x, (float) getHeight(), 1.5f);
        }
    }

    // Keyboard
    const auto keys = getLocalBounds().removeFromLeft (keyboardWidth);
    g.setColour (Theme::header);
    g.fillRect (keys);
    for (int p = (int) std::floor (lowPitch); p < (int) std::ceil (highPitch); ++p)
    {
        const float y = pitchToY (p);
        const auto key = juce::Rectangle<float> ((float) keys.getX(), y, (float) keys.getWidth(), rh);
        g.setColour (isBlackKey (p) ? juce::Colour (0xff2a2d33) : juce::Colour (0xffc9ccd1));
        g.fillRect (isBlackKey (p) ? key.withWidth (key.getWidth() * 0.62f) : key.reduced (0.0f, 0.5f));

        if (p % 12 == 0 && rh >= 4.0f)
        {
            g.setColour (Theme::background);
            g.setFont (juce::FontOptions (juce::jlimit (9.0f, 12.0f, rh)));
            g.drawText (noteName (p), key.withTrimmedRight (3.0f), juce::Justification::centredRight);
        }
    }
    g.setColour (Theme::panelOutline);
    g.drawVerticalLine (keys.getRight() - 1, 0.0f, (float) getHeight());

    // Message (when there's nothing to show)
    if ((notes == nullptr || notes->notes.empty()) && message.isNotEmpty())
    {
        g.setColour (Theme::textSecondary);
        g.setFont (juce::FontOptions (15.0f));
        g.drawFittedText (message, roll.reduced (20), juce::Justification::centred, 4);
    }

    g.setColour (Theme::panelOutline);
    g.drawRect (getLocalBounds());
}

void PianoRollView::resized()
{
    clampView();
}

//==============================================================================
void PianoRollView::mouseMove (const juce::MouseEvent& e)
{
    const auto* n = noteAt (e.position);
    if (n == hovered)
        return;

    hovered = n;
    if (n != nullptr)
        setTooltip (noteName (n->pitch) + "   (MIDI " + juce::String (n->pitch) + ")\n"
                    + "Start " + juce::String (n->startSeconds, 3) + " s,  length "
                    + juce::String ((n->endSeconds - n->startSeconds) * 1000.0, 0) + " ms\n"
                    + "Velocity " + juce::String (n->getMidiVelocity())
                    + ",  confidence " + juce::String (juce::roundToInt (n->confidence * 100.0f)) + "%");
    else
        setTooltip ("Scroll: move up/down.  Shift+scroll: move left/right.  "
                    "Ctrl+scroll: zoom.  Double-click: show all.");
    repaint();
}

void PianoRollView::mouseExit (const juce::MouseEvent&)
{
    if (hovered != nullptr)
    {
        hovered = nullptr;
        repaint();
    }
}

void PianoRollView::mouseDoubleClick (const juce::MouseEvent&)
{
    fitToContent();
    repaint();
}

void PianoRollView::mouseWheelMove (const juce::MouseEvent& e, const juce::MouseWheelDetails& wheel)
{
    const float delta = std::abs (wheel.deltaY) > std::abs (wheel.deltaX) ? wheel.deltaY : -wheel.deltaX;

    if (e.mods.isCommandDown())
    {
        // Zoom in time around the mouse.
        const double anchor = xToTime (e.position.x);
        const double factor = std::pow (0.8, delta * 4.0);
        viewStart = anchor - (anchor - viewStart) * factor;
        viewEnd   = anchor + (viewEnd - anchor) * factor;
    }
    else if (e.mods.isShiftDown() || std::abs (wheel.deltaX) > std::abs (wheel.deltaY))
    {
        const double shift = -delta * 0.25 * (viewEnd - viewStart);
        viewStart += shift;
        viewEnd   += shift;
    }
    else
    {
        const double shift = delta * 0.15 * (highPitch - lowPitch);
        lowPitch  += shift;
        highPitch += shift;
    }

    clampView();
    repaint();
}
