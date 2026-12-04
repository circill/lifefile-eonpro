#pragma once

#include "PluginProcessor.h"
#include "LabComponents.h"

// Everything is laid out on a fixed 1200 x 800 canvas, then scaled to the window size.
class LabCanvas : public juce::Component, private juce::Timer
{
public:
    explicit LabCanvas (LootLabProcessor&);
    ~LabCanvas() override;

    void paint (juce::Graphics&) override;
    void paintOverChildren (juce::Graphics&) override;
    void resized() override;

    static constexpr int W = 1200, H = 880;

private:
    void timerCallback() override;
    void paintBackground (juce::Graphics&);
    void paintTopBar (juce::Graphics&);
    void paintHotbar (juce::Graphics&);

    LootLabProcessor& proc;
    using SlotKnob = lab::ui::SlotKnob;
    using ModulePanel = lab::ui::ModulePanel;

    ModulePanel satPanel, dmgPanel, mythPanel, legPanel, lootPanel;
    std::unique_ptr<SlotKnob> satDrive[4], satLevel[4], satMix;
    SlotKnob dmgAmt, dmgCrunch, dmgLevel, mythic, legendary, inGain, outGain;
    lab::ui::KeycardSelector satCard, dmgCard, mythCard, legCard;
    lab::ui::GrMeter dmgGr, mythGr, legGr;
    lab::ui::LootTable loot;

    juce::ToggleButton clipButton { "SAFETY\nCLIP" }, bypassButton { "BYPASS" };
    juce::TextButton resetButton { "RESET\nLOOT" };
    std::unique_ptr<lab::ui::APVTS::ButtonAttachment> clipAtt, bypassAtt;

    juce::Rectangle<float> hotbarSlots[5];
    juce::Rectangle<int> satColumns[5];
    juce::Image backdrop;
};

class LootLabEditor : public juce::AudioProcessorEditor
{
public:
    explicit LootLabEditor (LootLabProcessor&);
    ~LootLabEditor() override;
    void resized() override;
    void paint (juce::Graphics& g) override { g.fillAll (juce::Colours::black); }

private:
    lab::ui::LabLookAndFeel lnf;
    LabCanvas canvas;
    juce::TooltipWindow tooltips { this, 600 };
};
