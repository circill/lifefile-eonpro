#include "PluginEditor.h"

using namespace lab::ui;

namespace
{
    const char* bandTitle[] = { "SUB", "LOW-MID", "HI-MID", "AIR", "MIX" };
    const char* bandRange[] = { "< 150 HZ", "150 - 1.2K", "1.2K - 6K", "> 6K", "WET / DRY" };
    const juce::Colour bandColour[] = { col::orange, col::yellow, col::green, col::blue, col::cyan };

    juce::Image makeBackdrop()
    {
        // Paint a tiny, foggy winter scene and let upscaling blur it (like the out-of-focus game world).
        const int w = 240, h = 160;
        juce::Image img (juce::Image::RGB, w, h, true);
        juce::Graphics g (img);
        g.setGradientFill (juce::ColourGradient (juce::Colour (0xff6b767d), 0, 0, juce::Colour (0xff3a4247), 0, h * 0.55f, false));
        g.fillAll();
        juce::Random r (1337);
        // treeline
        for (int i = 0; i < 70; ++i)
        {
            const float x = r.nextFloat() * w, top = h * (0.12f + r.nextFloat() * 0.25f);
            g.setColour (juce::Colour (0xff23292c).withAlpha (0.25f + r.nextFloat() * 0.35f));
            g.fillRect (x, top, 1.0f + r.nextFloat() * 2.5f, h * 0.6f - top);
            g.fillEllipse (x - 6.0f, top, 13.0f, h * 0.18f);
        }
        // ground + snow
        g.setGradientFill (juce::ColourGradient (juce::Colour (0xff2f3538), 0, h * 0.55f, juce::Colour (0xff15181a), 0, (float) h, false));
        g.fillRect (0.0f, h * 0.55f, (float) w, h * 0.45f);
        for (int i = 0; i < 45; ++i)
        {
            g.setColour (juce::Colour (0xffd9e2e6).withAlpha (0.10f + r.nextFloat() * 0.22f));
            g.fillEllipse (r.nextFloat() * w, h * (0.55f + r.nextFloat() * 0.4f), 10.0f + r.nextFloat() * 40.0f, 3.0f + r.nextFloat() * 8.0f);
        }
        // fence / rail lines
        g.setColour (juce::Colour (0xff1b1f21).withAlpha (0.6f));
        g.fillRect (0.0f, h * 0.72f, (float) w, 2.0f);
        g.fillRect (0.0f, h * 0.86f, (float) w, 3.0f);

        juce::ImageConvolutionKernel k (5);
        k.createGaussianBlur (2.2f);
        k.applyToImage (img, img, img.getBounds());
        return img;
    }

    void drawThermometer (juce::Graphics& g, juce::Rectangle<float> r, float fill, juce::Colour c)
    {
        auto tube = r.withSizeKeepingCentre (8.0f, r.getHeight() - 10.0f).withY (r.getY());
        g.setColour (juce::Colours::white.withAlpha (0.8f));
        g.drawRoundedRectangle (tube, 4.0f, 1.5f);
        g.drawEllipse (r.getCentreX() - 7.0f, r.getBottom() - 14.0f, 14.0f, 14.0f, 1.5f);
        g.setColour (c);
        g.fillEllipse (r.getCentreX() - 5.0f, r.getBottom() - 12.0f, 10.0f, 10.0f);
        const float fh = (tube.getHeight() - 4.0f) * juce::jlimit (0.0f, 1.0f, fill);
        g.fillRect (tube.getCentreX() - 2.0f, tube.getBottom() - 2.0f - fh, 4.0f, fh + 3.0f);
    }

