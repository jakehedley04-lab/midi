#include "WaveformView.h"
#include "SampleScribeLookAndFeel.h"

//==============================================================================
void WaveformView::setSample (std::shared_ptr<const LoadedSample> newSample)
{
    if (newSample == sample)
        return;

    sample = std::move (newSample);
    playheadFrames = -1.0;
    regionStart = 0;
    regionEnd   = sample != nullptr ? sample->getNumFrames() : 0;
    hoverHandle = dragHandle = Handle::none;
    setMouseCursor (juce::MouseCursor::NormalCursor);
    rebuildWaveformShape();
    repaint();
}

void WaveformView::setMessage (const juce::String& newMessage, bool isError)
{
    if (newMessage == message && isError == messageIsError)
        return;

    message = newMessage;
    messageIsError = isError;
    repaint();
}

void WaveformView::setPlayheadFrames (double frames)
{
    if (juce::exactlyEqual (frames, playheadFrames))
        return;

    playheadFrames = frames;
    repaint();
}

void WaveformView::setDragHighlight (bool shouldHighlight)
{
    if (shouldHighlight == dragHighlight)
        return;

    dragHighlight = shouldHighlight;
    repaint();
}

void WaveformView::setRegionFrames (int startFrame, int endFrame)
{
    if (startFrame == regionStart && endFrame == regionEnd)
        return;

    regionStart = startFrame;
    regionEnd   = endFrame;
    repaint();
}

void WaveformView::resized()
{
    rebuildWaveformShape();
}

//==============================================================================
juce::Rectangle<float> WaveformView::getWaveArea() const
{
    return getLocalBounds().toFloat().reduced (8.0f, 10.0f);
}

float WaveformView::frameToX (double frame) const
{
    const auto area = getWaveArea();
    const auto numFrames = sample != nullptr ? sample->getNumFrames() : 0;
    if (numFrames <= 0)
        return area.getX();

    return area.getX() + (float) (frame / (double) numFrames) * area.getWidth();
}

void WaveformView::rebuildWaveformShape()
{
    waveformShape.clear();

    if (sample == nullptr || sample->getNumFrames() == 0)
        return;

    const auto area        = getWaveArea();
    const int  numColumns  = juce::jmax (1, (int) area.getWidth());
    const int  numFrames   = sample->getNumFrames();
    const int  numChannels = sample->audio.getNumChannels();
    const int  bucket      = LoadedSample::overviewBucketSize;
    const double framesPerColumn = (double) numFrames / numColumns;

    // Scale so the loudest peak nearly fills the height.
    const float peak      = juce::jmax (sample->peakLevel, 1.0e-6f);
    const float halfH     = area.getHeight() * 0.5f;
    const float centreY   = area.getCentreY();
    const float scale     = 0.95f * halfH / peak;

    for (int col = 0; col < numColumns; ++col)
    {
        const int start = (int) (col * framesPerColumn);
        const int end   = juce::jmax (start + 1, juce::jmin (numFrames, (int) ((col + 1) * framesPerColumn)));

        float lo = 0.0f, hi = 0.0f;

        if (framesPerColumn >= bucket)
        {
            // Zoomed out: combine the precomputed min/max buckets.
            const int b0 = start / bucket;
            const int b1 = juce::jmin ((int) sample->overviewMin.size(), (end + bucket - 1) / bucket);
            for (int b = b0; b < b1; ++b)
            {
                lo = juce::jmin (lo, sample->overviewMin[(size_t) b]);
                hi = juce::jmax (hi, sample->overviewMax[(size_t) b]);
            }
        }
        else
        {
            // Zoomed in (short sample, wide window): read the audio directly.
            for (int ch = 0; ch < numChannels; ++ch)
            {
                const auto range = juce::FloatVectorOperations::findMinAndMax (
                                       sample->audio.getReadPointer (ch, start), end - start);
                lo = juce::jmin (lo, range.getStart());
                hi = juce::jmax (hi, range.getEnd());
            }
        }

        const float top    = centreY - hi * scale;
        const float bottom = centreY - lo * scale;
        waveformShape.addWithoutMerging ({ area.getX() + (float) col, top,
                                           1.0f, juce::jmax (1.0f, bottom - top) });
    }
}

