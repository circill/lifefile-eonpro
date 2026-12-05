#include "LabComponents.h"
#include "PluginProcessor.h"

namespace lab::ui
{
//==============================================================================
SlotKnob::SlotKnob (APVTS& state, const juce::String& paramId, const juce::String& l, juce::Colour accent,
                    bool bipolar, bool showL)
    : label (l), showLabel (showL)
{
    param = state.getParameter (paramId);
    slider.setSliderStyle (juce::Slider::RotaryHorizontalVerticalDrag);
    slider.setTextBoxStyle (juce::Slider::NoTextBox, false, 0, 0);
    slider.setRotaryParameters (juce::MathConstants<float>::pi * 1.22f, juce::MathConstants<float>::pi * 2.78f, true);
    slider.setMouseDragSensitivity (230);
    slider.getProperties().set ("accent", (juce::int64) accent.getARGB());
    slider.getProperties().set ("bipolar", bipolar);
    slider.setTooltip (param != nullptr ? param->getName (64) : l);
    addAndMakeVisible (slider);
    attachment = std::make_unique<APVTS::SliderAttachment> (state, paramId, slider);
    if (param != nullptr)
        slider.setDoubleClickReturnValue (true, param->convertFrom0to1 (param->getDefaultValue()));
}

float SlotKnob::getValue01() const
{
    return param != nullptr ? param->getValue() : 0.0f;
}

void SlotKnob::resized()
{
    auto r = getLocalBounds();
    if (showLabel) r.removeFromTop (18);
    slider.setBounds (r);
}

void SlotKnob::paint (juce::Graphics& g)
{
    if (! showLabel) return;
    g.setColour (col::text.withAlpha (0.85f));
    g.setFont (headerFont (15.0f));
    g.drawText (label, getLocalBounds().removeFromTop (18), juce::Justification::centred);
}

//==============================================================================
ModulePanel::ModulePanel (APVTS& state, const juce::String& powerParamId, juce::String t, juce::String s,
                          KeycardStyle c, juce::Colour a)
    : title (std::move (t)), subtitle (std::move (s)), card (c), accent (a)
{
    if (powerParamId.isNotEmpty())
    {
        power.getProperties().set ("style", "power");
        power.getProperties().set ("accent", (juce::int64) accent.getARGB());
        power.setTooltip ("Module on / off");
        addAndMakeVisible (power);
        powerAttachment = std::make_unique<APVTS::ButtonAttachment> (state, powerParamId, power);
    }
}

juce::Rectangle<int> ModulePanel::getBodyArea() const
{
    return getLocalBounds().withTrimmedTop (headerH + (subtitle.isNotEmpty() ? subH : 0));
}

void ModulePanel::resized()
{
    power.setBounds (getWidth() - headerH - 2, 0, headerH, headerH);
}

void ModulePanel::paint (juce::Graphics& g)
{
    auto r = getLocalBounds().toFloat();

    // body first so the header sits on top
    drawInventoryArea (g, getBodyArea().toFloat(), 44.0f);

    auto head = r.removeFromTop ((float) headerH);
    g.setColour (col::header);
    g.fillRect (head);
    g.setColour (accent.withAlpha (active ? 1.0f : 0.35f));
    g.fillRect (head.removeFromBottom (2.0f));

    auto emblem = juce::Rectangle<float> (head.getX() + 8.0f, head.getY() + 6.0f, 36.0f, 23.0f);
    drawKeycard (g, emblem, card, active ? 0.25f : 0.0f, false);

    g.setColour (col::text);
    g.setFont (headerFont (25.0f));
    g.drawText (title, head.withTrimmedLeft (54.0f).withTrimmedRight ((float) headerH + 6.0f), juce::Justification::centredLeft);

    // little "stack" glyph next to the toggle, like the inventory container icons
    {
        const float cx = head.getRight() - (float) headerH - 16.0f, cy = head.getCentreY();
        g.setColour (juce::Colours::white.withAlpha (0.55f));
        for (int i = 0; i < 3; ++i)
            g.drawEllipse (cx - 7.0f, cy - 6.0f + (float) i * 4.0f, 14.0f, 5.0f, 1.2f);
    }

    if (subtitle.isNotEmpty())
    {
        auto sub = r.removeFromTop ((float) subH);
        g.setGradientFill (juce::ColourGradient (col::teal, sub.getX(), sub.getY(),
                                                 col::teal.withMultipliedAlpha (0.55f), sub.getRight(), sub.getY(), false));
        g.fillRect (sub);
        g.setColour (col::text.withAlpha (0.92f));
        g.setFont (headerFont (16.0f));
        g.drawText (subtitle, sub.withTrimmedLeft (12.0f), juce::Justification::centredLeft);
    }

    if (paintExtras)
        paintExtras (g);
}

void ModulePanel::paintOverChildren (juce::Graphics& g)
{
    if (active) return;
    auto body = getBodyArea().toFloat();
    g.setColour (juce::Colours::black.withAlpha (0.55f));
    g.fillRect (body);
    g.setColour (col::textDim);
    g.setFont (headerFont (22.0f));
    g.drawText ("SLOT LOCKED", body, juce::Justification::centred);
}

//==============================================================================
KeycardSelector::KeycardSelector (APVTS& state, const juce::String& paramId, KeycardStyle s, juce::Colour a,
                                  juce::StringArray descs, bool below)
    : style (s), fromStyle (s), targetStyle (s), accent (a), descriptions (std::move (descs)), labelBelow (below)
{
    param = dynamic_cast<juce::AudioParameterChoice*> (state.getParameter (paramId));
    jassert (param != nullptr);
    attachment = std::make_unique<juce::ParameterAttachment> (*param, [this] (float v)
    {
        index = juce::roundToInt (v);
        retarget();
        repaint();
    });
    attachment->sendInitialUpdate();
    setTooltip ("Click the arrows (or scroll) to change mode");
    setMouseCursor (juce::MouseCursor::PointingHandCursor);
}

void KeycardSelector::setModeStyles (std::vector<KeycardStyle> s)
{
    modeStyles = std::move (s);
    if (! modeStyles.empty())
    {
        style = fromStyle = targetStyle = modeStyles[(size_t) index % modeStyles.size()];
        accent = style.label();
    }
    repaint();
}

void KeycardSelector::retarget()
{
    if (modeStyles.empty()) return;
    fromStyle = style;
    targetStyle = modeStyles[(size_t) index % modeStyles.size()];
    fade = 0.0f;
    startTimerHz (60);
}

void KeycardSelector::timerCallback()
{
    fade = std::min (1.0f, fade + 1.0f / 9.0f); // ~150 ms
    const float t = fade * fade * (3.0f - 2.0f * fade);
    style = fromStyle.lerp (targetStyle, t);
    accent = style.label();
    if (fade >= 1.0f) stopTimer();
    repaint();
}

juce::Rectangle<float> KeycardSelector::cardArea() const
{
    auto r = getLocalBounds().toFloat();
    if (labelBelow)
        r = r.withTrimmedBottom (38.0f);
    else
        r = r.withWidth (std::min (r.getWidth() * 0.5f, r.getHeight() * 1.75f));
    const float w = std::min (r.getWidth(), r.getHeight() * 1.75f);
    const float h = w / 1.75f;
    auto card = r.withSizeKeepingCentre (w, h);
    if (! labelBelow) card.setX (r.getX());
    return card.reduced (h * 0.08f);
}

int KeycardSelector::sideAt (juce::Point<float> p) const
{
    auto c = cardArea();
    if (! c.expanded (6.0f).contains (p)) return 0;
    if (p.x < c.getX() + c.getWidth() * 0.3f) return -1;
    if (p.x > c.getRight() - c.getWidth() * 0.3f) return 1;
    return 0;
}

void KeycardSelector::step (int dir)
{
    if (param == nullptr) return;
    const int n = param->choices.size();
    const int next = ((index + dir) % n + n) % n;
    attachment->setValueAsCompleteGesture ((float) next);
}

void KeycardSelector::mouseMove (const juce::MouseEvent& e)
{
    const int h = sideAt (e.position);
    if (h != hover) { hover = h; repaint(); }
}

void KeycardSelector::mouseExit (const juce::MouseEvent&)
{
    if (hover != 0) { hover = 0; repaint(); }
}

void KeycardSelector::mouseDown (const juce::MouseEvent& e)
{
    const int side = sideAt (e.position);
    step (side == 0 ? 1 : side); // clicking the card body also advances
}

void KeycardSelector::mouseWheelMove (const juce::MouseEvent&, const juce::MouseWheelDetails& w)
{
    if (std::abs (w.deltaY) > 0.0f) step (w.deltaY > 0.0f ? -1 : 1);
}

void KeycardSelector::paint (juce::Graphics& g)
{
    auto card = cardArea();
    drawKeycard (g, card, style, glow, true, hover, true);

    const auto name = param != nullptr ? param->choices[index] : juce::String();
    const auto desc = descriptions[index];
    const int n = param != nullptr ? param->choices.size() : 1;

    auto drawDots = [&] (juce::Rectangle<float> area, juce::Justification just)
    {
        const float dot = 7.0f, gap = 5.0f, total = (float) n * dot + (float) (n - 1) * gap;
        float x = just == juce::Justification::centred ? area.getCentreX() - total * 0.5f : area.getX();
        for (int i = 0; i < n; ++i, x += dot + gap)
        {
            g.setColour (i == index ? accent : juce::Colour (0x40ffffff));
            g.fillRect (x, area.getCentreY() - dot * 0.5f, dot, dot);
        }
    };

    if (labelBelow)
    {
        auto t = getLocalBounds().toFloat().removeFromBottom (38.0f);
        auto top = t.removeFromTop (20.0f);
        g.setColour (accent);
        g.setFont (headerFont (19.0f));
        g.drawText (name, top, juce::Justification::centred);
        g.setColour (col::textDim);
        g.setFont (bodyFont (12.5f));
        g.drawFittedText (desc, t.toNearestInt(), juce::Justification::centred, 1, 0.8f);
    }
    else
    {
        auto t = getLocalBounds().toFloat().withTrimmedLeft (card.getRight() + card.getHeight() * 0.1f + 10.0f).reduced (0.0f, 4.0f);
        g.setColour (col::textDim);
        g.setFont (headerFont (12.0f));
        g.drawText ("MODE  " + juce::String (index + 1) + " / " + juce::String (n), t.removeFromTop (14.0f), juce::Justification::centredLeft);
        g.setColour (accent);
        g.setFont (headerFont (24.0f));
        g.drawText (name, t.removeFromTop (26.0f), juce::Justification::centredLeft);
        drawDots (t.removeFromBottom (12.0f), juce::Justification::left);
        g.setColour (col::text.withAlpha (0.8f));
        g.setFont (bodyFont (13.0f));
        g.drawFittedText (desc, t.toNearestInt(), juce::Justification::topLeft, 3, 0.85f);
    }
}

//==============================================================================
void GrMeter::setGr (float db)
{
    grDb = db;
    shown = db < shown ? db : shown + (db - shown) * 0.25f;
    repaint();
}

void GrMeter::paint (juce::Graphics& g)
{
    auto r = getLocalBounds().toFloat();
    g.setColour (juce::Colours::black.withAlpha (0.5f));
    g.fillRect (r);
    auto labelArea = r.removeFromLeft (30.0f);
    g.setColour (col::textDim);
    g.setFont (headerFont (14.0f));
    g.drawText ("GR", labelArea, juce::Justification::centred);

    auto txt = r.removeFromRight (62.0f);
    const float amount = juce::jlimit (0.0f, 1.0f, -shown / 24.0f);
    auto bar = r.reduced (2.0f, 4.0f);
    g.setColour (juce::Colour (0x20ffffff));
    g.fillRect (bar);
    g.setColour (colour);
    g.fillRect (bar.withLeft (bar.getRight() - bar.getWidth() * amount));
    if (shown > 0.05f) // upward gain (Mythic)
    {
        g.setColour (col::green);
        g.fillRect (bar.withWidth (bar.getWidth() * juce::jlimit (0.0f, 1.0f, shown / 24.0f)));
    }
    g.setColour (col::text);
    g.drawText (juce::String (shown, 1) + " dB", txt, juce::Justification::centred);
}

//==============================================================================
juce::String geekTier (float g01, juce::Colour& c)
{
    if (g01 < 0.12f) { c = col::grey;      return "COMMON"; }
    if (g01 < 0.30f) { c = col::green;     return "UNCOMMON"; }
    if (g01 < 0.50f) { c = col::blue;      return "RARE"; }
    if (g01 < 0.70f) { c = col::magenta;   return "EPIC"; }
    if (g01 < 0.88f) { c = col::legendary; return "LEGENDARY"; }
    c = col::mythic;                         return "MYTHIC";
}

LootTable::LootTable (LootLabProcessor& p) : proc (p)
{
    fftData.assign ((size_t) fftSize * 2, 0.0f);
    spectrumDb.assign ((size_t) numCols, -120.0f);
    startTimerHz (30);
}

LootTable::~LootTable() { stopTimer(); }

void LootTable::resized()
{
    auto r = getLocalBounds().toFloat().reduced (10.0f, 10.0f);
    const float gap = 10.0f;
    const float w = r.getWidth() - gap * 3.0f;
    eqArea = r.removeFromLeft (w * 0.47f);   r.removeFromLeft (gap);
    lufsArea = r.removeFromLeft (w * 0.175f); r.removeFromLeft (gap);
    dbArea = r.removeFromLeft (w * 0.15f);   r.removeFromLeft (gap);
    geekArea = r;
}

void LootTable::mouseDown (const juce::MouseEvent& e)
{
    if (lufsArea.contains (e.position) || dbArea.contains (e.position))
    {
        proc.resetLoudnessRequested = true;
        peakHold[0] = peakHold[1] = -100.0f;
        clipHold = 0;
    }
}

void LootTable::timerCallback()
{
    updateSpectrum();

    for (int c = 0; c < 2; ++c)
    {
        const float v = proc.peakDb[c].exchange (-100.0f);
        peakShown[c] = std::max (v, peakShown[c] - 1.2f);
        if (v >= peakHold[c]) { peakHold[c] = v; holdFrames[c] = 45; }
        else if (--holdFrames[c] <= 0) peakHold[c] = std::max (peakShown[c], peakHold[c] - 0.6f);
        if (v > -0.1f) clipHold = 60;
    }
    if (clipHold > 0) --clipHold;
    rmsShown = proc.rmsDb.load();

    updateGeek();
    repaint();
}

void LootTable::updateSpectrum()
{
    const double sr = proc.currentSampleRate();
    std::fill (fftData.begin(), fftData.end(), 0.0f);
    proc.scope.copyLatest (fftData.data(), fftSize);
    window.multiplyWithWindowingTable (fftData.data(), (size_t) fftSize);
    fft.performFrequencyOnlyForwardTransform (fftData.data(), true);

    const float norm = 4.0f / (float) fftSize;
    for (int x = 0; x < numCols; ++x)
    {
        const float f0 = 20.0f * std::pow (1000.0f, (float) x / (float) numCols);
        const float f1 = 20.0f * std::pow (1000.0f, (float) (x + 1) / (float) numCols);
        int b0 = (int) std::floor (f0 / sr * fftSize), b1 = (int) std::ceil (f1 / sr * fftSize);
        b0 = juce::jlimit (1, fftSize / 2 - 1, b0);
        b1 = juce::jlimit (b0 + 1, fftSize / 2, b1);
        float m = 0.0f;
        for (int b = b0; b < b1; ++b) m = std::max (m, fftData[(size_t) b]);
        const float fc = std::sqrt (f0 * f1);
        float db = gainToDb (m * norm) + 3.0f * std::log2 (fc / 1000.0f); // pink-ish tilt
        auto& s = spectrumDb[(size_t) x];
        s = db > s ? s + (db - s) * 0.45f : std::max (db, s - 0.9f);
    }
}

void LootTable::updateGeek()
{
    auto v = [this] (const juce::String& id) { return proc.apvts.getRawParameterValue (id)->load(); };
    float driveSum = 0.0f, levelDev = 0.0f;
    for (int b = 0; b < 4; ++b) { driveSum += v (ids::satDrive (b)); levelDev += std::abs (v (ids::satLevel (b))); }
    const float sat = v (ids::satOn) > 0.5f ? (driveSum / 400.0f) * (0.4f + 0.6f * v (ids::satMix) / 100.0f) * 0.85f
                                              + std::min (1.0f, levelDev / 48.0f) * 0.15f : 0.0f;
    const float dAmt = v (ids::dmgAmt) / 100.0f;
    const float dmg = v (ids::dmgOn) > 0.5f ? dAmt * 0.8f + (v (ids::dmgCrunch) / 100.0f) * (0.05f + 0.15f * dAmt) : 0.0f;
    const float myth = v (ids::mythOn) > 0.5f ? v (ids::mythic) / 100.0f : 0.0f;
    const float leg = v (ids::legOn) > 0.5f ? v (ids::legendary) / 100.0f : 0.0f;
    const float heat = std::min (1.0f, (std::abs (v (ids::inGain)) + std::abs (v (ids::outGain))) / 36.0f);
    float base = 0.20f * sat + 0.25f * dmg + 0.25f * myth + 0.20f * leg + 0.04f * v (ids::clip) + 0.06f * heat;
    if (v (ids::bypass) > 0.5f) base = 0.0f;
    geekBase = juce::jlimit (0.0f, 1.0f, base);

    if (++geekTick >= 4)
    {
        geekTick = 0;
        const float jitter = (rng.nextFloat() + rng.nextFloat() - 1.0f) * (35.0f + 750.0f * geekBase);
        geekTarget = std::max (0.0f, std::pow (geekBase, 1.1f) * 9001.0f + jitter + rng.nextFloat() * 60.0f);
    }
    geekShown += (geekTarget - geekShown) * 0.3f;
}

//==============================================================================
void LootTable::paintCellFrame (juce::Graphics& g, juce::Rectangle<float> r, const juce::String& title,
                                juce::Colour rarity, float strip)
{
    drawItemCell (g, r, rarity, strip, false);
    auto t = r.withHeight (24.0f);
    g.setGradientFill (juce::ColourGradient (col::teal, t.getX(), t.getY(), col::teal.withMultipliedAlpha (0.4f), t.getRight(), t.getY(), false));
    g.fillRect (t);
    g.setColour (col::text);
    g.setFont (headerFont (17.0f));
    g.drawText (title, t.withTrimmedLeft (10.0f), juce::Justification::centredLeft);
}

static float xForFreq (float f, juce::Rectangle<float> r)
{
    return r.getX() + r.getWidth() * std::log (f / 20.0f) / std::log (1000.0f);
}

void LootTable::paintSpectrum (juce::Graphics& g, juce::Rectangle<float> cell)
{
    paintCellFrame (g, cell, "EQ  //  SPECTRUM", col::blue, 1.0f);
    auto r = cell.withTrimmedTop (28.0f).reduced (8.0f, 4.0f).withTrimmedBottom (22.0f);

    g.setColour (juce::Colours::black.withAlpha (0.35f));
    g.fillRect (r);

    const float topDb = 6.0f, botDb = -78.0f;
    auto yFor = [&] (float db) { return juce::jmap (juce::jlimit (botDb, topDb, db), botDb, topDb, r.getBottom(), r.getY()); };

    // demolisher zone 50-130 Hz
    {
        const float x0 = xForFreq (50.0f, r), x1 = xForFreq (130.0f, r);
        const bool on = proc.apvts.getRawParameterValue (ids::dmgOn)->load() > 0.5f;
        const float amt = proc.apvts.getRawParameterValue (ids::dmgAmt)->load() / 100.0f;
        g.setColour (col::mythic.withAlpha (on ? 0.08f + 0.22f * amt : 0.04f));
        g.fillRect (x0, r.getY(), x1 - x0, r.getHeight());
        g.setColour (col::mythic.withAlpha (0.7f));
        g.setFont (headerFont (12.0f));
        g.drawText ("DMG", juce::Rectangle<float> (x0, r.getY() + 2.0f, x1 - x0, 12.0f), juce::Justification::centred);
    }

    // grid
    g.setFont (bodyFont (12.0f));
    for (float f : { 50.0f, 100.0f, 200.0f, 500.0f, 1000.0f, 2000.0f, 5000.0f, 10000.0f })
    {
        const float x = xForFreq (f, r);
        g.setColour (juce::Colour (0x14ffffff));
        g.fillRect (x, r.getY(), 1.0f, r.getHeight());
        g.setColour (col::textDim);
        const auto t = f >= 1000.0f ? juce::String ((int) (f / 1000.0f)) + "k" : juce::String ((int) f);
        g.drawText (t, juce::Rectangle<float> (x - 20.0f, r.getBottom() + 2.0f, 40.0f, 16.0f), juce::Justification::centred);
    }
    for (float db = 0.0f; db > botDb; db -= 12.0f)
    {
        g.setColour (juce::Colour (0x10ffffff));
        g.fillRect (r.getX(), yFor (db), r.getWidth(), 1.0f);
    }

    // saturator crossovers
    for (float f : { 150.0f, 1200.0f, 6000.0f })
    {
        const float x = xForFreq (f, r);
        g.setColour (col::blue.withAlpha (0.45f));
        for (float y = r.getY(); y < r.getBottom(); y += 6.0f)
            g.fillRect (x, y, 1.0f, 3.0f);
    }

    juce::Path line, fill;
    for (int i = 0; i < numCols; ++i)
    {
        const float x = r.getX() + r.getWidth() * ((float) i + 0.5f) / (float) numCols;
        const float y = yFor (spectrumDb[(size_t) i]);
        if (i == 0) line.startNewSubPath (x, y); else line.lineTo (x, y);
    }
    fill = line;
    fill.lineTo (r.getRight(), r.getBottom());
    fill.lineTo (r.getX(), r.getBottom());
    fill.closeSubPath();

    juce::Graphics::ScopedSaveState ss (g);
    g.reduceClipRegion (r.toNearestInt());
    g.setGradientFill (juce::ColourGradient (col::cyan.withAlpha (0.45f), r.getX(), r.getY(),
                                             col::teal.withAlpha (0.05f), r.getX(), r.getBottom(), false));
    g.fillPath (fill);
    g.setColour (col::cyan.withAlpha (0.35f));
    g.strokePath (line, juce::PathStrokeType (4.0f));
    g.setColour (juce::Colours::white.withAlpha (0.9f));
    g.strokePath (line, juce::PathStrokeType (1.4f));
}

void LootTable::paintLufs (juce::Graphics& g, juce::Rectangle<float> cell)
{
    paintCellFrame (g, cell, "LUFS", col::green, juce::jlimit (0.0f, 1.0f, (proc.loudness.shortTerm.load() + 40.0f) / 40.0f));
    auto r = cell.withTrimmedTop (30.0f).reduced (10.0f, 2.0f).withTrimmedBottom (18.0f);

    auto fmt = [] (float v) { return v <= -69.9f ? juce::String ("--.-") : juce::String (v, 1); };
    const float rowH = r.getHeight() / 3.0f;
    const std::pair<const char*, float> rows[] = {
        { "MOMENTARY", proc.loudness.momentary.load() },
        { "SHORT-TERM", proc.loudness.shortTerm.load() },
        { "INTEGRATED", proc.loudness.integrated.load() } };
    for (int i = 0; i < 3; ++i)
    {
        auto row = r.removeFromTop (rowH);
        g.setColour (col::textDim);
        g.setFont (headerFont (13.0f));
        g.drawText (rows[i].first, row.removeFromTop (14.0f), juce::Justification::centredLeft);
        g.setColour (i == 2 ? col::green : col::text);
        g.setFont (headerFont (std::min (32.0f, row.getHeight() * 1.05f)));
        g.drawText (fmt (rows[i].second), row.withTrimmedRight (34.0f), juce::Justification::centredRight);
        g.setColour (col::textDim);
        g.setFont (headerFont (13.0f));
        g.drawText ("LUFS", row.removeFromRight (32.0f), juce::Justification::centredRight);
    }
    g.setColour (col::textDim.withAlpha (0.7f));
    g.setFont (bodyFont (11.0f));
    g.drawText ("CLICK TO RESET", cell.removeFromBottom (32.0f).withTrimmedBottom (16.0f), juce::Justification::centred);
}

void LootTable::paintDb (juce::Graphics& g, juce::Rectangle<float> cell)
{
    const float peakMax = std::max (peakHold[0], peakHold[1]);
    paintCellFrame (g, cell, "-dB", clipHold > 0 ? col::mythic : col::yellow, juce::jlimit (0.0f, 1.0f, (peakMax + 60.0f) / 60.0f));
    auto r = cell.withTrimmedTop (32.0f).reduced (10.0f, 4.0f).withTrimmedBottom (12.0f);

    auto bars = r.removeFromLeft (44.0f);
    const float lo = -60.0f, hi = 3.0f;
    for (int c = 0; c < 2; ++c)
    {
        auto b = bars.removeFromLeft (20.0f).reduced (2.0f, 0.0f);
        g.setColour (juce::Colours::black.withAlpha (0.45f));
        g.fillRect (b);
        const float level = juce::jmap (juce::jlimit (lo, hi, peakShown[c]), lo, hi, 0.0f, 1.0f);
        for (float y = b.getBottom() - 4.0f; y >= b.getY(); y -= 4.0f)
        {
            const float frac = (b.getBottom() - y) / b.getHeight();
            if (frac > level) break;
            const float db = juce::jmap (frac, lo, hi);
            g.setColour (db > -3.0f ? col::mythic : db > -12.0f ? col::yellow : col::green);
            g.fillRect (b.getX(), y, b.getWidth(), 3.0f);
        }
        const float hy = juce::jmap (juce::jlimit (lo, hi, peakHold[c]), lo, hi, b.getBottom(), b.getY());
        g.setColour (juce::Colours::white);
        g.fillRect (b.getX(), hy, b.getWidth(), 2.0f);
    }

    r.removeFromLeft (6.0f);
    auto fmt = [] (float v) { return v <= -99.0f ? juce::String ("-inf") : juce::String (v, 1); };
    g.setColour (col::textDim);
    g.setFont (headerFont (13.0f));
    g.drawText ("PEAK", r.removeFromTop (15.0f), juce::Justification::centredLeft);
    g.setColour (clipHold > 0 ? col::mythic : col::text);
    g.setFont (headerFont (27.0f));
    g.drawText (fmt (peakMax), r.removeFromTop (30.0f), juce::Justification::centredLeft);
    r.removeFromTop (6.0f);
    g.setColour (col::textDim);
    g.setFont (headerFont (13.0f));
    g.drawText ("RMS", r.removeFromTop (15.0f), juce::Justification::centredLeft);
    g.setColour (col::text);
    g.setFont (headerFont (27.0f));
    g.drawText (fmt (rmsShown < -99.0f ? -100.0f : rmsShown), r.removeFromTop (30.0f), juce::Justification::centredLeft);
    if (clipHold > 0)
    {
        g.setColour (col::mythic);
        g.setFont (headerFont (15.0f));
        g.drawText ("CLIP!", r.removeFromTop (20.0f), juce::Justification::centredLeft);
    }
}

void LootTable::paintGeek (juce::Graphics& g, juce::Rectangle<float> cell)
{
    juce::Colour tierCol;
    const float g01 = juce::jlimit (0.0f, 1.0f, geekShown / 9001.0f);
    const auto tier = geekTier (g01, tierCol);
    paintCellFrame (g, cell, "GEEK METER", tierCol, std::max (0.002f, g01));
    auto r = cell.withTrimmedTop (30.0f).reduced (12.0f, 4.0f).withTrimmedBottom (12.0f);

    // tier tag
    auto tag = r.removeFromTop (24.0f);
    g.setFont (headerFont (17.0f));
    const float tw = juce::GlyphArrangement::getStringWidth (g.getCurrentFont(), tier) + 18.0f;
    auto pill = tag.withWidth (tw);
    g.setColour (tierCol.withAlpha (0.25f));
    g.fillRect (pill);
    g.setColour (tierCol);
    g.drawRect (pill, 1.2f);
    g.drawText (tier, pill, juce::Justification::centred);
    g.setColour (col::textDim);
    g.setFont (headerFont (13.0f));
    g.drawText ("LOOT ROLL", tag, juce::Justification::centredRight);

    // big number
    auto numArea = r.removeFromTop (r.getHeight() * 0.58f);
    const int shown = juce::roundToInt (geekShown);
    juce::String num = juce::String (shown);
    if (shown >= 1000) num = juce::String (shown / 1000) + "," + juce::String (shown % 1000).paddedLeft ('0', 3);
    g.setColour (tierCol.withAlpha (0.25f));
    g.setFont (headerFont (numArea.getHeight() * 0.98f));
    g.drawText (num, numArea.translated (0.0f, 2.0f), juce::Justification::centred);
    g.setColour (shown > 9000 ? col::mythicGlow : tierCol.interpolatedWith (juce::Colours::white, 0.6f));
    g.drawText (num, numArea, juce::Justification::centred);

    // segmented roll bar
    auto bar = r.removeFromTop (18.0f);
    const int segs = 24;
    const float sw = bar.getWidth() / (float) segs;
    for (int i = 0; i < segs; ++i)
    {
        const float f = ((float) i + 0.5f) / (float) segs;
        juce::Colour sc;
        geekTier (f, sc);
        auto s = juce::Rectangle<float> (bar.getX() + (float) i * sw + 1.0f, bar.getY(), sw - 2.0f, bar.getHeight());
        g.setColour (f <= g01 ? sc : juce::Colour (0x22ffffff));
        g.fillRect (s);
    }
    g.setColour (col::textDim.withAlpha (0.8f));
    g.setFont (bodyFont (11.0f));
    g.drawText (shown > 9000 ? "IT'S OVER 9000" : "ADD EFFECTS TO ROLL HIGHER", r, juce::Justification::centred);
}

void LootTable::paint (juce::Graphics& g)
{
    paintSpectrum (g, eqArea);
    paintLufs (g, lufsArea);
    paintDb (g, dbArea);
    paintGeek (g, geekArea);
}
} // namespace lab::ui