    void drawCross (juce::Graphics& g, juce::Rectangle<float> r, juce::Colour c)
    {
        auto sq = r.withSizeKeepingCentre (26.0f, 26.0f);
        juce::Path p;
        p.addRectangle (sq.reduced (8.5f, 0.0f));
        p.addRectangle (sq.reduced (0.0f, 8.5f));
        p.setUsingNonZeroWinding (true);
        g.setColour (c);
        g.fillPath (p);
        g.setColour (juce::Colours::white.withAlpha (0.85f));
        juce::Path o;
        o.startNewSubPath (sq.getX() + 8.5f, sq.getY());
        for (auto pt : { juce::Point<float> (sq.getRight() - 8.5f, sq.getY()), { sq.getRight() - 8.5f, sq.getY() + 8.5f },
                         { sq.getRight(), sq.getY() + 8.5f }, { sq.getRight(), sq.getBottom() - 8.5f },
                         { sq.getRight() - 8.5f, sq.getBottom() - 8.5f }, { sq.getRight() - 8.5f, sq.getBottom() },
                         { sq.getX() + 8.5f, sq.getBottom() }, { sq.getX() + 8.5f, sq.getBottom() - 8.5f },
                         { sq.getX(), sq.getBottom() - 8.5f }, { sq.getX(), sq.getY() + 8.5f }, { sq.getX() + 8.5f, sq.getY() + 8.5f } })
            o.lineTo (pt);
        o.closeSubPath();
        g.strokePath (o, juce::PathStrokeType (1.5f));
    }
}

