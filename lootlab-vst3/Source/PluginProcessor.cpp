#include "PluginProcessor.h"
#include "PluginEditor.h"

using namespace lab;

namespace
{
    juce::String pct (float v, int) { return juce::String (juce::roundToInt (v)) + "%"; }
    juce::String db1 (float v, int) { return (v > 0.0f ? "+" : "") + juce::String (v, 1) + " dB"; }

    std::unique_ptr<juce::AudioParameterFloat> makePct (const juce::String& id, const juce::String& name, float def)
    {
        return std::make_unique<juce::AudioParameterFloat> (juce::ParameterID { id, 1 }, name,
            juce::NormalisableRange<float> (0.0f, 100.0f, 0.1f), def,
            juce::AudioParameterFloatAttributes().withStringFromValueFunction (pct).withLabel ("%"));
    }
    std::unique_ptr<juce::AudioParameterFloat> makeDb (const juce::String& id, const juce::String& name, float range, float def)
    {
        return std::make_unique<juce::AudioParameterFloat> (juce::ParameterID { id, 1 }, name,
            juce::NormalisableRange<float> (-range, range, 0.01f), def,
            juce::AudioParameterFloatAttributes().withStringFromValueFunction (db1).withLabel ("dB"));
    }
    std::unique_ptr<juce::AudioParameterBool> makeBool (const juce::String& id, const juce::String& name, bool def)
    {
        return std::make_unique<juce::AudioParameterBool> (juce::ParameterID { id, 1 }, name, def);
    }
}

juce::AudioProcessorValueTreeState::ParameterLayout LootLabProcessor::createLayout()
{
    juce::AudioProcessorValueTreeState::ParameterLayout l;
    l.add (makeDb (ids::inGain, "Input", 24.0f, 0.0f));
    l.add (makeDb (ids::outGain, "Output", 24.0f, 0.0f));

    static const char* bandNames[] = { "Sub", "Low Mid", "High Mid", "Air" };
    l.add (makeBool (ids::satOn, "Saturator On", true));
    for (int b = 0; b < 4; ++b)
    {
        l.add (makePct (ids::satDrive (b), juce::String ("Sat Drive ") + bandNames[b], 10.0f));
        l.add (makeDb (ids::satLevel (b), juce::String ("Sat Level ") + bandNames[b], 12.0f, 0.0f));
    }
    l.add (makePct (ids::satMix, "Sat Mix", 100.0f));

    l.add (makeBool (ids::dmgOn, "Demolisher On", true));
    l.add (makePct (ids::dmgAmt, "Demolish", 0.0f));
    l.add (makePct (ids::dmgCrunch, "Crunch", 25.0f));
    l.add (makeDb (ids::dmgLevel, "Demolisher Level", 12.0f, 0.0f));

    l.add (makeBool (ids::mythOn, "Mythic On", true));
    l.add (makePct (ids::mythic, "Mythic", 0.0f));
    l.add (makeBool (ids::legOn, "Legendary On", true));
    l.add (makePct (ids::legendary, "Legendary", 0.0f));

    l.add (std::make_unique<juce::AudioParameterChoice> (juce::ParameterID { ids::satMode, 1 },  "Saturator Mode",  modes::sat, 0));
    l.add (std::make_unique<juce::AudioParameterChoice> (juce::ParameterID { ids::dmgMode, 1 },  "Demolisher Mode", modes::dmg, 2));
    l.add (std::make_unique<juce::AudioParameterChoice> (juce::ParameterID { ids::mythMode, 1 }, "Mythic Mode",     modes::myth, 0));
    l.add (std::make_unique<juce::AudioParameterChoice> (juce::ParameterID { ids::legMode, 1 },  "Legendary Mode",  modes::leg, 0));

    l.add (makeBool (ids::clip, "Safety Clip", false));
    l.add (makeBool (ids::bypass, "Bypass", false));
    return l;
}