//==============================================================================
void WaveformView::paint (juce::Graphics& g)
{
    const auto bounds = getLocalBounds().toFloat().reduced (0.5f);

    g.setColour (Theme::panel);
    g.fillRoundedRectangle (bounds, Theme::cornerRadius);

    if (sample == nullptr)
    {
        g.setColour (messageIsError ? Theme::warning : Theme::textSecondary);
        g.setFont (juce::FontOptions (15.0f));
        g.drawFittedText (message, getLocalBounds().reduced (Theme::margin * 2),
                          juce::Justification::centred, 6);
    }
    else
    {
        const auto area = getWaveArea();

        // Centre line
        g.setColour (Theme::panelOutline);
        g.drawHorizontalLine ((int) area.getCentreY(), area.getX(), area.getRight());

        // Waveform
        g.setColour (Theme::accent.withAlpha (0.85f));
        g.fillRectList (waveformShape);

        // Dim the silent parts outside the trimmed region.
        if (! sample->isSilent)
        {
            const float trimX0 = frameToX (sample->trimStart);
            const float trimX1 = frameToX (sample->trimEnd);

            g.setColour (Theme::panel.withAlpha (0.7f));
            g.fillRect (juce::Rectangle<float>::leftTopRightBottom (area.getX(), area.getY(), trimX0, area.getBottom()));
            g.fillRect (juce::Rectangle<float>::leftTopRightBottom (trimX1, area.getY(), area.getRight(), area.getBottom()));

            g.setColour (Theme::accentDim);
            g.drawVerticalLine ((int) trimX0, area.getY(), area.getBottom());
            g.drawVerticalLine ((int) trimX1, area.getY(), area.getBottom());
        }
        else
        {
            g.setColour (Theme::warning);
            g.setFont (juce::FontOptions (14.0f));
            g.drawText ("This sample is silent", getLocalBounds(), juce::Justification::centred);
        }

        // Grey out everything outside the selected region, then draw its handles.
        const float regionX0 = frameToX (regionStart);
        const float regionX1 = frameToX (regionEnd);

        g.setColour (Theme::background.withAlpha (0.75f));
        g.fillRect (juce::Rectangle<float>::leftTopRightBottom (area.getX(), area.getY(), regionX0, area.getBottom()));
        g.fillRect (juce::Rectangle<float>::leftTopRightBottom (regionX1, area.getY(), area.getRight(), area.getBottom()));

        drawHandle (g, regionX0, hoverHandle == Handle::start || dragHandle == Handle::start);
        drawHandle (g, regionX1, hoverHandle == Handle::end   || dragHandle == Handle::end);

        // Small usage hint in the corner
        g.setColour (Theme::textSecondary.withAlpha (0.7f));
        g.setFont (juce::FontOptions (11.0f));
        g.drawText ("drag the edges to choose what to analyse  -  double-click to reset",
                    getLocalBounds().reduced (12, 4).removeFromBottom (14),
                    juce::Justification::centredRight);

        // Playhead
        if (playheadFrames >= 0.0)
        {
            g.setColour (Theme::textPrimary);
            g.fillRect (juce::Rectangle<float> (frameToX (playheadFrames) - 1.0f, area.getY(), 2.0f, area.getHeight()));
        }
    }

    // Border (highlighted while a file is dragged over the window)
    if (dragHighlight)
    {
        g.setColour (Theme::accent.withAlpha (0.12f));
        g.fillRoundedRectangle (bounds, Theme::cornerRadius);
        g.setColour (Theme::accent);
        g.drawRoundedRectangle (bounds.reduced (1.0f), Theme::cornerRadius, 2.0f);
        g.setFont (juce::FontOptions (16.0f, juce::Font::bold));
        g.drawText ("Drop to load", getLocalBounds(), juce::Justification::centred);
    }
    else
    {
        g.setColour (Theme::panelOutline);
        g.drawRoundedRectangle (bounds, Theme::cornerRadius, 1.0f);
    }
}

