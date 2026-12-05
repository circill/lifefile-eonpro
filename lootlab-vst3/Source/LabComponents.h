#pragma once

#include <juce_audio_processors/juce_audio_processors.h>
#include <juce_dsp/juce_dsp.h>
#include "LabLookAndFeel.h"

class LootLabProcessor;

namespace lab::ui
{
using APVTS = juce::AudioProcessorValueTreeState;

//==============================================================================
// A knob that looks like an inventory slot: label above, item cell with ring + condition strip.
class SlotKnob : public juce::Component
{
public:
    SlotKnob (APVTS&, const juce::String& paramId, const juce::String& label, juce::Colour accent,
              bool bipolar, bool showLabel = true);

    void resized() override;
    void paint (juce::Graphics&) override;
    float getValue01() const;

    juce::Slider slider;

private:
    std::unique_ptr<APVTS::SliderAttachment> attachment;
    juce::RangedAudioParameter* param = nullptr;
    juce::String label;
    bool showLabel;
};

//==============================================================================
// Module "container" panel: black header with keycard emblem + power toggle, teal sub-bar, inventory body.
class ModulePanel : public juce::Component
{
public:
    ModulePanel (APVTS&, const juce::String& powerParamId, juce::String title, juce::String subtitle,
                 KeycardStyle card, juce::Colour accent);

    juce::Rectangle<int> getBodyArea() const;
    void setActive (bool a) { if (a != active) { active = a; repaint(); } }
    void setCardStyle (const KeycardStyle& c)
    {
        if (c.base != card.base || c.accent != card.accent) { card = c; repaint (0, 0, 60, headerH); }
    }
    bool isActive() const { return active; }

    void resized() override;
    void paint (juce::Graphics&) override;
    void paintOverChildren (juce::Graphics&) override;

    static constexpr int headerH = 36, subH = 24;
    std::function<void (juce::Graphics&)> paintExtras; // drawn on the body, under the child controls

private:
    juce::ToggleButton power;
    std::unique_ptr<APVTS::ButtonAttachment> powerAttachment;
    juce::String title, subtitle;
    KeycardStyle card;
    juce::Colour accent;
    bool active = true;
};

//==============================================================================
// A keycard whose side arrows step through the modes of a choice parameter.
class KeycardSelector : public juce::Component, public juce::SettableTooltipClient, private juce::Timer
{
public:
    KeycardSelector (APVTS&, const juce::String& paramId, KeycardStyle, juce::Colour accent,
                     juce::StringArray descriptions, bool labelBelow);

    void setGlow (float g) { if (std::abs (g - glow) > 0.004f) { glow = g; repaint(); } }
    int getIndex() const { return index; }

    // one keycard style per mode: the card re-colours (with a quick fade) when the mode changes
    void setModeStyles (std::vector<KeycardStyle> s);
    const KeycardStyle& getCurrentStyle() const { return style; }

    void paint (juce::Graphics&) override;
    void mouseMove (const juce::MouseEvent&) override;
    void mouseExit (const juce::MouseEvent&) override;
    void mouseDown (const juce::MouseEvent&) override;
    void mouseWheelMove (const juce::MouseEvent&, const juce::MouseWheelDetails&) override;

private:
    void timerCallback() override;
    void retarget();

    juce::Rectangle<float> cardArea() const;
    int sideAt (juce::Point<float>) const;
    void step (int dir);

    juce::AudioParameterChoice* param = nullptr;
    std::unique_ptr<juce::ParameterAttachment> attachment;
    KeycardStyle style, fromStyle, targetStyle;
    std::vector<KeycardStyle> modeStyles;
    float fade = 1.0f;
    juce::Colour accent;
    juce::StringArray descriptions;
    bool labelBelow;
    int index = 0, hover = 0;
    float glow = 0.0f;
};

//==============================================================================
class GrMeter : public juce::Component
{
public:
    explicit GrMeter (juce::Colour c) : colour (c) { setInterceptsMouseClicks (false, false); }
    void setGr (float db);
    void paint (juce::Graphics&) override;
private:
    juce::Colour colour;
    float grDb = 0.0f, shown = 0.0f;
};

//==============================================================================
// The LOOT TABLE: spectrum ("EQ"), LUFS, dB and the GEEK meter.
class LootTable : public juce::Component, private juce::Timer
{
public:
    LootTable (LootLabProcessor&);
    ~LootTable() override;

    void paint (juce::Graphics&) override;
    void resized() override;
    void mouseDown (const juce::MouseEvent&) override;

    float getGeek01() const { return geekBase; }
    float getOutputRms() const { return rmsShown; }
    bool isClipping() const { return clipHold > 0; }

private:
    void timerCallback() override;
    void updateSpectrum();
    void updateGeek();

    void paintCellFrame (juce::Graphics&, juce::Rectangle<float>, const juce::String& title, juce::Colour rarity, float strip);
    void paintSpectrum (juce::Graphics&, juce::Rectangle<float>);
    void paintLufs (juce::Graphics&, juce::Rectangle<float>);
    void paintDb (juce::Graphics&, juce::Rectangle<float>);
    void paintGeek (juce::Graphics&, juce::Rectangle<float>);

    LootLabProcessor& proc;
    juce::Rectangle<float> eqArea, lufsArea, dbArea, geekArea;

    static constexpr int fftOrder = 12, fftSize = 1 << fftOrder;
    juce::dsp::FFT fft { fftOrder };
    juce::dsp::WindowingFunction<float> window { (size_t) fftSize, juce::dsp::WindowingFunction<float>::hann };
    std::vector<float> fftData;
    std::vector<float> spectrumDb; // per display column
    static constexpr int numCols = 260;

    float peakShown[2] { -100.0f, -100.0f }, peakHold[2] { -100.0f, -100.0f };
    int holdFrames[2] { 0, 0 };
    float rmsShown = -100.0f;
    int clipHold = 0;

    float geekBase = 0.0f, geekTarget = 0.0f, geekShown = 0.0f;
    int geekTick = 0;
    juce::Random rng;
};

juce::String geekTier (float g01, juce::Colour& colourOut);
} // namespace lab::ui
