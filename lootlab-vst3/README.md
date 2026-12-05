# LOOT LAB — multiband loot processor (VST3)

A lab-survival themed VST3 effect: a 4-band saturator, a 50–130 Hz "demolisher", the **MYTHIC** (red)
and **LEGENDARY** (gold) one-knob processors, and a live **LOOT TABLE** of meters.

![Loot Lab](docs/screenshot.png)

## Signal chain (2x oversampled)

`INPUT → SATURATOR → DEMOLISHER → LEGENDARY → MYTHIC → OUTPUT (→ optional SAFETY CLIP)`

| Module | What it does | Modes (keycard arrows) | Controls |
|---|---|---|---|
| **SATURATOR** (blue keycard) | Phase-coherent 4-band split (150 Hz / 1.2 kHz / 6 kHz). Each band runs the selected analog model with its own drive, level-matched, plus a per-model voicing EQ. | **TAPE** (level-dependent hysteresis into a Langevin magnetic curve, head bump, HF loss) · **VINYL** (even-order tracing distortion that grows with level and highs, rumble cut) · **TUBE** (one triode: grid-conduction clipping, soft cutoff, bias-shift bloom, Miller roll-off) · **DUAL TUBE** (two inverting triode stages with RC coupling and supply sag) | DRIVE ×4, LEVEL ×4, MIX |
| **DEMOLISHER** (black keycard) | Pulls out 50–130 Hz, drives it through an analog rig, then a fast limiter. The new harmonics (100–500 Hz) are the crunch. | **TAPE SLAM** · **VINYL CUT** · **DUAL TUBE** · **FULL STACK** (dual tube into tape) | DEMOLISH, CRUNCH (model character: loop width / tracing grit / bias blocking), LEVEL |
| **MYTHIC** (red keycard) | One-knob "make it sound good" maximizer: 3-band downward + upward compression, tilt, makeup, glue clip. | **A** balanced · **B** bright and loud · **C** warm and smooth · **D** smash | AMOUNT |
| **LEGENDARY** (gold / dark-green keycard) | One-knob 3-band compressor with standard multiband profiles. | **GLUE** · **MASTER** · **PUNCH** · **TAME** · **HYPER** (OTT-style: 88 Hz / 2.5 kHz splits, near-infinite:1 downward above, 4.17:1 upward below, 13.5/132 ms, knob = depth / dry-wet) · **LIFT** (upward) | AMOUNT |

**Changing modes:** click the left or right arrows on a keycard, or scroll over it. The keycard changes tier with each mode: blue → green → red → black. On Legendary, HYPER and LIFT use the dark-green legendary card. The Saturator and Demolisher fade to dry for about 20 ms, swap models, then fade back. The Mythic and Legendary profiles glide into each other over about 180 ms (crossovers, thresholds, ratios, timing and gains), so you can flip between modes while audio plays to compare them, without clicks.

Each module has a power toggle at the top right of its header. When a module is off, its panel shows **SLOT LOCKED**.

The **hotbar** at the bottom has these slots: `1` Input gain, `2` Output gain, `3` Safety clip (soft ceiling at about −0.3 dBFS), `4` Reset loot (LUFS and peak holds), `5` Bypass.

Double-click any knob to reset it. Drag the corner of the window to resize the UI.

## LOOT TABLE

* **EQ**: a spectrum analyzer on a log scale with a +3 dB/oct display tilt. The demolisher zone and the saturator crossovers are marked on it.
* **LUFS**: momentary, short-term and gated integrated loudness (ITU-R BS.1770 K-weighting). Click to reset.
* **-dB**: peak meters for L and R with hold, peak and RMS readouts, and a clip warning.
* **GEEK METER**: a loot roll. It gives a random number that climbs as you add more processing, ranked
  COMMON → UNCOMMON → RARE → EPIC → LEGENDARY → MYTHIC. Max everything out and it goes over 9000.

## Building

You need CMake 3.22+ and a C++17 compiler. JUCE 8.0.4 is downloaded automatically.

```bash
cmake -S lootlab-vst3 -B build -DCMAKE_BUILD_TYPE=Release
```

```bash
cmake --build build --config Release --target LootLab_VST3
```

The plugin is written to `build/LootLab_artefacts/Release/VST3/Loot Lab.vst3`. Copy it to:

* **Windows:** `C:\Program Files\Common Files\VST3\`
* **macOS:** `~/Library/Audio/Plug-Ins/VST3/`. The build is unsigned, so run `xattr -cr "Loot Lab.vst3"` once if macOS blocks it.
* **Linux:** `~/.vst3/`

There is also a standalone app target, `LootLab_Standalone`. To build with a JUCE checkout you already have, add `-DJUCE_DIR=/path/to/JUCE`.

### Prebuilt downloads (GitHub Actions)

`.github/workflows/lootlab-vst3.yml` builds the VST3 for Windows and for macOS (universal) whenever something under
`lootlab-vst3/` changes. You can also run it by hand from the Actions tab. To get the plugin, download the
`LootLab-VST3-windows` / `LootLab-VST3-macos` artifact from the run.

## Credits

The UI font is [Rajdhani](https://fonts.google.com/specimen/Rajdhani) by the Indian Type Foundry (SIL Open Font License, see
`Resources/fonts/OFL.txt`). The keycards, panels and icons are drawn in code.