//==============================================================================
LabCanvas::LabCanvas (LootLabProcessor& p)
    : proc (p),
      satPanel  (p.apvts, ids::satOn,  "SATURATOR",  "BAND RIG  //  4-BAND SATURATION (4/4)", KeycardStyle::blue(),      col::blue),
      dmgPanel  (p.apvts, ids::dmgOn,  "DEMOLISHER", "50 - 130 HZ  //  CRUNCH LIMITER",         KeycardStyle::black(),     col::grey),
      mythPanel (p.apvts, ids::mythOn, "MYTHIC",     "MAKE IT SOUND GOOD  //  MAXIMIZE",             KeycardStyle::mythic(),    col::mythic),
      legPanel  (p.apvts, ids::legOn,  "LEGENDARY",  "MULTIBAND GLUE  //  ONE KNOB",            KeycardStyle::legendary(), col::legendary),
      lootPanel (p.apvts, {},          "LOOT TABLE", {},                                         KeycardStyle::green(),     col::green),
      dmgAmt    (p.apvts, ids::dmgAmt,    "DEMOLISH", col::mythic, false),
      dmgCrunch (p.apvts, ids::dmgCrunch, "CRUNCH",   col::orange, false),
      dmgLevel  (p.apvts, ids::dmgLevel,  "LEVEL",    col::grey,   true),
      mythic    (p.apvts, ids::mythic,    "AMOUNT",   col::mythic, false),
      legendary (p.apvts, ids::legendary, "AMOUNT",   col::legendary, false),
      inGain    (p.apvts, ids::inGain,    "INPUT",    col::cyan,   true, false),
      outGain   (p.apvts, ids::outGain,   "OUTPUT",   col::cyan,   true, false),
      satCard  (p.apvts, ids::satMode, KeycardStyle::blue(), col::blue, {
                   "Tape: level-dependent hysteresis into a magnetic saturation curve, head bump, soft HF loss.",
                   "Vinyl: even-order tracing distortion that grows with level and highs, warm mids, rumble cut.",
                   "Tube: single triode. Grid clipping on one side, soft cutoff on the other, bias-shift bloom.",
                   "Dual tube: two inverting triode stages, RC coupling between them and power-supply sag." }, false),
      dmgCard  (p.apvts, ids::dmgMode, KeycardStyle::black(), col::text, {
                   "Sub band slammed into tape hysteresis. CRUNCH widens the loop.",
                   "Tracing grit on the low end. CRUNCH = more 2nd-order rasp.",
                   "Two triodes. CRUNCH = bias blocking / sputter.",
                   "Dual tube into tape: the whole rig." }, false),
      mythCard (p.apvts, ids::mythMode, KeycardStyle::mythic(), col::mythicGlow, {
                   "Balanced up + down, smile tilt",
                   "Bright and loud, fast, air lift",
                   "Warm and smooth, slow, low lift",
                   "Smash: heavy up + down, hard glue" }, true),
      legCard  (p.apvts, ids::legMode, KeycardStyle::legendary(), col::legendary, {
                   "Gentle 2.5:1 bus glue",
                   "Transparent mastering, wide knee",
                   "Slow attack, fast release: punch",
                   "Tames boom and harshness",
                   "OTT-style up + down, knob = depth",
                   "Upward lift for quiet details" }, true),
      dmgGr (col::mythic), mythGr (col::mythicGlow), legGr (col::legendary),
      loot (p)
{
    for (auto* panel : { &satPanel, &dmgPanel, &mythPanel, &legPanel, &lootPanel })
        addAndMakeVisible (panel);

    for (int b = 0; b < 4; ++b)
    {
        satDrive[b] = std::make_unique<SlotKnob> (p.apvts, ids::satDrive (b), "DRIVE", bandColour[b], false);
        satLevel[b] = std::make_unique<SlotKnob> (p.apvts, ids::satLevel (b), "LEVEL", bandColour[b], true);
        satPanel.addAndMakeVisible (*satDrive[b]);
        satPanel.addAndMakeVisible (*satLevel[b]);
    }
    satMix = std::make_unique<SlotKnob> (p.apvts, ids::satMix, "MIX", bandColour[4], false);
    satPanel.addAndMakeVisible (*satMix);

    satPanel.paintExtras = [this] (juce::Graphics& g)
    {
        for (int i = 0; i < 5; ++i)
        {
            auto c = satColumns[i].toFloat();
            auto head = c.removeFromTop (34.0f);
            g.setColour (juce::Colours::black.withAlpha (0.45f));
            g.fillRect (head);
            g.setColour (bandColour[i]);
            g.fillRect (head.removeFromBottom (2.0f));
            g.setFont (headerFont (17.0f));
            g.drawText (bandTitle[i], head.removeFromTop (18.0f), juce::Justification::centred);
            g.setColour (col::textDim);
            g.setFont (headerFont (12.0f));
            g.drawText (bandRange[i], head, juce::Justification::centred);
        }
        // empty inventory slot under MIX
        auto empty = satColumns[4].toFloat().withTrimmedTop (34.0f + 10.0f + 106.0f + 12.0f + 18.0f).withHeight (88.0f)
                                    .withSizeKeepingCentre (88.0f, 88.0f);
        drawItemCell (g, empty, col::grey, 0.0f, false);
        g.setColour (col::textDim.withAlpha (0.6f));
        g.setFont (headerFont (13.0f));
        g.drawText ("EMPTY", empty, juce::Justification::centred);
    };

    // keycards cycle through the lab tiers as the mode changes: blue -> green -> red -> black
    std::vector<KeycardStyle> tiers { KeycardStyle::tier (0), KeycardStyle::tier (1), KeycardStyle::tier (2), KeycardStyle::tier (3) };
    satCard.setModeStyles (tiers);
    dmgCard.setModeStyles (tiers);
    mythCard.setModeStyles (tiers);
    auto legTiers = tiers;
    legTiers.push_back (KeycardStyle::legendary()); // HYPER
    legTiers.push_back (KeycardStyle::legendary()); // LIFT
    legCard.setModeStyles (legTiers);

    satPanel.addAndMakeVisible (satCard);
    dmgPanel.addAndMakeVisible (dmgCard);
    for (auto* k : { &dmgAmt, &dmgCrunch, &dmgLevel })
        dmgPanel.addAndMakeVisible (k);
    dmgPanel.addAndMakeVisible (dmgGr);

    mythPanel.addAndMakeVisible (mythCard);
    mythPanel.addAndMakeVisible (mythic);
    mythPanel.addAndMakeVisible (mythGr);
    legPanel.addAndMakeVisible (legCard);
    legPanel.addAndMakeVisible (legendary);
    legPanel.addAndMakeVisible (legGr);

    lootPanel.addAndMakeVisible (loot);

    addAndMakeVisible (inGain);
    addAndMakeVisible (outGain);
    clipButton.getProperties().set ("style", "hot");
    clipButton.getProperties().set ("accent", (juce::int64) col::yellow.getARGB());
    bypassButton.getProperties().set ("style", "hot");
    bypassButton.getProperties().set ("accent", (juce::int64) col::mythic.getARGB());
    clipButton.setTooltip ("Soft safety clipper on the output (ceiling ~ -0.3 dBFS)");
    bypassButton.setTooltip ("Bypass the whole plugin (latency compensated)");
    resetButton.setTooltip ("Reset LUFS integration and peak holds");
    resetButton.onClick = [this] { proc.resetLoudnessRequested = true; };
    addAndMakeVisible (clipButton);
    addAndMakeVisible (bypassButton);
    addAndMakeVisible (resetButton);
    clipAtt = std::make_unique<APVTS::ButtonAttachment> (p.apvts, ids::clip, clipButton);
    bypassAtt = std::make_unique<APVTS::ButtonAttachment> (p.apvts, ids::bypass, bypassButton);

    backdrop = makeBackdrop();
    setSize (W, H);
    startTimerHz (30);
}

