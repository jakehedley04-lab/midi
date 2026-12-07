#include "WaveformView.h"
#include "SampleScribeLookAndFeel.h"

//==============================================================================
void WaveformView::setSample (std::shared_ptr<const LoadedSample> newSample)
{
    if (newSample == sample)
        return;

    sample = std::move (newSample);
    playheadFrames = -1.0;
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