LootLabProcessor::LootLabProcessor()
    : AudioProcessor (BusesProperties()
                        .withInput ("Input", juce::AudioChannelSet::stereo(), true)
                        .withOutput ("Output", juce::AudioChannelSet::stereo(), true)),
      apvts (*this, nullptr, "LOOTLAB", createLayout())
{
}

bool LootLabProcessor::isBusesLayoutSupported (const BusesLayout& layouts) const
{
    const auto out = layouts.getMainOutputChannelSet();
    if (out != juce::AudioChannelSet::mono() && out != juce::AudioChannelSet::stereo())
        return false;
    return layouts.getMainInputChannelSet() == out;
}

void LootLabProcessor::prepareToPlay (double sampleRate, int samplesPerBlock)
{
    sr = sampleRate;
    numCh = juce::jlimit (1, 2, getTotalNumOutputChannels());

    oversampler = std::make_unique<juce::dsp::Oversampling<float>> ((size_t) numCh, 1,
        juce::dsp::Oversampling<float>::filterHalfBandFIREquiripple, true, true);
    oversampler->initProcessing ((size_t) samplesPerBlock);
    latency = juce::roundToInt (oversampler->getLatencyInSamples());
    setLatencySamples (latency);

    dryDelay.prepare ({ sr, (juce::uint32) samplesPerBlock, (juce::uint32) numCh });
    dryDelay.setMaximumDelayInSamples (std::max (latency + 1, 64));
    dryDelay.setDelay ((float) latency);
    dryDelay.reset();
    dryBuffer.setSize (2, samplesPerBlock);

    const double osr = sr * 2.0;
    saturator.prepare (osr, numCh);
    demolisher.prepare (osr, numCh);
    mythicDyn.prepare (osr, numCh, mythicProfiles[juce::jlimit (0, 3, (int) raw (ids::mythMode))]);
    legendaryDyn.prepare (osr, numCh, legendaryProfiles[juce::jlimit (0, 5, (int) raw (ids::legMode))]);
    satSwitch = {};
    dmgSwitch = {};

    auto p = [this] (const juce::String& id) { return apvts.getRawParameterValue (id); };
    sIn.init (p (ids::inGain), sr, 0.03);
    sOut.init (p (ids::outGain), sr, 0.03);
    sSatMix.init (p (ids::satMix), osr, 0.03);
    sDmgAmt.init (p (ids::dmgAmt), osr, 0.03);
    sDmgCrunch.init (p (ids::dmgCrunch), osr, 0.03);
    sDmgLevel.init (p (ids::dmgLevel), osr, 0.03);
    sMythic.init (p (ids::mythic), osr, 0.05);
    sLegendary.init (p (ids::legendary), osr, 0.05);
    for (int b = 0; b < 4; ++b)
    {
        sDrive[b].init (p (ids::satDrive (b)), osr, 0.03);
        sLevel[b].init (p (ids::satLevel (b)), osr, 0.03);
    }
    auto initFade = [] (juce::SmoothedValue<float>& s, double rate, float v) { s.reset (rate, 0.03); s.setCurrentAndTargetValue (v); };
    initFade (satOnS,  osr, raw (ids::satOn));
    initFade (dmgOnS,  osr, raw (ids::dmgOn));
    initFade (mythOnS, osr, raw (ids::mythOn));
    initFade (legOnS,  osr, raw (ids::legOn));
    initFade (bypassS, sr,  raw (ids::bypass));

    loudness.prepare (sr, numCh);
    rmsCoef = coefFromMs (sr, 300.0f);
    rmsAcc = 0.0f;
}