LabCanvas::~LabCanvas() { stopTimer(); }

void LabCanvas::resized()
{
    satPanel.setBounds (14, 70, 560, 446);
    dmgPanel.setBounds (586, 70, 262, 446);
    mythPanel.setBounds (860, 70, 326, 220);
    legPanel.setBounds (860, 296, 326, 220);
    lootPanel.setBounds (14, 528, 1172, 266);

    // --- saturator: 5 columns ---
    {
        auto body = satPanel.getBodyArea().reduced (10, 10);
        satCard.setBounds (body.removeFromBottom (90).reduced (4, 0));
        body.removeFromBottom (6);
        const int colW = body.getWidth() / 5;
        for (int i = 0; i < 5; ++i)
        {
            satColumns[i] = juce::Rectangle<int> (body.getX() + i * colW, body.getY(), colW, body.getHeight()).reduced (4, 0);
            auto c = satColumns[i].withTrimmedTop (34 + 10);
            auto top = c.removeFromTop (106).withSizeKeepingCentre (92, 106);
            c.removeFromTop (12);
            auto bottom = c.removeFromTop (106).withSizeKeepingCentre (92, 106);
            if (i < 4) { satDrive[i]->setBounds (top); satLevel[i]->setBounds (bottom); }
            else satMix->setBounds (top);
        }
    }

    // --- demolisher ---
    {
        auto body = dmgPanel.getBodyArea().reduced (10, 10);
        dmgCard.setBounds (body.removeFromTop (84));
        body.removeFromTop (6);
        dmgAmt.setBounds (body.removeFromTop (128).withSizeKeepingCentre (112, 128));
        body.removeFromTop (6);
        auto row = body.removeFromTop (106);
        const int half = row.getWidth() / 2;
        dmgCrunch.setBounds (row.removeFromLeft (half).withSizeKeepingCentre (92, 106));
        dmgLevel.setBounds (row.withSizeKeepingCentre (92, 106));
        body.removeFromTop (8);
        dmgGr.setBounds (body.removeFromTop (22));
    }

    // --- mythic / legendary ---
    auto layoutRare = [] (ModulePanel& panel, KeycardSelector& card, SlotKnob& knob, GrMeter& gr)
    {
        auto body = panel.getBodyArea().reduced (8, 6);
        auto knobArea = body.removeFromRight (118);
        knob.setBounds (knobArea.withSizeKeepingCentre (112, 120));
        body.removeFromRight (6);
        gr.setBounds (body.removeFromBottom (20));
        card.setBounds (body);
    };
    layoutRare (mythPanel, mythCard, mythic, mythGr);
    layoutRare (legPanel, legCard, legendary, legGr);

    loot.setBounds (lootPanel.getBodyArea());

    // --- hotbar ---
    const float slot = 66.0f, gap = 8.0f;
    const float x0 = (float) W * 0.5f - (slot * 5.0f + gap * 4.0f) * 0.5f;
    for (int i = 0; i < 5; ++i)
        hotbarSlots[i] = { x0 + (float) i * (slot + gap), 806.0f, slot, slot };
    inGain.setBounds (hotbarSlots[0].toNearestInt());
    outGain.setBounds (hotbarSlots[1].toNearestInt());
    clipButton.setBounds (hotbarSlots[2].toNearestInt());
    resetButton.setBounds (hotbarSlots[3].toNearestInt());
    bypassButton.setBounds (hotbarSlots[4].toNearestInt());
}

