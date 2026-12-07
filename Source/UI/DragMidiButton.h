#pragma once

#include <juce_gui_basics/juce_gui_basics.h>
#include <functional>
#include "SampleScribeLookAndFeel.h"

//==============================================================================
/**
    "Drag MIDI" handle: press on it and drag out of the plugin window onto a
    DAW track (or the desktop) to drop the transcription as a .mid file.

    When a drag starts it asks `createMidiFile` for the file to drag (the
    editor writes it to the temp folder), then hands it to the operating
    system's drag-and-drop.
*/
class DragMidiButton final : public juce::Component,
                             public juce::SettableTooltipClient
{
public:
    DragMidiButton()
    {
        setMouseCursor (juce::MouseCursor::DraggingHandCursor);
        setTooltip ("Drag this onto a track in your DAW (or onto the desktop) to drop the MIDI.");
    }

    /** Returns the file to drag, or a non-existent file to cancel the drag. */
    std::function<juce::File()> createMidiFile;

    void paint (juce::Graphics& g) override
    {
        auto bounds = getLocalBounds().toFloat().reduced (0.5f);
        const bool enabled = isEnabled();

        auto fill = enabled ? Theme::accentDim : Theme::panel;
        if (enabled && isMouseButtonDown()) fill = fill.brighter (0.25f);
        else if (enabled && isMouseOver())  fill = fill.brighter (0.12f);

        g.setColour (fill);
        g.fillRoundedRectangle (bounds, Theme::cornerRadius);
        g.setColour (enabled ? Theme::accent : Theme::panelOutline);
        g.drawRoundedRectangle (bounds, Theme::cornerRadius, 1.0f);

        // Grip dots on the left, like a handle.
        auto content = bounds.reduced (10.0f, 0.0f);
        const auto grip = content.removeFromLeft (10.0f);
        g.setColour (enabled ? Theme::textPrimary : Theme::textSecondary.withAlpha (0.5f));
        for (int row = 0; row < 3; ++row)
            for (int col = 0; col < 2; ++col)
                g.fillEllipse (grip.getX() + (float) col * 5.0f,
                               grip.getCentreY() - 6.0f + (float) row * 5.0f, 2.5f, 2.5f);

        g.setFont (juce::FontOptions (14.0f, juce::Font::bold));
        g.drawText ("Drag MIDI", content.withTrimmedLeft (6.0f), juce::Justification::centred);
    }

    void mouseEnter (const juce::MouseEvent&) override { repaint(); }
    void mouseExit (const juce::MouseEvent&) override  { repaint(); }
    void mouseDown (const juce::MouseEvent&) override  { dragStarted = false; repaint(); }
    void mouseUp (const juce::MouseEvent&) override    { repaint(); }

    void mouseDrag (const juce::MouseEvent& e) override
    {
        if (dragStarted || ! isEnabled() || e.getDistanceFromDragStart() < 6 || createMidiFile == nullptr)
            return;

        dragStarted = true;
        const auto file = createMidiFile();
        if (! file.existsAsFile())
            return;

        // Hands the file to the OS. (On Windows this returns when the drop is done.)
        juce::DragAndDropContainer::performExternalDragDropOfFiles ({ file.getFullPathName() }, false, this);
    }

private:
    bool dragStarted = false;
};
