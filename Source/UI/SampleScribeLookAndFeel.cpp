#include "SampleScribeLookAndFeel.h"

SampleScribeLookAndFeel::SampleScribeLookAndFeel()
    : juce::LookAndFeel_V4 (juce::LookAndFeel_V4::ColourScheme {
          Theme::background,     // windowBackground
          Theme::panel,          // widgetBackground
          Theme::panel,          // menuBackground
          Theme::panelOutline,   // outline
          Theme::textPrimary,    // defaultText
          Theme::panel,          // defaultFill
          Theme::textPrimary,    // highlightedText
          Theme::accentDim,      // highlightedFill
          Theme::textPrimary })  // menuText
{
    setColour (juce::ResizableWindow::backgroundColourId, Theme::background);
    setColour (juce::Label::textColourId,                 Theme::textPrimary);
    setColour (juce::TextButton::buttonColourId,          Theme::panel);
    setColour (juce::TextButton::buttonOnColourId,        Theme::accentDim);
    setColour (juce::TextButton::textColourOffId,         Theme::textPrimary);
    setColour (juce::TextButton::textColourOnId,          Theme::textPrimary);
    setColour (juce::Slider::thumbColourId,               Theme::accent);
    setColour (juce::Slider::trackColourId,               Theme::accentDim);
    setColour (juce::Slider::backgroundColourId,          Theme::background);
    setColour (juce::Slider::textBoxTextColourId,         Theme::textPrimary);
    setColour (juce::Slider::textBoxBackgroundColourId,   Theme::background);
    setColour (juce::Slider::textBoxOutlineColourId,      Theme::panelOutline);
    setColour (juce::ToggleButton::textColourId,          Theme::textPrimary);
    setColour (juce::ToggleButton::tickColourId,          Theme::accent);
    setColour (juce::ToggleButton::tickDisabledColourId,  Theme::textSecondary);
    setColour (juce::TooltipWindow::backgroundColourId,   Theme::header);
    setColour (juce::TooltipWindow::textColourId,         Theme::textPrimary);
    setColour (juce::TooltipWindow::outlineColourId,      Theme::panelOutline);
    setColour (juce::ComboBox::backgroundColourId,        Theme::panel);
    setColour (juce::ComboBox::outlineColourId,           Theme::panelOutline);
    setColour (juce::ProgressBar::foregroundColourId,     Theme::accent);
    setColour (juce::ProgressBar::backgroundColourId,     Theme::background);
}

void SampleScribeLookAndFeel::drawButtonBackground (juce::Graphics& g, juce::Button& button,
                                                    const juce::Colour& backgroundColour,
                                                    bool isMouseOverButton, bool isButtonDown)
{
    // Flat rounded buttons that brighten slightly on hover and press.
    auto bounds = button.getLocalBounds().toFloat().reduced (0.5f);

    auto fill = backgroundColour;
    if (isButtonDown)
        fill = fill.brighter (0.25f);
    else if (isMouseOverButton)
        fill = fill.brighter (0.12f);

    if (! button.isEnabled())
        fill = fill.withMultipliedAlpha (0.5f);

    g.setColour (fill);
    g.fillRoundedRectangle (bounds, Theme::cornerRadius);

    g.setColour (Theme::panelOutline);
    g.drawRoundedRectangle (bounds, Theme::cornerRadius, 1.0f);
}
