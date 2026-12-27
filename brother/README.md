# Brother

Mastering suite: Compressor (Manly / Hard / Chad), 16-band EQ with Tilt and Smooth,
Limiter (Full / Slam / Future). Signal flows in that order.

## Get the plugin (no coding tools needed)
1. Make a free account at github.com and create a new repository.
2. Unzip this download. In the repository choose "Add file > Upload files" and drag in
   everything inside the Brother folder, then commit.
3. Check that `.github/workflows/build.yml` is there. It is a hidden folder on Mac
   (press Cmd+Shift+. in Finder to see it). If it is missing, choose "Add file > Create new
   file", type that path as the name and paste the file's contents in.
4. Open the "Actions" tab and wait for "Build Brother" to get a green tick.
5. Open that run and download Brother-windows or Brother-mac at the bottom.

Public repositories build for free. Private ones use up a monthly allowance, faster on Mac.

## Install
- Windows: copy the `Brother.vst3` folder to `C:\Program Files\Common Files\VST3`
- Mac: copy `Brother.vst3` to `~/Library/Audio/Plug-Ins/VST3`
  (Logic: `Brother.component` to `~/Library/Audio/Plug-Ins/Components`).
  The build is unsigned, so run this once in Terminal for each one you copied:
  `xattr -cr ~/Library/Audio/Plug-Ins/VST3/Brother.vst3`
- Rescan plugins in your DAW.

If a build fails, open the red step, copy the error and paste it to Claude.

## Using it
- Put Brother LAST on the master. Anything after it (plugins, a raised master fader) can clip.
- EQ: double-click to add or remove a band, drag to move, scroll to change width.
- Double-click a knob to reset it.
- DARK (top right) switches to the black and blue look; it is saved with your project.
- The ceiling tops out at -0.6 dB to leave room for peaks between samples.
  MP3/AAC conversion can still overshoot, so keep -1 dB for streaming.
- Latency is about 7 ms; your DAW compensates automatically.
- Using your DAW's bypass button also bypasses the clip protection.

## About the models
The six compressor and limiter modes are original approximations of a style. They were
not measured from, or endorsed by, any hardware maker. Keep their brand names off anything
you share. Built with JUCE; check its licence (juce.com) before selling or distributing.

Lettering uses the Knewave font (SIL Open Font License, see Assets/OFL.txt).
