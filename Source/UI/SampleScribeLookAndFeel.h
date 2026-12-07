#pragma once

#include <juce_gui_basics/juce_gui_basics.h>

//==============================================================================
/**
    The SampleScribe colour palette. Every UI component should take its
    colours from here so the whole plugin stays visually consistent.
*/
namespace Theme
{
    inline const juce::Colour background     { 0xff16181d };  // window background
    inline const juce::Colour panel          { 0xff1f2229 };  // raised panels
    inline const juce::Colour panelOutline   { 0xff2c3038 };
    inline const juce::Colour header         { 0xff111318 };  // title bar strip
    inline const juce::Colour textPrimary    { 0xffe8eaed };
    inline const juce::Colour textSecondary  { 0xff9aa0a6 };
    inline const juce::Colour accent         { 0xff4fc3f7 };  // highlight / notes
    inline const juce::Colour accentDim      { 0xff2b6f8c };
    inline const juce::Colour warning        { 0xffffb74d };

    constexpr float cornerRadius = 6.0f;
    constexpr int   margin       = 12;
}

//==============================================================================
/** Dark, modern look for all standard JUCE widgets (buttons, sliders, menus). */
class SampleScribeLookAndFeel final : public juce::LookAndFeel_V4
{
public:
    SampleScribeLookAndFeel();

    void drawButtonBackground (juce::Graphics&, juce::Button&,
                               const juce::Colour& backgroundColour,
                               bool isMouseOverButton, bool isButtonDown) override;
};