void LabCanvas::timerCallback()
{
    auto v = [this] (const juce::String& id) { return proc.apvts.getRawParameterValue (id)->load(); };
    satPanel.setActive (v (ids::satOn) > 0.5f);
    dmgPanel.setActive (v (ids::dmgOn) > 0.5f);
    mythPanel.setActive (v (ids::mythOn) > 0.5f);
    legPanel.setActive (v (ids::legOn) > 0.5f);

    satPanel.setCardStyle (satCard.getCurrentStyle());
    dmgPanel.setCardStyle (dmgCard.getCurrentStyle());
    mythPanel.setCardStyle (mythCard.getCurrentStyle());
    legPanel.setCardStyle (legCard.getCurrentStyle());

    mythCard.setGlow (mythPanel.isActive() ? 0.15f + 0.85f * v (ids::mythic) / 100.0f : 0.0f);
    legCard.setGlow (legPanel.isActive() ? 0.15f + 0.85f * v (ids::legendary) / 100.0f : 0.0f);

    dmgGr.setGr (proc.dmgGrDb.load());
    mythGr.setGr (proc.mythGrDb.load());
    legGr.setGr (proc.legGrDb.load());

    repaint (0, 796, W, 84);   // hotbar + status icons
    repaint (W - 420, 0, 420, 58);
}

//==============================================================================
void LabCanvas::paintBackground (juce::Graphics& g)
{
    g.setImageResamplingQuality (juce::Graphics::highResamplingQuality);
    g.drawImage (backdrop, getLocalBounds().toFloat());
    g.setColour (juce::Colours::black.withAlpha (0.38f));
    g.fillAll();
    g.setGradientFill (juce::ColourGradient (juce::Colours::transparentBlack, W * 0.5f, H * 0.45f,
                                             juce::Colours::black.withAlpha (0.55f), 0.0f, 0.0f, true));
    g.fillAll();
}

void LabCanvas::paintTopBar (juce::Graphics& g)
{
    auto bar = juce::Rectangle<float> (0.0f, 0.0f, (float) W, 58.0f);
    g.setGradientFill (juce::ColourGradient (juce::Colours::black.withAlpha (0.92f), 0, 0, juce::Colours::black.withAlpha (0.6f), 0, 58, false));
    g.fillRect (bar);
    g.setColour (col::cyan.withAlpha (0.8f));
    g.fillRect (bar.removeFromBottom (2.0f));

    // atom-ish emblem
    {
        const juce::Point<float> c (38.0f, 29.0f);
        g.setColour (col::cyan.withAlpha (0.25f));
        g.fillEllipse (c.x - 22.0f, c.y - 22.0f, 44.0f, 44.0f);
        g.setColour (col::cyan);
        for (int i = 0; i < 3; ++i)
        {
            juce::Path orbit;
            orbit.addEllipse (-18.0f, -7.0f, 36.0f, 14.0f);
            g.strokePath (orbit, juce::PathStrokeType (1.6f),
                          juce::AffineTransform::rotation ((float) i * juce::MathConstants<float>::pi / 3.0f).translated (c));
        }
        g.setColour (juce::Colours::white);
        g.fillEllipse (c.x - 4.0f, c.y - 4.0f, 8.0f, 8.0f);
    }

    g.setColour (col::text);
    g.setFont (headerFont (38.0f));
    g.drawText ("LOOT LAB", juce::Rectangle<float> (70.0f, 2.0f, 260.0f, 38.0f), juce::Justification::centredLeft);
    g.setColour (col::tealLight);
    g.setFont (headerFont (14.0f));
    g.drawText ("DESCEND INTO THE MIX  //  MULTIBAND LOOT PROCESSOR", juce::Rectangle<float> (72.0f, 36.0f, 420.0f, 16.0f), juce::Justification::centredLeft);

    // rarity legend, map style
    float x = 470.0f;
    const std::pair<const char*, juce::Colour> legend[] = { { "COMMON", col::grey }, { "RARE", col::blue },
        { "EPIC", col::magenta }, { "LEGENDARY", col::legendary }, { "MYTHIC", col::mythic } };
    g.setFont (headerFont (14.0f));
    for (auto& [name, c] : legend)
    {
        g.setColour (c);
        g.fillRect (x, 24.0f, 10.0f, 10.0f);
        g.setColour (col::textDim);
        const float tw = juce::GlyphArrangement::getStringWidth (g.getCurrentFont(), name);
        g.drawText (name, juce::Rectangle<float> (x + 14.0f, 20.0f, tw + 4.0f, 18.0f), juce::Justification::centredLeft);
        x += tw + 30.0f;
    }

    // server-info style stats
    auto stats = juce::Rectangle<float> ((float) W - 300.0f, 6.0f, 286.0f, 46.0f);
    auto row = [&] (const juce::String& k, const juce::String& v, juce::Rectangle<float> r)
    {
        g.setColour (col::textDim);
        g.setFont (headerFont (15.0f));
        g.drawText (k, r, juce::Justification::centredLeft);
        g.setColour (col::text);
        g.setFont (headerFont (19.0f));
        g.drawText (v, r, juce::Justification::centredRight);
    };
    const auto sr = proc.currentSampleRate();
    row ("SAMPLE RATE", juce::String (juce::roundToInt (sr)) + "  (x" + juce::String (proc.oversamplingFactor()) + ")", stats.removeFromTop (23.0f));
    row ("LATENCY", juce::String (proc.getLatencySamples()) + " SMP", stats);
}

