# SASQUASH

Drum bus suite with a Sasquatch who dances to your low end. Same look and controls as ROAR.

## Get the Windows plugin

1. In your GitHub repo, press **Add file > Upload files** and drag in the `SASQUASH` folder.
2. The first time only, the build recipe has to be at `.github/workflows/sasquash.yml` in the repo. A copy anywhere else does nothing.
3. Open the **Actions** tab and wait for **Build SASQUASH** to finish, then download **SASQUASH-windows**.
4. Copy `SASQUASH.vst3` into `C:\Program Files\Common Files\VST3` and rescan plugins in your DAW.

It can live in the same repo as Crush, ROAR and ToneKitty. The builds do not touch each other.

## Controls

| Control | What it does |
| --- | --- |
| **Swamp / Stomp / Pit** | SSL bus glue, API 2500 punch, modern drum bus in the style of Andrew Wade. The knobs down both sides change with the mode. |
| **Thump** | Pumping low-end weight. |
| **Sizzle** | Cymbal and overhead clarity. |
| **Desk Drive** | Pushes the Neve desk model everything passes through. |
| **Listen** | Play your drums and press it. Four seconds later Input is set for you, judged by your typical hit. |
| **Match** | Keeps loudness the same as the untouched drums while you compare. Switch it off for mixing. |
| **His moves** | One move, or let him choose. Half Time slows him down. |

The cattail is the gain reduction meter: it leans left as the drums are squeezed and the fireflies it passes light up. The timeline shows the last four seconds: all the drums in violet, the low end in mint and magenta, a fang for every hit he felt, a dot for every beat.

Double-click a control to reset it. Hold Shift for fine moves.

## Presets, softest to hardest

1. **Tame Beast**
2. **Soft Footprints**
3. **Canopy Shimmer**
4. **Mossy Glue**
5. **Knuckle Walk**
6. **Cabin Room**
7. **Snapping Turtle**
8. **Van Nuys, 1991**
9. **Breakdown Bog**
10. **Mud Wrestler**
11. **Tree Snapper**
12. **Rabid Backwoods**
13. **SquatchStomp**

Every one expects a level set by LISTEN, so press that first.

## Graphics

Everything that moves is drawn by the graphics card at your monitor's refresh rate. If the driver refuses, the plugin falls back to the processor by itself. To switch by hand, open the **His moves** menu and untick **Draw with the graphics card**.

## How it works

Input > mode > Mix > Thump > Sizzle > Neve desk > Output

- `Source/Engine.h` all the sound, `Squatch.h` the dancer, `MoveData.inc` his moves, `SasquashPlugin.cpp` parameters and window, `Presets.h` presets.
- `Tests/engine_test.cpp` runs on every build and stops it if anything fails.
- `Tools/` holds the scripts that recoloured the logo and exported the moves.

Delay reported to the DAW: 47 samples (about 1 ms) at 44.1 and 48 kHz, 39 at 88.2 and 96, none at 176.4 and 192.

Built with JUCE 9 (check its licence before selling). Labels use Barlow Condensed (SIL Open Font License, in `Assets`).
