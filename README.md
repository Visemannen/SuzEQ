<h1 align="center">SuzEQ</h1>

<p align="center"><strong>Free 24-band parametric EQ for Windows · VST® 3</strong></p>
<p align="center">Find a ringing note by ear, give a vocal more room or soften the edges of a wide reverb.<br>Shape the tone of a single track, a bus or your whole mix.</p>

<p align="center">
  <a href="https://github.com/Visemannen/SuzEQ/releases/download/v2.0.0/Install-SuzEQ.exe"><img src="docs/visual-20/setup.svg" width="216" alt="Download Windows installer (.exe)"></a>
  <a href="https://github.com/Visemannen/SuzEQ/releases/download/v2.0.0/SuzEQ-2.0-Windows-x64-manual.zip"><img src="docs/visual-20/manual.svg" width="216" alt="Download the VST3 folder (.zip)"></a>
  <a href="https://visemannen.github.io/SuzEQ/"><img src="docs/visual-20/tour.svg" width="216" alt="Visit the SuzEQ website and play the tour"></a>
</p>

<p align="center"><a href="#install">How to install</a> · <a href="https://visemannen.github.io/SuzEQ/guide.html">Illustrated guide</a> · <a href="https://github.com/Visemannen/SuzEQ/releases/latest">Release notes</a> · <a href="https://discord.com/invite/PeJfSu767P">Discord</a></p>

![SuzEQ in Classic with the live spectrum behind four EQ bands](docs/visual-20/classic.png)

## Shape a sound

The left side of the graph is bass. The right side is treble. The moving spectrum shows where the energy in your track is. The curve shows what the EQ does to it. Above the centre line you add level, below it you take level away.

Double-click an empty spot to add a band. Drag left or right to choose the **frequency**, then up or down to set the **gain**. Turn **Q** up to focus on a narrow range, or down for a broader change. Use as few or as many of the 24 bands as you need.

| What you hear | What to try |
| --- | --- |
| A whistle on a guitar note | Add a **Bell** near the pitch. Click the point, hold **Solo** and drag slowly sideways at a comfortable volume. Release Solo, make a small cut and listen in the full mix. |
| Rumble below a vocal | Choose **Low Cut**. Raise the frequency until the voice starts to thin out, then ease it back. |
| A dull backing vocal | Try a **High Shelf** around 10 kHz. Start with a 1 dB lift and listen to the S sounds. |

## Keep the vocal clear

Each band can work on the whole stereo signal, the **Mid** (what the left and right channels share) or the **Side** (the difference between them). Click a point on the curve to choose. Other bands keep their own settings.

For a bright, wide reverb behind a centred vocal, try a **Side** Bell at **6 kHz**, **−2 dB**, **Q 1**. Hold **Solo** to hear the area you picked. Release it and listen for a softer tail while the centre stays clear. If both channels are identical, the Side signal is silent.

![Selecting a band's channel and auditioning it in the Walnut skin](docs/visual-20/channels.png)

## Compare two ideas

1. **Keep the first sound.** Click **+ New snapshot** to make a copy. Try a different curve on the copy. Loop the same phrase and use the double arrow to switch between the two sounds.
2. **Check the level.** For the sound you are listening to, open **Match level** and choose **Measure 3 s**. Replay the phrase and choose **Preview match**. Switch between **Hear input** and **Hear processed** to judge the EQ without a jump in loudness.
3. **Listen in the mix.** Stop the preview. Bring the other tracks back and check the change in a quiet verse as well as a busy chorus. Release Solo and stop previews before recording or exporting.

## Add a little colour

Open **Saturation** to see its controls. The switch below turns the effect on. Raise **Drive** for more harmonics, then use **Mix** to blend them in. Try **Before EQ** to shape the harmonics afterwards, or **After EQ** to let your boosts and cuts decide what hits the saturation stage.

![The Folio skin with the Saturation panel open, showing Drive, Mix, Asymmetry and Wet level](docs/visual-20/folio.png)

Click the **SuzEQ** name to change skins, or [preview all six on the website](https://visemannen.github.io/SuzEQ/). Click **?** for the built-in guide and use **Show me** to locate a control. The symbol and **About** in the top left open the version, licence and Discord link.

## Install

**Windows x64** · A 64-bit VST3 host, an AVX2-capable processor and the [Microsoft Visual C++ x64 runtime](https://learn.microsoft.com/en-us/cpp/windows/latest-supported-vc-redist) are required. SuzEQ runs inside your audio software. Close it before installing and choose **one** option.

| Download | How to use it |
| --- | --- |
| [**Windows installer (.exe)**](https://github.com/Visemannen/SuzEQ/releases/download/v2.0.0/Install-SuzEQ.exe) | Guided installation for all users. Requires administrator approval and .NET Framework 4.x. The installer is **unsigned** and Windows may show an unknown publisher. |
| [**Manual VST3 (.zip)**](https://github.com/Visemannen/SuzEQ/releases/download/v2.0.0/SuzEQ-2.0-Windows-x64-manual.zip) | Extract the ZIP and copy the **entire** `SuzEQ.vst3` folder, including `Contents`, into your VST3 location, usually `C:\Program Files\Common Files\VST3`. Follow the included README for a per-user installation. |

Open your host, rescan plug-ins if needed and insert **SuzEQ** as an effect on an audio track.

**Upgrading?** Back up your projects, presets and current plug-in first. Version 2.0.0 keeps the original plug-in ID, so older sessions can load it. Check copies of your projects before saving. Keep separate Test builds for songs that use them. Read the [upgrade and recovery instructions](release/installer/README.md) before switching installation methods.

[SHA-256 checksums](https://github.com/Visemannen/SuzEQ/releases/download/v2.0.0/SHA256.txt) · [Matching source ZIP](https://github.com/Visemannen/SuzEQ/releases/download/v2.0.0/SuzEQ-2.0-Source.zip) · [Build instructions](BUILD.md) · [Licence](LICENSE) · [Third-party notices](release/Third-party%20notices.txt)

<img src="assets/VST.png" alt="VST Compatible" width="92">

Copyright © 2026 Shaun Wiseman. SuzEQ is free software under AGPL-3.0-only and comes without warranty. VST is a registered trademark of Steinberg Media Technologies GmbH.
