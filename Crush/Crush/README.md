# Crush

Mastering suite. Signal flow: Dreamcatcher > Compressor and EQ (EQ before or after) > Buffs >
Smooth (with Focus) > Limiter. A safety limiter is always on at the end.

## Update your GitHub copy
1. Unzip the download and open the `Crush` folder.
2. In your repository on github.com, click into the `brother` folder.
3. Add file > Upload files. Drag in everything inside `Crush`, then Commit changes.
4. Open the Actions tab and wait for the green tick, then download Brother-windows.
The workflow file does not change. The download keeps the old name; the plugin inside is Crush.

## Install (Windows)
Delete the old `Brother.vst3` from `C:\Program Files\Common Files\VST3`, copy in `Crush.vst3`,
then rescan plugins. Settings saved with the old plugin may not carry over.

## Using it
- Put Crush LAST on the master. Your DAW's bypass button also bypasses the clip protection.
- Turn up speakers only after you have heard it: presets change level.
- EQ: double-click to add or remove a band, drag to move, scroll to change width.
- Double-click a knob to reset it. Click the loudness meter to restart the reading.
- Presets are starting points. Set the input or threshold to suit your mix.
- Ceiling tops out at -0.6 dB. Use -1 dB for streaming; MP3/AAC conversion can still overshoot.
- Latency is about 55 ms (your DAW compensates on playback; it is too slow for live monitoring).

## About the models
The hardware-style modes are original approximations, not measured from or endorsed by any
maker. Keep their brand names off anything you share. Built with JUCE; check its licence
(juce.com) before selling or distributing. Lettering: Audiowide (SIL OFL, see Assets/OFL.txt).
