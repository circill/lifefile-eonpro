#pragma once

#include <juce_audio_processors/juce_audio_processors.h>
#include <juce_dsp/juce_dsp.h>
#include "DSP.h"

namespace ids
{
    static const juce::String inGain   = "inGain",   outGain  = "outGain";
    static const juce::String satOn    = "satOn",    satMix   = "satMix";
    static const juce::String dmgOn    = "dmgOn",    dmgAmt   = "dmgAmt", dmgCrunch = "dmgCrunch", dmgLevel = "dmgLevel";
    static const juce::String mythOn   = "mythOn",   mythic   = "mythic";
    static const juce::String legOn    = "legOn",    legendary = "legendary";
    static const juce::String clip     = "clip",     bypass   = "bypass";
    static const juce::String satMode  = "satMode",  dmgMode  = "dmgMode", mythMode = "mythMode", legMode = "legMode";
    inline juce::String satDrive (int b) { return "satDrive" + juce::String (b + 1); }
    inline juce::String satLevel (int b) { return "satLevel" + juce::String (b + 1); }
}

// Mode names shown on the keycards (order = parameter index)
namespace modes
{
    inline const juce::StringArray sat  { "TAPE", "VINYL", "TUBE", "DUAL TUBE" };
    inline const juce::StringArray dmg  { "TAPE SLAM", "VINYL CUT", "DUAL TUBE", "FULL STACK" };
    inline const juce::StringArray myth { "MODE A", "MODE B", "MODE C", "MODE D" };
    inline const juce::StringArray leg  { "GLUE", "MASTER", "PUNCH", "TAME", "HYPER", "LIFT" };
}

class LootLabProcessor : public juce::AudioProcessor
{
public:
    LootLabProcessor();
    ~LootLabProcessor() override = default;

    void prepareToPlay (double sampleRate, int samplesPerBlock) override;
    void releaseResources() override {}
    bool isBusesLayoutSupported (const BusesLayout& layouts) const override;
    void processBlock (juce::AudioBuffer<float>&, juce::MidiBuffer&) override;
    using AudioProcessor::processBlock;

    juce::AudioProcessorEditor* createEditor() override;
    bool hasEditor() const override { return true; }

    const juce::String getName() const override { return "Loot Lab"; }
    bool acceptsMidi() const override { return false; }
    bool producesMidi() const override { return false; }
    bool isMidiEffect() const override { return false; }
    double getTailLengthSeconds() const override { return 0.0; }

    int getNumPrograms() override { return 1; }
    int getCurrentProgram() override { return 0; }
    void setCurrentProgram (int) override {}
    const juce::String getProgramName (int) override { return "Default"; }
    void changeProgramName (int, const juce::String&) override {}

    void getStateInformation (juce::MemoryBlock& destData) override;
    void setStateInformation (const void* data, int sizeInBytes) override;

    juce::AudioProcessorParameter* getBypassParameter() const override { return apvts.getParameter (ids::bypass); }

    juce::AudioProcessorValueTreeState apvts;
    static juce::AudioProcessorValueTreeState::ParameterLayout createLayout();

    // ---- metering, read by the editor ----
    lab::LoudnessMeter loudness;
    lab::ScopeTap scope;
    std::atomic<float> peakDb[2] { { -100.0f }, { -100.0f } };
    std::atomic<float> rmsDb { -100.0f };
    std::atomic<float> dmgGrDb { 0.0f }, mythGrDb { 0.0f }, legGrDb { 0.0f };
    std::atomic<bool> resetLoudnessRequested { false };
    double currentSampleRate() const { return sr; }
    int oversamplingFactor() const { return 2; }

private:
    struct Smooth
    {
        juce::SmoothedValue<float> v;
        std::atomic<float>* src = nullptr;
        void init (std::atomic<float>* p, double rate, double secs) { src = p; v.reset (rate, secs); v.setCurrentAndTargetValue (p->load()); }
        void update() { v.setTargetValue (src->load()); }
        float next() { return v.getNextValue(); }
    };

    float raw (const juce::String& id) const { return apvts.getRawParameterValue (id)->load(); }

    double sr = 44100.0;
    int numCh = 2;

    std::unique_ptr<juce::dsp::Oversampling<float>> oversampler;
    juce::dsp::DelayLine<float, juce::dsp::DelayLineInterpolationTypes::None> dryDelay { 4096 };
    int latency = 0;
    juce::AudioBuffer<float> dryBuffer;

    lab::MultibandSaturator saturator;
    lab::Demolisher demolisher;
    lab::ThreeBandDynamics mythicDyn, legendaryDyn;

    Smooth sIn, sOut, sSatMix, sDmgAmt, sDmgCrunch, sDmgLevel, sMythic, sLegendary;
    Smooth sDrive[4], sLevel[4];
    juce::SmoothedValue<float> satOnS, dmgOnS, mythOnS, legOnS, bypassS;

    lab::ModeSwitch satSwitch, dmgSwitch;
    float rmsAcc = 0.0f;
    float rmsCoef = 0.0f;


    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (LootLabProcessor)
};
