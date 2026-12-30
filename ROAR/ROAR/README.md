# ROAR

Vocal compressor, cleaner, scream distortion and gang-vocal maker, built around one lion.

## Get the Windows plugin

1. In your GitHub repo, press **Add file > Upload files** and drag in the `ROAR` folder.
2. The build recipe has to sit at the top of the repo: **Add file > Create new file**, name it `.github/workflows/roar.yml`, and paste in the contents of `roar.yml` (it is next to this folder in the zip).
3. Open the **Actions** tab and wait for **Build ROAR** to finish, then download **ROAR-windows**.
4. Copy `ROAR.vst3` into `C:\Program Files\Common Files\VST3` and rescan plugins in your DAW.

It can live in the same repo as Crush. The two builds do not touch each other.

## Controls

| Control | What it does |
| --- | --- |
| **ROAR** | Compression amount (GR2's Slay). Gain is made up for you, so it gets denser rather than just louder. |
| **Light / Heavy** | Light is gentler and cleaner. Heavy hits harder and adds grit as you push it. |
| **Focus** | Removes room noise and room tail. Learns the room by itself while you play. |
| **Growl** | Breaths. Middle = untouched, left = less, right = more. |
| **Snarl** | S and T sounds. Middle = untouched, left = less, right = more. |
| **Hunt** | Lo-fi scream distortion that tunes its filters to how low or high the scream is. |
| **Warmth, Clarity, Body, Air, Mix** | Tube thickness, harshness catcher, low end, top end, dry blend. |
| **Pride** | Widener plus 0 to 16 lions, each one an extra voice. Click across the eyes to choose how many. |
| **Loose / Blend** | How tightly the lions follow you / how loud they are. |
| **Scatter** | Every lion wanders the stereo field on its own, further and faster as you turn it up. At 0 they snap back to their places. |
| **Width / Tone / modes** | Mono-safe widening of the lead. Click the scope to change its view. |
| **Live** | Low delay for tracking (11 ms at 48 kHz). Switch it off for mixing. |

Presets: 10 mono (Tame Cub up to Rabid) and 10 stereo (Shadow up to Army of Scar), in `Source/Presets.h`.

The whole lion is the gain reduction meter: his mouth snaps open and shut with each vocal peak, his eyes glow and his mane blows with the amount of reduction. Double-click any control to reset it. Hold Shift for fine moves.

## How it works

Input > Focus + Growl > compressor > colour, Warmth, Hunt (4x oversampled) > Body, Air > Clarity > Snarl > Mix > Pride > Output

- `Source/Engine.h` signal path, `Focus.h` noise removal and breaths, `Pride.h` widener and voices, `Lion.h` the animation, `RoarPlugin.cpp` parameters and window.
- `Tests/engine_test.cpp` runs on every build.
- `Tools/` holds the scripts that cut the lion painting into moving parts and draw the lettering.

Delay reported to the DAW: about 73 ms normally, 11 ms in Live (both at 48 kHz). Your DAW lines this up automatically on playback.

Built with JUCE 9 (check its licence before selling). The ROAR and PRIDE lettering is drawn from scratch by `Tools/make_lettering.py`. Knob labels use Barlow Condensed (SIL Open Font License, included in `Assets`).
