# SuzEQ 2.0.0

Copyright © 2026 Shaun Wiseman

SuzEQ is free software under the GNU Affero General Public License, version 3 only (AGPL-3.0-only). You may use, modify and redistribute it under the terms in LICENSE. It comes without warranty, including any implied warranty of merchantability or fitness for a particular purpose, to the extent permitted by law.

## Components and changes on 30 December 2026

Wiseman adapted the JUCE 8.0.12 VST3 client for SuzEQ. During configuration, cmake/SuzEQView.cmake generates SuzEQ_VST3View.cpp with changes for editor resizing, host transport, sample offsets for saturation automation and snapshot recall. The original client is supplied unchanged. The integration uses source/ui/VST3View.inc and the headers in source/.

The bundled JUCE tree is a source subset for the Windows build. Unused SDKs, platform resources and documentation are omitted. In JUCE's licence index, paths to omitted material are printed as text. Component licences and copyright notices remain with the respective sources. See Third-party notices.txt for component credits and terms.

The VST® Compatible logo in assets/VST.png is provided by Steinberg under its [trademark guidelines](https://steinbergmedia.github.io/vst3_dev_portal/pages/VST%2B3%2BLicensing/Usage%2Bguidelines.html). The SuzEQ licence grants no rights to the trademark. VST is a registered trademark of Steinberg Media Technologies GmbH.

Contact Wiseman on Discord at https://discord.com/invite/PeJfSu767P

