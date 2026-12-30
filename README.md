# SuzEQ 2.0.0

SuzEQ is a 24-band parametric EQ for Windows x64 VST® 3 hosts. Each band can process Stereo, Mid or Side. Hold Solo to hear a band, compare settings with snapshots and use Match Level to check a change at a similar loudness.

[Download SuzEQ for Windows](https://github.com/Visemannen/SuzEQ/releases/tag/v2.0.0) · [Explore all six skins](https://visemannen.github.io/SuzEQ/) · [Online guide](https://visemannen.github.io/SuzEQ/guide.html)

Choose the [installer](https://github.com/Visemannen/SuzEQ/releases/download/v2.0.0/Install-SuzEQ.exe) for all users or the [manual ZIP](https://github.com/Visemannen/SuzEQ/releases/download/v2.0.0/SuzEQ-2.0-Windows-x64-manual.zip). Both contain the same plug-in. The installer is unsigned and needs administrator approval and .NET Framework 4.x. Windows may show an unknown publisher. Back up your plug-in and projects before upgrading.

[SHA-256 checksums](https://github.com/Visemannen/SuzEQ/releases/download/v2.0.0/SHA256.txt) · [Matching source](https://github.com/Visemannen/SuzEQ/releases/download/v2.0.0/SuzEQ-2.0-Source.zip) · [User guide](docs/SuzEQ-2.0-User-Guide.md) · [Upgrade and recovery](release/Read%20me.txt) · [Contact Wiseman on Discord](https://discord.com/invite/PeJfSu767P)

<img src="assets/VST.png" alt="VST® Compatible" width="92">

VST is a registered trademark of Steinberg Media Technologies GmbH.

## Build the plug-in

Use a short local path on Windows x64. The tested toolchain uses Visual Studio 2026 Build Tools with Desktop development with C++, MSVC 19.51, a Windows SDK, CMake 4.3.1 and Python 3.14. Run on a CPU with AVX2 and the Microsoft Visual C++ x64 runtime. No network connection or separate JUCE checkout is needed for the build.

From the repository root in PowerShell, run

~~~powershell
.\Build-SuzEQ.cmd
~~~

This checks the JUCE files, documentation and notices, then runs the `windows-vs2026` configure preset and the `vst3` build preset. The resulting plug-in is the whole folder at `out/plugin/SuzEQ_artefacts/Release/VST3/SuzEQ.vst3`. Both files under Contents are required. The build leaves the bundle in place without installing or registering it.

## Test and package locally

~~~powershell
python -B tests/run.py --strict
python -B release/package.py
python -B release/package.py --verify
~~~

The [test suite](tests/README.md) builds a test host, a standalone target and processor checks. Packaging creates a local ZIP, an unpacked copy and SHA-256 checksums under `out/release/`. Run the verification command to recheck an existing package. A build may produce a different binary hash on another run. The ZIP contains the plug-in, an offline guide, upgrade instructions, the licence and notices. Keep the matching source available with any binary distribution.

## Windows installer and manual ZIP

Follow the [installer build and verification instructions](release/installer/BUILD.md) to create the two Windows downloads from the same VST3 bundle. The [installation guide](release/installer/README.md) covers upgrades, optional backups, removal and restoring a previous version. The installer is unsigned.

## Compatibility

The regular 2.0 plug-in keeps the original SuzEQ VST3 identity and 154 parameters. A host may load it in older projects. Back up the original plug-in, projects and presets first. Check sound, automation and rendered audio on copies before saving. Keep separate Test builds for projects that use them. Older versions can discard new settings such as band channel choices.

Release Solo and stop level previews before recording or real-time export. Check CPU use at high oversampling factors and verify host delay compensation on parallel paths. If a host shortcut does not work with the editor focused, try it with focus in the project window. Automated checks cannot establish compatibility with every host or audio device.

## Source and licence

SuzEQ is licensed under [AGPL-3.0-only](LICENSE) and comes without warranty. See the [copyright and modification notice](NOTICE.md), [JUCE licence](third_party/JUCE/LICENSE.md) and [third-party notices](release/Third-party%20notices.txt).

The [source](source/) builds against a Windows-oriented subset of JUCE 8.0.12, including its VST3 SDK. The [manifest](third_party/JUCE.sha256) lists every supplied JUCE file. [SuzEQView.cmake](cmake/SuzEQView.cmake) checks the original wrapper and generates an adapted copy in the build directory. Use the bundled tree with these presets.

