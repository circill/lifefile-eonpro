#pragma once

#include <juce_gui_basics/juce_gui_basics.h>

namespace lab::ui
{
namespace col
{
    const juce::Colour bgTop      { 0xff2b3237 };
    const juce::Colour bgBottom   { 0xff111416 };
    const juce::Colour header     { 0xf2090b0c };
    const juce::Colour panel      { 0x9a4b5157 };
    const juce::Colour cell       { 0x3a8a9298 };
    const juce::Colour cellLine   { 0x16ffffff };
    const juce::Colour teal       { 0xd8216a62 };
    const juce::Colour tealLight  { 0xff2f9a8d };
    const juce::Colour cyan       { 0xff1ec3e6 };
    const juce::Colour text       { 0xffeef2f3 };
    const juce::Colour textDim    { 0xffa3adb2 };

    const juce::Colour mythic     { 0xffe3262f };
    const juce::Colour mythicGlow { 0xffff5466 };
    const juce::Colour legendary  { 0xffe8b923 };
    const juce::Colour legendCard { 0xff1f4d2b };
    const juce::Colour blue       { 0xff2f86e8 };
    const juce::Colour green      { 0xff35c24a };
    const juce::Colour yellow     { 0xffe8c51a };
    const juce::Colour magenta    { 0xffe324e3 };
    const juce::Colour orange     { 0xfff08a24 };
    const juce::Colour grey       { 0xff9aa3a8 };
}

struct KeycardStyle
{
    juce::Colour base, accent;
    static KeycardStyle mythic()    { return { juce::Colour (0xffc4161f), juce::Colour (0xffff6b78) }; }
    static KeycardStyle legendary() { return { col::legendCard,           col::legendary }; }
    static KeycardStyle blue()      { return { juce::Colour (0xff1d5fb8), juce::Colour (0xff86ccff) }; }
    static KeycardStyle green()     { return { juce::Colour (0xff1f8a35), juce::Colour (0xff8af59a) }; }
    static KeycardStyle black()     { return { juce::Colour (0xff1b1d20), juce::Colour (0xffaab3b8) }; }

    // the lab keycard tiers, in the order the modes cycle through them
    static KeycardStyle tier (int i)
    {
        switch (((i % 4) + 4) % 4)
        {
            case 0:  return blue();
            case 1:  return green();
            case 2:  return mythic();
            default: return black();
        }
    }

    // readable text colour that goes with this card
    juce::Colour label() const { return accent.interpolatedWith (juce::Colours::white, base.getBrightness() < 0.2f ? 0.7f : 0.15f); }

    KeycardStyle lerp (const KeycardStyle& o, float t) const
    {
        return { base.interpolatedWith (o.base, t), accent.interpolatedWith (o.accent, t) };
    }
};

juce::Font headerFont (float height);   // squared, bold "game UI" face
juce::Font bodyFont (float height);

// Draws a "LAB ACCESS" style keycard. glow 0..1 adds an outer glow and brightens the card.
void drawKeycard (juce::Graphics&, juce::Rectangle<float> r, const KeycardStyle&, float glow = 0.0f, bool showText = true,
                  int highlightSide = 0, bool bigChevrons = false);

// Inventory-style background: translucent panel with a faint cell grid.
void drawInventoryArea (juce::Graphics&, juce::Rectangle<float> r, float cellSize, bool drawGrid = true);

// Item-style cell with the colored "condition" strip along the bottom.
void drawItemCell (juce::Graphics&, juce::Rectangle<float> r, juce::Colour rarity, float strip01, bool highlighted);

// White boxed number like the game hotbar badges.
void drawSlotBadge (juce::Graphics&, juce::Rectangle<float> slot, int number);

class LabLookAndFeel : public juce::LookAndFeel_V4
{
public:
    LabLookAndFeel();

    void drawRotarySlider (juce::Graphics&, int x, int y, int w, int h, float pos,
                           float startAngle, float endAngle, juce::Slider&) override;
    void drawToggleButton (juce::Graphics&, juce::ToggleButton&, bool highlighted, bool down) override;
    void drawButtonBackground (juce::Graphics&, juce::Button&, const juce::Colour&, bool highlighted, bool down) override;
    void drawButtonText (juce::Graphics&, juce::TextButton&, bool highlighted, bool down) override;
    juce::Font getTextButtonFont (juce::TextButton&, int h) override { return headerFont ((float) h * 0.42f); }
    void drawBubble (juce::Graphics&, juce::BubbleComponent&, const juce::Point<float>&, const juce::Rectangle<float>&) override;
    juce::Font getSliderPopupFont (juce::Slider&) override { return headerFont (16.0f); }
};
} // namespace lab::ui