void LabCanvas::paintHotbar (juce::Graphics& g)
{
    // stamina-style output bar, bottom-left
    {
        auto r = juce::Rectangle<float> (24.0f, 832.0f, 300.0f, 14.0f);
        g.setColour (col::textDim);
        g.setFont (headerFont (14.0f));
        g.drawText ("OUTPUT RMS", r.withY (r.getY() - 20.0f).withHeight (18.0f), juce::Justification::centredLeft);
        g.setColour (juce::Colours::black.withAlpha (0.5f));
        g.fillRect (r.withHeight (6.0f).withY (r.getY() + 4.0f));
        const float rms = juce::jlimit (0.0f, 1.0f, (loot.getOutputRms() + 48.0f) / 48.0f);
        g.setColour (juce::Colours::white.withAlpha (0.9f));
        g.fillRect (r.withHeight (6.0f).withY (r.getY() + 4.0f).withWidth (r.getWidth() * rms));
    }

    // status icons, bottom-right
    {
        juce::Colour tc;
        geekTier (loot.getGeek01(), tc);
        drawThermometer (g, { 1060.0f, 810.0f, 30.0f, 52.0f }, loot.getGeek01(), tc);
        g.setColour (juce::Colours::white.withAlpha (0.6f));
        g.fillRect (1105.0f, 820.0f, 2.0f, 30.0f);
        drawCross (g, { 1120.0f, 816.0f, 50.0f, 40.0f }, loot.isClipping() ? col::mythic : col::green.withAlpha (0.8f));
        g.setColour (col::textDim);
        g.setFont (headerFont (12.0f));
        g.drawText ("GEEK", juce::Rectangle<float> (1050.0f, 860.0f, 50.0f, 14.0f), juce::Justification::centred);
        g.drawText (loot.isClipping() ? "CLIP" : "OK", juce::Rectangle<float> (1120.0f, 860.0f, 50.0f, 14.0f), juce::Justification::centred);
    }
}

void LabCanvas::paint (juce::Graphics& g)
{
    paintBackground (g);
    paintTopBar (g);
    paintHotbar (g);
}

void LabCanvas::paintOverChildren (juce::Graphics& g)
{
    const char* names[] = { "IN", "OUT", nullptr, nullptr, nullptr };
    for (int i = 0; i < 5; ++i)
    {
        drawSlotBadge (g, hotbarSlots[i], i + 1);
        if (names[i] != nullptr)
        {
            g.setColour (col::textDim);
            g.setFont (headerFont (12.0f));
            g.drawText (names[i], hotbarSlots[i].reduced (4.0f, 2.0f), juce::Justification::topLeft);
        }
    }
}

//==============================================================================
LootLabEditor::LootLabEditor (LootLabProcessor& p)
    : AudioProcessorEditor (p), canvas (p)
{
    setLookAndFeel (&lnf);
    addAndMakeVisible (canvas);
    setResizable (true, true);
    setResizeLimits (LabCanvas::W * 6 / 10, LabCanvas::H * 6 / 10, LabCanvas::W * 3 / 2, LabCanvas::H * 3 / 2);
    getConstrainer()->setFixedAspectRatio ((double) LabCanvas::W / (double) LabCanvas::H);
    setSize (LabCanvas::W * 9 / 10, LabCanvas::H * 9 / 10);
}

LootLabEditor::~LootLabEditor()
{
    setLookAndFeel (nullptr);
}

void LootLabEditor::resized()
{
    canvas.setTransform (juce::AffineTransform::scale ((float) getWidth() / (float) LabCanvas::W));
    canvas.setBounds (0, 0, LabCanvas::W, LabCanvas::H);
}
