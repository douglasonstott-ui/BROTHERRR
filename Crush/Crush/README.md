# Crush

Mastering suite. Signal flow: Dreamcatcher > Buffs saturation, WUMBO and Sparkle > Compressor and EQ
(EQ before or after) > Buffs Warmth and Air > Smooth (with Focus) > Limiter. A safety limiter is
always on at the end.

## Update your GitHub copy
1. Unzip the download and open the `Crush` folder.
2. In your repository on github.com, choose Add file > Upload files.
3. Drag in the whole set of things inside your unzipped `Crush` (including `Assets`), then Commit changes.
4. Open the Actions tab and wait for the green tick, then download Crush-windows.
The build picks up the newest upload by itself, so the workflow file does not change.

## Install (Windows)
Close your music software, replace `Crush.vst3` in `C:\Program Files\Common Files\VST3` with the new one,
then rescan plugins.

## Using it
- Put Crush LAST on the master. Your DAW's bypass button also bypasses the clip protection.
- Turn up speakers only after you have heard it: presets change level.
- EQ: double-click to add or remove a band, drag to move, scroll to change width.
- Double-click a knob to reset it. Click the loudness meter to restart the reading.
- Presets are starting points, set for a mix around -16 LUFS with peaks near -6 dB. If your mix is
  already louder than that, turn the limiter input down (or its threshold toward 0) or the
  compressor threshold up.
- MODE A / MODE B (top right) switches between the red and dark looks.
- **Threshold** (Full and Future limiters): turn it down for more limiting; the output stays at the
  ceiling, so it also gets louder. It starts at -5 dB on a new instance and on the Default preset.
  Presets use 0 and set their own input drive. Projects saved with an earlier build load at 0.
- **Peak Ghost** (EQ screen): the plasma line resting on the spectrum shows where the mix has been
  peaking over the last second or so.
- Ceiling tops out at -0.6 dB. Use -1 dB for streaming; MP3/AAC conversion can still overshoot.
- Latency is about 4 ms (your DAW compensates for it). It does not count your interface buffer.

## About the models
The hardware-style modes are original approximations, not measured from or endorsed by any
maker. Keep their brand names off anything you share. Built with JUCE; check its licence
(juce.com) before selling or distributing. Lettering: Audiowide (SIL OFL, see Assets/OFL.txt).

## Sparkle, Pump and presets
- **Sparkle** (top of BUFFS): one slider of mix-bus polish - gentle three-band glue, low/mid warmth, a light tone lift and width. The small MIX knob blends it with the untouched signal. Our own design, inspired by one-knob mix bus tools.
- **Pump** (compressor tab): 50 leaves the compressor as it is, higher makes it swing harder, lower holds it steadier.
- **Presets** are sorted into folders. "... Style" names are our own takes on a producer's sound. They are not those producers' presets and are not endorsed by them; rename them before selling or sharing widely.
- **WUMBO** (in BUFFS): one switch of extra size - bass harmonics, a mid/side tone lift, gentle console and tape style saturation and a little width.
- **Air** (in BUFFS): a high end exciter that lifts quiet detail more than loud peaks.
- **Future** (limiter tab): faders for Input, Threshold, Attack, Release, Soft Knee, Enhance and Output Trim, plus Auto Gain. Output Trim only turns down. Its gain reduction meter reads 0 to 6 dB.
