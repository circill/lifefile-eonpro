# LOOT LAB — multiband loot processor (VST3)

A lab-survival themed VST3 effect: a 4-band saturator, a 50–130 Hz "demolisher", the **MYTHIC** (red)
and **LEGENDARY** (gold) one-knob processors, and a live **LOOT TABLE** of meters.

![Loot Lab](docs/screenshot.png)

## Signal chain (2x oversampled)

`INPUT → SATURATOR → DEMOLISHER → LEGENDARY → MYTHIC → OUTPUT (→ optional SAFETY CLIP)`

| Module | What it does | Controls |
|---|---|---|
| **SATURATOR** (blue keycard) | Phase-coherent 4-band split (150 Hz / 1.2 kHz / 6 kHz). Each band has its own tanh saturator with a little bias for even harmonics, so the drives work like a saturating EQ. | DRIVE ×4, LEVEL ×4 (±12 dB), MIX |
| **DEMOLISHER** (black keycard) | Pulls out 50–130 Hz only and hits it with a fast, instant-attack limiter that has a short release, so it crunches on purpose. Then a hard clip, then bit-step / square-up "crunch". | DEMOLISH, CRUNCH, LEVEL |
| **LEGENDARY** (gold / dark-green keycard) | One-knob 3-band glue compressor (180 Hz / 3.5 kHz). The knob lowers the threshold (−6 → −26 dB), raises the ratio (1:1 → 4:1) and sets auto makeup gain, all at once. | AMOUNT |
| **MYTHIC** (red keycard) | "Make it sound good" maximizer: 3-band downward **and** upward compression, a smile tilt, makeup gain and a soft-knee glue clip. All of it scales with one knob. | AMOUNT |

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