void LootLabProcessor::processBlock (juce::AudioBuffer<float>& buffer, juce::MidiBuffer& midi)
{
    juce::ScopedNoDenormals noDenormals;
    midi.clear();

    const int n = buffer.getNumSamples();
    for (int c = getTotalNumInputChannels(); c < getTotalNumOutputChannels(); ++c)
        buffer.clear (c, 0, n);
    const int chs = std::min (numCh, buffer.getNumChannels());
    if (n == 0 || chs == 0 || oversampler == nullptr)
        return;

    if (resetLoudnessRequested.exchange (false))
        loudness.reset();

    for (auto* s : { &sIn, &sOut, &sSatMix, &sDmgAmt, &sDmgCrunch, &sDmgLevel, &sMythic, &sLegendary })
        s->update();
    for (int b = 0; b < 4; ++b) { sDrive[b].update(); sLevel[b].update(); }
    satOnS.setTargetValue (raw (ids::satOn));
    dmgOnS.setTargetValue (raw (ids::dmgOn));
    mythOnS.setTargetValue (raw (ids::mythOn));
    legOnS.setTargetValue (raw (ids::legOn));
    bypassS.setTargetValue (raw (ids::bypass));
    const bool clipOn = raw (ids::clip) > 0.5f;
    const int satModeIdx  = juce::jlimit (0, 3, (int) raw (ids::satMode));
    const int dmgModeIdx  = juce::jlimit (0, 3, (int) raw (ids::dmgMode));
    const int mythModeIdx = juce::jlimit (0, 3, (int) raw (ids::mythMode));
    const int legModeIdx  = juce::jlimit (0, 5, (int) raw (ids::legMode));

    // dry path (latency-aligned) for the bypass crossfade
    if (dryBuffer.getNumSamples() < n || dryBuffer.getNumChannels() < chs)
        dryBuffer.setSize (2, n, false, false, true);
    float* dryPtrs[2] {};
    for (int c = 0; c < chs; ++c)
    {
        dryPtrs[c] = dryBuffer.getWritePointer (c);
        const float* in = buffer.getReadPointer (c);
        for (int i = 0; i < n; ++i)
        {
            dryDelay.pushSample (c, in[i]);
            dryPtrs[c][i] = dryDelay.popSample (c);
        }
    }

    // input gain
    for (int i = 0; i < n; ++i)
    {
        const float g = dbToGain (sIn.next());
        for (int c = 0; c < chs; ++c)
            buffer.getWritePointer (c)[i] *= g;
    }

    juce::dsp::AudioBlock<float> block (buffer.getArrayOfWritePointers(), (size_t) chs, (size_t) n);
    auto up = oversampler->processSamplesUp (block);
    const int N = (int) up.getNumSamples();
    float* p[2] { up.getChannelPointer (0), chs > 1 ? up.getChannelPointer (1) : nullptr };

    constexpr int ctl = 32;
    float drive[4], level[4];
    for (int start = 0; start < N; start += ctl)
    {
        const int len = std::min (ctl, N - start);

        const float satOn = satOnS.skip (len), dmgOn = dmgOnS.skip (len);
        const float mythOn = mythOnS.skip (len), legOn = legOnS.skip (len);
        const float satMix = sSatMix.v.skip (len) * 0.01f;
        for (int b = 0; b < 4; ++b) { drive[b] = sDrive[b].v.skip (len) * 0.01f; level[b] = sLevel[b].v.skip (len); }
        const float dAmt = sDmgAmt.v.skip (len) * 0.01f, dCr = sDmgCrunch.v.skip (len) * 0.01f, dLvl = sDmgLevel.v.skip (len);
        const float myth = sMythic.v.skip (len) * 0.01f, leg = sLegendary.v.skip (len) * 0.01f;

        const double osr = sr * 2.0;
        if (satSwitch.step (satModeIdx, len, osr)) saturator.reset();
        if (dmgSwitch.step (dmgModeIdx, len, osr)) demolisher.reset();
        const float satAmt = satOn * satSwitch.gain, dmgAmtFade = dmgOn * dmgSwitch.gain;

        if (satAmt > 0.0f) saturator.setParams ((Character) satSwitch.active, drive, level, satMix);
        if (dmgAmtFade > 0.0f) demolisher.setParams ((DemolishMode) dmgSwitch.active, dAmt, dCr, dLvl);
        mythicDyn.update (mythicProfiles[mythModeIdx], myth, len, true);
        legendaryDyn.update (legendaryProfiles[legModeIdx], leg, len, false);
        const float mythKnee = mythicDyn.clipKnee;

        for (int i = start; i < start + len; ++i)
        {
            float x[2] { p[0][i], chs > 1 ? p[1][i] : 0.0f };
            float y[2];

            auto stage = [&] (float amount, auto&& fn)
            {
                if (amount <= 0.0f) return;
                y[0] = x[0]; y[1] = x[1];
                fn (y);
                for (int c = 0; c < chs; ++c) x[c] += (y[c] - x[c]) * amount;
            };

            stage (satAmt, [&] (float* v) { saturator.processFrame (v, chs); });
            stage (dmgAmtFade, [&] (float* v) { demolisher.processFrame (v, chs); });
            stage (legOn, [&] (float* v) { legendaryDyn.processFrame (v, chs); });
            stage (mythOn, [&] (float* v)
            {
                mythicDyn.processFrame (v, chs);
                for (int c = 0; c < chs; ++c) v[c] += (kneeClip (v[c], mythKnee) - v[c]) * myth;
            });

            p[0][i] = x[0];
            if (chs > 1) p[1][i] = x[1];
        }
    }

    oversampler->processSamplesDown (block);

    // output gain, bypass crossfade, meters
    float pk[2] { 0.0f, 0.0f };
    for (int i = 0; i < n; ++i)
    {
        const float g = dbToGain (sOut.next());
        const float b = bypassS.getNextValue();
        float e = 0.0f, mono = 0.0f;
        for (int c = 0; c < chs; ++c)
        {
            float& s = buffer.getWritePointer (c)[i];
            float wet = s * g;
            if (clipOn) wet = juce::jlimit (-0.966f, 0.966f, kneeClip (wet, 0.8f)); // ~ -0.3 dBFS ceiling
            s = wet * (1.0f - b) + dryPtrs[c][i] * b;
            pk[c] = std::max (pk[c], std::abs (s));
            e += s * s;
            mono += s;
        }
        rmsAcc = rmsCoef * rmsAcc + (1.0f - rmsCoef) * (e / (float) chs);
        scope.push (mono / (float) chs);
    }

    loudness.process (buffer.getArrayOfReadPointers(), chs, n);

    for (int c = 0; c < 2; ++c)
    {
        const float v = gainToDb (chs > c ? pk[c] : pk[0]);
        if (v > peakDb[c].load()) peakDb[c] = v; // editor decays it
    }
    rmsDb = gainToDb (std::sqrt (rmsAcc));
    dmgGrDb  = raw (ids::dmgOn)  > 0.5f ? gainToDb (demolisher.takeMinGain()) : 0.0f;
    mythGrDb = raw (ids::mythOn) > 0.5f ? mythicDyn.takeAverageGrDb() : 0.0f;
    legGrDb  = raw (ids::legOn)  > 0.5f ? legendaryDyn.takeAverageGrDb() : 0.0f;
}

void LootLabProcessor::getStateInformation (juce::MemoryBlock& destData)
{
    if (auto xml = apvts.copyState().createXml())
        copyXmlToBinary (*xml, destData);
}

void LootLabProcessor::setStateInformation (const void* data, int sizeInBytes)
{
    if (auto xml = getXmlFromBinary (data, sizeInBytes))
        if (xml->hasTagName (apvts.state.getType()))
            apvts.replaceState (juce::ValueTree::fromXml (*xml));
}

juce::AudioProcessorEditor* LootLabProcessor::createEditor() { return new LootLabEditor (*this); }

juce::AudioProcessor* JUCE_CALLTYPE createPluginFilter() { return new LootLabProcessor(); }