//==============================================================================
// Region handles

void WaveformView::drawHandle (juce::Graphics& g, float x, bool isActive) const
{
    const auto area   = getWaveArea();
    const auto colour = isActive ? Theme::accent : Theme::textPrimary.withAlpha (0.8f);

    // Vertical line across the waveform
    g.setColour (colour);
    g.fillRect (juce::Rectangle<float> (x - 1.0f, area.getY(), 2.0f, area.getHeight()));

    // Grab tabs at the top and bottom, with two grip lines
    for (const float tabY : { area.getY(), area.getBottom() - 18.0f })
    {
        const juce::Rectangle<float> tab (x - 5.0f, tabY, 10.0f, 18.0f);
        g.setColour (colour);
        g.fillRoundedRectangle (tab, 2.5f);
        g.setColour (Theme::panel);
        g.drawVerticalLine ((int) x - 2, tab.getY() + 4.0f, tab.getBottom() - 4.0f);
        g.drawVerticalLine ((int) x + 1, tab.getY() + 4.0f, tab.getBottom() - 4.0f);
    }
}

double WaveformView::xToFrame (float x) const
{
    const auto area = getWaveArea();
    if (sample == nullptr || area.getWidth() <= 0.0f)
        return 0.0;

    const double proportion = juce::jlimit (0.0, 1.0, (double) ((x - area.getX()) / area.getWidth()));
    return proportion * sample->getNumFrames();
}

WaveformView::Handle WaveformView::handleAt (float x) const
{
    if (sample == nullptr)
        return Handle::none;

    const float distStart = std::abs (x - frameToX (regionStart));
    const float distEnd   = std::abs (x - frameToX (regionEnd));

    // If both are within reach (tiny region), pick the closer one.
    if (distStart <= handleGrabDistance && distStart <= distEnd) return Handle::start;
    if (distEnd   <= handleGrabDistance)                         return Handle::end;
    return Handle::none;
}

void WaveformView::setHoverHandle (Handle h)
{
    if (h == hoverHandle)
        return;

    hoverHandle = h;
    setMouseCursor (h != Handle::none ? juce::MouseCursor::LeftRightResizeCursor
                                      : juce::MouseCursor::NormalCursor);
    repaint();
}

void WaveformView::mouseMove (const juce::MouseEvent& e)
{
    if (dragHandle == Handle::none)
        setHoverHandle (handleAt (e.position.x));
}

void WaveformView::mouseExit (const juce::MouseEvent&)
{
    if (dragHandle == Handle::none)
        setHoverHandle (Handle::none);
}

void WaveformView::mouseDown (const juce::MouseEvent& e)
{
    dragHandle = handleAt (e.position.x);
}

void WaveformView::mouseDrag (const juce::MouseEvent& e)
{
    if (dragHandle == Handle::none || sample == nullptr)
        return;

    // Keep at least 10 ms selected so there is always something to analyse.
    const int minLength = juce::jmax (1, (int) (sample->sampleRate * 0.010));
    const int numFrames = sample->getNumFrames();
    const int frame     = (int) std::round (xToFrame (e.position.x));

    int newStart = regionStart, newEnd = regionEnd;
    if (dragHandle == Handle::start)
        newStart = juce::jlimit (0, juce::jmax (0, regionEnd - minLength), frame);
    else
        newEnd = juce::jlimit (juce::jmin (numFrames, regionStart + minLength), numFrames, frame);

    if (newStart != regionStart || newEnd != regionEnd)
    {
        setRegionFrames (newStart, newEnd);
        if (onRegionChanged)
            onRegionChanged (regionStart, regionEnd);
    }
}

void WaveformView::mouseUp (const juce::MouseEvent& e)
{
    dragHandle = Handle::none;
    setHoverHandle (handleAt (e.position.x));
    repaint();
}

void WaveformView::mouseDoubleClick (const juce::MouseEvent&)
{
    // Reset to the whole sample.
    if (sample == nullptr)
        return;

    setRegionFrames (0, sample->getNumFrames());
    if (onRegionChanged)
        onRegionChanged (regionStart, regionEnd);
}
